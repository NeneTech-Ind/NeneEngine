// ViewportPanel.cpp

#include "Editor/Panels/ViewportPanel.h"

#include "ECS/Components/CameraComponent.h"
#include "ECS/Components/HierarchyComponent.h"
#include "ECS/World.h"
#include "Editor/Commands/GroupTransformCommand.h"
#include "Editor/EditorAssetActions.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorHistory.h"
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
		constexpr int kMaxHierarchyDepth = 64;
		constexpr float kMinAxisScale = 1e-6f;

		constexpr float kTranslateSnap = 0.5f;
		constexpr float kRotateSnapDegrees = 15.0f;
		constexpr float kScaleSnap = 0.1f;

		glm::mat4 ComputeWorldMatrix(const ECS::World& world, ECS::Entity entity)
		{
			const entt::registry& registry = world.GetRegistry();
			glm::mat4 worldMatrix(1.0f);

			for (int depth = 0; depth < kMaxHierarchyDepth && registry.valid(entity); ++depth)
			{
				if (const auto* transform = registry.try_get<ECS::TransformComponent>(entity))
					worldMatrix = transform->GetModelMatrix() * worldMatrix;

				const auto* hierarchy = registry.try_get<ECS::HierarchyComponent>(entity);
				if (hierarchy == nullptr) break;
				entity = hierarchy->parent;
			}

			return worldMatrix;
		}

		glm::mat4 ComputeParentWorldMatrix(const ECS::World& world, ECS::Entity entity)
		{
			const auto* hierarchy = world.GetRegistry().try_get<ECS::HierarchyComponent>(entity);
			if (hierarchy == nullptr || hierarchy->parent == ECS::NullEntity) return glm::mat4(1.0f);

			return ComputeWorldMatrix(world, hierarchy->parent);
		}

		void DecomposeTransform(const glm::mat4& matrix, glm::vec3& position, glm::quat& rotation, glm::vec3& scale)
		{
			position = glm::vec3(matrix[3]);

			glm::vec3 axes[3] = {glm::vec3(matrix[0]), glm::vec3(matrix[1]), glm::vec3(matrix[2])};
			scale = {glm::length(axes[0]), glm::length(axes[1]), glm::length(axes[2])};
			if (glm::determinant(glm::mat3(matrix)) < 0.0f) scale.x = -scale.x;

			for (int axis = 0; axis < 3; ++axis)
			{
				if (std::abs(scale[axis]) < kMinAxisScale) scale[axis] = kMinAxisScale;
				axes[axis] /= scale[axis];
			}

			rotation = glm::normalize(glm::quat_cast(glm::mat3(axes[0], axes[1], axes[2])));
		}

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
		if (!m_wasUsingGizmo) return;
		TrackGizmoUndo(context, false);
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
						const glm::vec3 origin = glm::vec3(ComputeWorldMatrix(context.world, context.cameraEntity)[3]);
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
		if (!context.CanEdit() || m_wasUsingGizmo || !context.isViewportHovered || ImGui::GetIO().WantTextInput ||
		    ImGui::IsMouseDown(ImGuiMouseButton_Right))
			return;

		if (ImGui::IsKeyPressed(ImGuiKey_W, false)) m_operation = GizmoOperation::Translate;
		const ImGuiIO& io = ImGui::GetIO();
		if (!IsGroupTranslation(context))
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
		const bool group = IsGroupTranslation(context);
		ImGui::BeginGroup();
		ImGui::BeginDisabled(!context.CanEdit() || m_wasUsingGizmo);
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

	bool ViewportPanel::IsGroupTranslation(const EditorContext& context) const
	{
		return m_wasUsingGizmo ? !m_groupDrag.empty() : context.selection.GetCount() > 1;
	}

	bool ViewportPanel::PrepareGroupDrag(const EditorContext& context)
	{
		const auto& registry = context.world.GetRegistry();
		const auto roots = context.selection.GetRoots(registry);
		ECS::Entity cameraAncestor = context.cameraEntity;
		for (int depth = 0; depth < kMaxHierarchyDepth && registry.valid(cameraAncestor); ++depth)
		{
			if (eastl::find(roots.begin(), roots.end(), cameraAncestor) != roots.end()) return false;
			const auto* node = registry.try_get<ECS::HierarchyComponent>(cameraAncestor);
			if (node == nullptr) break;
			cameraAncestor = node->parent;
		}

		for (const ECS::Entity root : roots)
		{
			const auto* transform = registry.try_get<ECS::TransformComponent>(root);
			const glm::mat3 parentToWorld(ComputeParentWorldMatrix(context.world, root));
			const float determinant = glm::determinant(parentToWorld);
			if (transform == nullptr || determinant == 0.0f || !std::isfinite(determinant))
			{
				m_groupDrag.clear();
				return false;
			}
			m_groupDrag.push_back({root, transform->position, glm::inverse(parentToWorld)});
		}
		return !m_groupDrag.empty();
	}

	void ViewportPanel::TranslateGroup(ECS::World& world, const glm::vec3& worldOffset) const
	{
		auto& registry = world.GetRegistry();
		for (const auto& target : m_groupDrag)
		{
			const glm::vec3 position = target.positionBeforeDrag + target.worldToParent * worldOffset;
			if (!registry.valid(target.entity) || !registry.all_of<ECS::TransformComponent>(target.entity) ||
			    !std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))
				return;
		}
		for (const auto& target : m_groupDrag)
		{
			registry.patch<ECS::TransformComponent>(target.entity, [&](ECS::TransformComponent& transform)
			{
				transform.position = target.positionBeforeDrag + target.worldToParent * worldOffset;
			});
		}
	}

	void ViewportPanel::DrawGizmo(EditorContext& context)
	{
		const ECS::World& world = context.world;
		const entt::registry& registry = world.GetRegistry();
		const ECS::Entity entity = m_wasUsingGizmo ? m_dragEntity : context.selection.GetActiveEntity();
		const bool group = IsGroupTranslation(context);

		const bool canManipulate = context.CanEdit() && entity != ECS::NullEntity && registry.valid(entity) &&
		                           entity != context.cameraEntity && registry.all_of<ECS::TransformComponent>(entity) &&
		                           registry.valid(context.cameraEntity) &&
		                           registry.all_of<ECS::TransformComponent, ECS::CameraComponent>(context.cameraEntity);
		if (!canManipulate)
		{
			CommitPendingEdits(context);
			return;
		}

		if (!m_wasUsingGizmo)
		{
			m_groupDrag.clear();
			if (group && !PrepareGroupDrag(context)) return;
		}

		const auto& camera = registry.get<ECS::CameraComponent>(context.cameraEntity);
		const glm::vec3 cameraPosition = glm::vec3(ComputeWorldMatrix(world, context.cameraEntity)[3]);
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

		const glm::mat4 parentWorld = ComputeParentWorldMatrix(world, entity);
		auto* transform = context.world.GetComponent<ECS::TransformComponent>(entity);
		glm::mat4 worldMatrix = parentWorld * transform->GetModelMatrix();
		if (!m_wasUsingGizmo)
		{
			m_dragEntity = entity;
			m_transformBeforeDrag = *transform;
			m_groupDragOrigin = glm::vec3(worldMatrix[3]);
		}

		const GizmoOperation gizmoOperation = group ? GizmoOperation::Translate : m_operation;
		const ImGuizmo::OPERATION operation = ToImGuizmo(gizmoOperation);
		const ImGuizmo::MODE space =
		    m_space == GizmoSpace::Local || gizmoOperation == GizmoOperation::Scale ? ImGuizmo::LOCAL : ImGuizmo::WORLD;

		float snapValue = kTranslateSnap;
		if (gizmoOperation == GizmoOperation::Rotate) snapValue = kRotateSnapDegrees;
		if (gizmoOperation == GizmoOperation::Scale) snapValue = kScaleSnap;
		const float snap[3] = {snapValue, snapValue, snapValue};

		const bool isManipulated =
		    ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(projection), operation, space,
		                         glm::value_ptr(worldMatrix), nullptr, m_useSnap ? snap : nullptr);
		ClipDrawCommands(drawList, firstGizmoCommand, clipMin, clipMax);
		if (isManipulated && group)
			TranslateGroup(context.world, glm::vec3(worldMatrix[3]) - m_groupDragOrigin);
		else if (isManipulated)
		{
			glm::vec3 position;
			glm::quat rotation;
			glm::vec3 scale;
			DecomposeTransform(glm::inverse(parentWorld) * worldMatrix, position, rotation, scale);

			switch (gizmoOperation)
			{
			case GizmoOperation::Translate:
				transform->position = position;
				break;
			case GizmoOperation::Rotate:
				transform->rotation = rotation;
				break;
			case GizmoOperation::Scale:
				transform->scale = scale;
				break;
			}
			context.world.GetRegistry().patch<ECS::TransformComponent>(entity);
		}

		TrackGizmoUndo(context, ImGuizmo::IsUsing());
	}

	void ViewportPanel::TrackGizmoUndo(EditorContext& context, bool isUsing)
	{
		if (!isUsing && m_wasUsingGizmo && m_dragEntity != ECS::NullEntity)
		{
			if (context.mode == EditorMode::Edit)
			{
				if (m_groupDrag.empty())
				{
					if (context.world.GetRegistry().valid(m_dragEntity))
						if (const auto* transform = context.world.GetComponent<ECS::TransformComponent>(m_dragEntity))
							context.history.RecordComponentChange("Gizmo Transform", m_dragEntity,
							                                      m_transformBeforeDrag, *transform);
				}
				else
				{
					eastl::vector<GroupTransformCommand::Change> changes;
					for (const auto& target : m_groupDrag)
					{
						if (!context.world.GetRegistry().valid(target.entity)) continue;
						const auto* transform = context.world.GetComponent<ECS::TransformComponent>(target.entity);
						if (transform != nullptr && transform->position != target.positionBeforeDrag)
							changes.push_back({target.entity, target.positionBeforeDrag, transform->position});
					}
					if (!changes.empty())
						context.history.Record(eastl::make_unique<GroupTransformCommand>(std::move(changes)));
				}
			}
			m_groupDrag.clear();
			m_dragEntity = ECS::NullEntity;
		}

		m_wasUsingGizmo = isUsing;
	}

} // namespace NeneEngine
