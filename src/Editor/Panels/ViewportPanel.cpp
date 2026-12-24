// ViewportPanel.cpp

#include "Editor/Panels/ViewportPanel.h"

#include "ECS/Components/CameraComponent.h"
#include "ECS/World.h"
#include "Editor/EditorAssetActions.h"
#include "Editor/EditorContext.h"
#include "Editor/GroupTranslation.h"
#include "Editor/Theme/EditorWidgets.h"
#include "Graphics/Backend/IRenderAdapter.h"

#include <EASTL/algorithm.h>
#include <ImGuizmo.h>
#include <cmath>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>

namespace NeneEngine
{
	namespace
	{
		constexpr float kTranslateSnap = 0.5f;
		constexpr float kRotateSnapDegrees = 15.0f;
		constexpr float kScaleSnap = 0.1f;

		void ClipDrawCommands(ImDrawList* drawList, int firstCommand, const ImVec2& clipMin, const ImVec2& clipMax)
		{
			for (int index = (eastl::max)(0, firstCommand); index < drawList->CmdBuffer.Size; ++index)
			{
				ImVec4& clipRect = drawList->CmdBuffer[index].ClipRect;
				clipRect.x = (eastl::max)(clipRect.x, clipMin.x);
				clipRect.y = (eastl::max)(clipRect.y, clipMin.y);
				clipRect.z = (eastl::min)(clipRect.z, clipMax.x);
				clipRect.w = (eastl::min)(clipRect.w, clipMax.y);
			}
		}

		ImGuizmo::OPERATION ToImGuizmo(GizmoOperation operation)
		{
			switch (operation)
			{
			case GizmoOperation::Rotate:
				return ImGuizmo::ROTATE;
			case GizmoOperation::Scale:
				return ImGuizmo::SCALE;
			case GizmoOperation::Translate:
				break;
			}
			return ImGuizmo::TRANSLATE;
		}

		bool ToolbarToggle(const char* label, bool isActive)
		{
			if (isActive) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
			const bool pressed = ImGui::Button(label);
			if (isActive) ImGui::PopStyleColor();
			return pressed;
		}

		void PlaceToolbarButton(const char* label, float spacing)
		{
			const float buttonWidth = ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f;
			const float contentRight = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
			if (ImGui::GetItemRectMax().x + spacing + buttonWidth <= contentRight) ImGui::SameLine(0.0f, spacing);
		}
	} // namespace

	ViewportPanel::~ViewportPanel()
	{
		if (m_renderer && m_target.IsValid()) m_renderer->DestroyRenderTarget(m_target.id);
	}

	void ViewportPanel::Draw(EditorContext& context)
	{
		DrawViewport(context, true);
	}

	void ViewportPanel::CommitPendingEdits(EditorContext& context)
	{
		if (!m_transformEdit.IsActive()) return;
		m_transformEdit.UpdateUsage(context.world, context.history, false, context.mode == EditorMode::Edit);
		ImGuizmo::Enable(false);
	}

	void ViewportPanel::DrawPlayPreview(EditorContext& context)
	{
		DrawViewport(context, false);
	}

	void ViewportPanel::DrawViewport(EditorContext& context, bool showToolbar)
	{
		context.isViewportFocused = ImGui::IsWindowFocused();
		if (context.renderer == nullptr)
		{
			CommitPendingEdits(context);
			DrawEmptyState(context.GetMascot(EditorMascotPose::Sleep), "Viewport is unavailable");
			return;
		}

		bool toolbarHovered = false;
		if (showToolbar)
		{
			DrawToolbar(context);
			toolbarHovered = ImGui::IsMouseHoveringRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
			ImGui::Separator();
		}
		m_imagePosition = ImGui::GetCursorScreenPos();
		m_imageSize = ImGui::GetContentRegionAvail();
		if (m_imageSize.x < 1.0f || m_imageSize.y < 1.0f)
		{
			CommitPendingEdits(context);
			return;
		}

		m_renderer = context.renderer;
		const auto width = static_cast<uint32_t>(m_imageSize.x);
		const auto height = static_cast<uint32_t>(m_imageSize.y);
		if (m_target.width != width || m_target.height != height)
		{
			const RenderTarget replacement = m_renderer->CreateRenderTarget(width, height);
			if (replacement.IsValid())
			{
				m_renderer->DestroyRenderTarget(m_target.id);
				m_target = replacement;
			}
		}
		if (!m_target.IsValid())
		{
			CommitPendingEdits(context);
			DrawEmptyState(context.GetMascot(EditorMascotPose::Scared), "Could not create the render target");
			return;
		}
		m_renderer->SetRenderTarget(m_target.id);
		if (auto* camera = context.world.GetComponent<ECS::CameraComponent>(context.cameraEntity))
			camera->aspectRatio = m_imageSize.x / m_imageSize.y;
		ImGui::Image(static_cast<ImTextureID>(m_renderer->GetRenderTargetTextureHandle(m_target.id)), m_imageSize);
		context.isViewportHovered = ImGui::IsItemHovered();
		if (context.CanEdit() && ImGui::BeginDragDropTarget())
		{
			for (const auto kind : {AssetKind::Model, AssetKind::Texture, AssetKind::Prefab})
			{
				const auto* payloadType = kind == AssetKind::Prefab    ? PrefabAssetPayload
				                          : kind == AssetKind::Texture ? TextureAssetPayload
				                                                       : ModelAssetPayload;
				if (const auto* payload = ImGui::AcceptDragDropPayload(payloadType))
				{
					glm::vec3 position(0.0f);
					if (const auto* camera = context.world.GetComponent<ECS::CameraComponent>(context.cameraEntity))
					{
						const glm::vec3 origin = glm::vec3(GroupTranslation::ComputeWorldMatrix(context.world, context.cameraEntity)[3]);
						const glm::mat4 view =
						    glm::lookAt(origin, origin + glm::normalize(camera->forward), glm::normalize(camera->up));
						const ImVec2 mouse = ImGui::GetMousePos();
						const glm::vec2 ndc(2.0f * (mouse.x - m_imagePosition.x) / m_imageSize.x - 1.0f,
						                    1.0f - 2.0f * (mouse.y - m_imagePosition.y) / m_imageSize.y);
						glm::vec4 point =
						    glm::inverse(camera->GetProjectionMatrix() * view) * glm::vec4(ndc, 0.5f, 1.0f);
						const glm::vec3 ray = glm::normalize(glm::vec3(point) / point.w - origin);
						const float distance = std::abs(ray.y) > 1e-5f ? -origin.y / ray.y : -1.0f;
						position = origin + ray * (distance > 0.1f && distance < 1000.0f ? distance : 5.0f);
					}
					if (kind == AssetKind::Prefab)
						CreateScenePrefab(context, static_cast<const char*>(payload->Data), position);
					else
						CreateSceneAsset(context, static_cast<const char*>(payload->Data), kind == AssetKind::Texture,
						                 position);
				}
			}
			ImGui::EndDragDropTarget();
		}
		HandleShortcuts(context);
		ImGuizmo::Enable(!toolbarHovered || ImGuizmo::IsUsing());
		ImGui::GetWindowDrawList()->PushClipRect(
		    m_imagePosition, ImVec2(m_imagePosition.x + m_imageSize.x, m_imagePosition.y + m_imageSize.y), true);
		DrawGizmo(context);
		ImGui::GetWindowDrawList()->PopClipRect();
	}

	void ViewportPanel::HandleShortcuts(const EditorContext& context)
	{
		if (!context.CanEdit() || m_transformEdit.IsActive() || !context.isViewportHovered || ImGui::GetIO().WantTextInput ||
		    ImGui::IsMouseDown(ImGuiMouseButton_Right))
			return;

		if (ImGui::IsKeyPressed(ImGuiKey_W, false)) m_operation = GizmoOperation::Translate;
		const ImGuiIO& io = ImGui::GetIO();
		if (!m_transformEdit.IsGroupTranslation(context.selection))
		{
			if (ImGui::IsKeyPressed(ImGuiKey_E, false)) m_operation = GizmoOperation::Rotate;
			if (!(io.KeyCtrl && io.KeyShift) && ImGui::IsKeyPressed(ImGuiKey_R, false))
				m_operation = GizmoOperation::Scale;
		}
		if (ImGui::IsKeyPressed(ImGuiKey_X, false))
			m_space = m_space == GizmoSpace::World ? GizmoSpace::Local : GizmoSpace::World;
	}

	void ViewportPanel::DrawToolbar(const EditorContext& context)
	{
		const float spacing = ImGui::GetStyle().ItemSpacing.x;
		const bool group = m_transformEdit.IsGroupTranslation(context.selection);
		ImGui::BeginGroup();
		ImGui::BeginDisabled(!context.CanEdit() || m_transformEdit.IsActive());
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));

		if (ToolbarToggle(NENE_ICON_MOVE "##Move", group || m_operation == GizmoOperation::Translate))
			m_operation = GizmoOperation::Translate;
		ImGui::SetItemTooltip("Translate gizmo (W)");
		PlaceToolbarButton(NENE_ICON_ROTATE "##Rotate", 0.0f);
		ImGui::BeginDisabled(group);
		if (ToolbarToggle(NENE_ICON_ROTATE "##Rotate", !group && m_operation == GizmoOperation::Rotate))
			m_operation = GizmoOperation::Rotate;
		ImGui::SetItemTooltip("Rotate gizmo (E)");
		PlaceToolbarButton(NENE_ICON_SCALE "##Scale", 0.0f);
		if (ToolbarToggle(NENE_ICON_SCALE "##Scale", !group && m_operation == GizmoOperation::Scale))
			m_operation = GizmoOperation::Scale;
		ImGui::SetItemTooltip("Scale gizmo (R)");
		ImGui::EndDisabled();

		const bool isScale = !group && m_operation == GizmoOperation::Scale;
		const bool isLocal = isScale || m_space == GizmoSpace::Local;
		const char* spaceLabel = isLocal ? NENE_ICON_LOCAL "##Space" : NENE_ICON_WORLD "##Space";
		PlaceToolbarButton(spaceLabel, spacing * 2.0f);
		ImGui::BeginDisabled(isScale);
		if (ImGui::Button(spaceLabel))
			m_space = m_space == GizmoSpace::World ? GizmoSpace::Local : GizmoSpace::World;
		ImGui::EndDisabled();
		if (isScale)
			ImGui::SetItemTooltip("Scale always uses local axes");
		else
			ImGui::SetItemTooltip(isLocal ? "Local axes, click for world (X)" : "World axes, click for local (X)");

		PlaceToolbarButton(NENE_ICON_SNAP "##Snap", spacing);
		if (ToolbarToggle(NENE_ICON_SNAP "##Snap", m_useSnap)) m_useSnap = !m_useSnap;
		ImGui::SetItemTooltip(m_useSnap ? "Snapping on" : "Snapping off");

		ImGui::PopStyleColor();
		ImGui::EndDisabled();
		ImGui::EndGroup();
	}

	void ViewportPanel::DrawGizmo(EditorContext& context)
	{
		const ECS::World& world = context.world;
		const entt::registry& registry = world.GetRegistry();
		if (!context.CanEdit() || !registry.valid(context.cameraEntity) ||
		    !registry.all_of<ECS::TransformComponent, ECS::CameraComponent>(context.cameraEntity))
		{
			CommitPendingEdits(context);
			return;
		}
		auto frame = m_transformEdit.PrepareFrame(world, context.selection, context.cameraEntity);
		if (!frame)
		{
			CommitPendingEdits(context);
			return;
		}

		const auto& camera = registry.get<ECS::CameraComponent>(context.cameraEntity);
		const glm::vec3 cameraPosition = glm::vec3(GroupTranslation::ComputeWorldMatrix(world, context.cameraEntity)[3]);
		const glm::mat4 view =
		    glm::lookAt(cameraPosition, cameraPosition + glm::normalize(camera.forward), glm::normalize(camera.up));
		const glm::mat4 projection = camera.GetProjectionMatrix();

		ImDrawList* drawList = ImGui::GetWindowDrawList();
		const ImVec2 clipMin = drawList->GetClipRectMin();
		const ImVec2 clipMax = drawList->GetClipRectMax();
		const int firstGizmoCommand = drawList->CmdBuffer.Size - 1;
		ImGuizmo::SetOrthographic(false);
		ImGuizmo::SetDrawlist(drawList);
		ImGuizmo::SetRect(m_imagePosition.x, m_imagePosition.y, m_imageSize.x, m_imageSize.y);

		const GizmoOperation gizmoOperation =
		    m_transformEdit.IsGroupTranslation(context.selection) ? GizmoOperation::Translate : m_operation;
		const ImGuizmo::OPERATION operation = ToImGuizmo(gizmoOperation);
		const ImGuizmo::MODE space =
		    m_space == GizmoSpace::Local || gizmoOperation == GizmoOperation::Scale ? ImGuizmo::LOCAL : ImGuizmo::WORLD;

		float snapValue = kTranslateSnap;
		if (gizmoOperation == GizmoOperation::Rotate) snapValue = kRotateSnapDegrees;
		if (gizmoOperation == GizmoOperation::Scale) snapValue = kScaleSnap;
		const float snap[3] = {snapValue, snapValue, snapValue};

		const bool isManipulated =
		    ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(projection), operation, space,
		                         glm::value_ptr(frame->worldMatrix), nullptr, m_useSnap ? snap : nullptr);
		ClipDrawCommands(drawList, firstGizmoCommand, clipMin, clipMax);
		if (isManipulated) m_transformEdit.Apply(context.world, *frame, gizmoOperation);
		m_transformEdit.UpdateUsage(context.world, context.history, ImGuizmo::IsUsing(),
		                            context.mode == EditorMode::Edit);
	}

} // namespace NeneEngine
