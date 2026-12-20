// InspectorPanel.cpp

#include "Editor/Panels/InspectorPanel.h"

#include "InspectorWidgets.h"

#include "Core/PathResolver.h"
#include "ECS/Components/CameraComponent.h"
#include "ECS/Components/CameraControllerComponent.h"
#include "ECS/Components/ColliderComponent.h"
#include "ECS/Components/ContactStateComponent.h"
#include "ECS/Components/HierarchyComponent.h"
#include "ECS/Components/MeshRendererComponent.h"
#include "ECS/Components/MovementComponent.h"
#include "ECS/Components/PlayerControllerComponent.h"
#include "ECS/Components/PrimitiveControlComponent.h"
#include "ECS/Components/RigidbodyComponent.h"
#include "ECS/Components/ScriptComponent.h"
#include "ECS/Components/TagComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/World.h"
#include "Editor/EditorAssetActions.h"
#include "Editor/EditorComponentActions.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorHistory.h"
#include "Editor/EditorScriptActions.h"
#include "Editor/Theme/EditorIcons.h"
#include "Editor/Theme/EditorThemeConfig.h"
#include "Editor/Theme/EditorWidgets.h"
#include "Graphics/Backend/IRenderAdapter.h"

#include <EASTL/algorithm.h>
#include <EASTL/string.h>
#include <cfloat>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <string>
#include <string_view>
#include <utility>

namespace NeneEngine
{
	namespace
	{
		constexpr float kPositionDragSpeed = 0.05f;
		constexpr float kRotationDragSpeed = 0.5f;
		constexpr float kScaleDragSpeed = 0.01f;
		constexpr float kMinScale = 0.001f;
		constexpr float kMaxScale = 1000.0f;
		constexpr float kMinMass = 0.001f;
		constexpr float kMinColliderSize = 0.001f;

		constexpr const char* kPrimitiveTypeNames[] = {"Line", "Triangle", "Quad", "Cube"};
		constexpr const char* kColliderTypeNames[] = {"Box", "Sphere"};
		constexpr float kMaterialPreviewMaxWidth = 128.0f;
		constexpr const char* kAddComponentLabel = "Add Component";
		constexpr const char* kGoToComponentLabel = "Go to Component";
		constexpr const char* kAddComponentPopup = "##AddComponent";
		constexpr const char* kGoToComponentPopup = "##GoToComponent";

		template <typename Component> constexpr bool kRemovable = false;
		template <> constexpr bool kRemovable<ECS::MeshRendererComponent> = true;
		template <> constexpr bool kRemovable<ECS::ColliderComponent> = true;
		template <> constexpr bool kRemovable<ECS::RigidbodyComponent> = true;
		template <> constexpr bool kRemovable<ECS::MovementComponent> = true;
		template <> constexpr bool kRemovable<ECS::PlayerControllerComponent> = true;
		template <> constexpr bool kRemovable<ECS::PrimitiveControlComponent> = true;

		template <typename Enum, size_t Count>
		bool EnumCombo(const char* label, Enum& value, const char* const (&names)[Count], InspectorFieldEdits& edits)
		{
			int index = static_cast<int>(value);
			if (!ImGui::Combo(label, &index, names, static_cast<int>(Count))) return false;

			value = static_cast<Enum>(index);
			edits.component.changedInstantly = true;
			return true;
		}

		void ReadOnlyVec3(const char* label, const glm::vec3& value, InspectorFieldEdits& edits)
		{
			glm::vec3 copy = value;
			ImGui::BeginDisabled();
			if (edits.colors != nullptr)
				DrawAxisField(label, glm::value_ptr(copy), 1.0f, 0.0f, 0.0f, ImGuiSliderFlags_None, edits);
			else
				DrawValueField(label, edits,
				               [&](const char* widgetId) { return ImGui::DragFloat3(widgetId, glm::value_ptr(copy)); });
			ImGui::EndDisabled();
		}

		void DrawReadOnlyValue(ImFont* font, const char* label, const char* value)
		{
			if (font != nullptr) ImGui::PushFont(font, 0.0f);
			ImGui::TextUnformatted(value);
			if (font != nullptr) ImGui::PopFont();
			ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
			ImGui::TextUnformatted(label);
		}

		bool HasMeshChild(const entt::registry& registry, ECS::Entity entity)
		{
			const auto* hierarchy = registry.try_get<ECS::HierarchyComponent>(entity);
			return hierarchy != nullptr &&
			       eastl::any_of(hierarchy->children.begin(), hierarchy->children.end(), [&registry](ECS::Entity child)
			                   { return registry.valid(child) && registry.all_of<ECS::MeshRendererComponent>(child); });
		}
	} // namespace

	bool InspectorPanel::SectionNavigation::DrawHeader(const char* icon, const char* label)
	{
		if (listing)
		{
			hasSections = true;
			const eastl::string itemLabel = eastl::string(icon) + " " + label;
			if (ImGui::MenuItem(itemLabel.c_str())) target = label;
			return false;
		}

		const bool reveal = target != nullptr && std::string_view(label) == target;
		if (reveal) ImGui::SetNextItemOpen(true, ImGuiCond_Always);
		const bool isOpen = ComponentHeader(icon, label);
		if (reveal) ImGui::SetScrollHereY(0.0f);
		return isOpen;
	}

	template <typename Component, typename DrawFields>
	void InspectorPanel::DrawComponent(EditorContext& context, SectionNavigation& navigation, const char* icon,
	                                   const char* label, DrawFields&& drawFields)
	{
		const ECS::Entity entity = context.selection.GetActiveEntity();
		Component* component = context.world.GetComponent<Component>(entity);
		if (component == nullptr) return;

		const bool isOpen = navigation.DrawHeader(icon, label);
		if constexpr (kRemovable<Component>)
		{
			if (!navigation.listing) DrawRemoveMenu<Component>(context, label);
		}
		if (!isOpen) return;

		const bool isEditMode = context.CanEdit();
		const Component before = *component;
		InspectorFieldEdits edits;
		edits.valueFont = context.monospaceFont;
		edits.colors = context.themeColors;
		{
			ComponentCardScope card;
			ImGui::PushID(label);
			ImGui::BeginDisabled(!isEditMode);
			drawFields(*component, edits);
			ImGui::EndDisabled();
			ImGui::PopID();
		}

		if (isEditMode)
			m_componentEdits.RecordFrame(context.world, context.history, entity, label, before, *component, edits.component);
	}

	template <typename Component> void InspectorPanel::DrawRemoveMenu(EditorContext& context, const char* label)
	{
		const ECS::Entity entity = context.selection.GetActiveEntity();
		if (!ImGui::BeginPopupContextItem()) return;

		const eastl::string itemLabel = eastl::string(NENE_ICON_CLOSE " Remove ") + label;
		if (ImGui::MenuItem(itemLabel.c_str(), nullptr, false, context.CanEdit()))
			m_pendingCommand = MakeRemoveComponentCommand<Component>(entity, label);
		ImGui::EndPopup();
	}

	template <typename Component>
	bool InspectorPanel::DrawAddItem(EditorContext& context, const char* icon, const char* label)
	{
		const ECS::Entity entity = context.selection.GetActiveEntity();
		if (context.world.HasComponent<Component>(entity)) return false;

		const eastl::string itemLabel = eastl::string(icon) + " " + label;
		if (ImGui::Selectable(itemLabel.c_str()))
			m_pendingCommand = MakeAddComponentCommand<Component>(entity, label);
		return true;
	}

	void InspectorPanel::DrawComponentToolbar(EditorContext& context, SectionNavigation& navigation)
	{
		ImGui::Spacing();
		const ImGuiStyle& style = ImGui::GetStyle();
		const float halfWidth = (ImGui::GetContentRegionAvail().x - style.ItemSpacing.x) * 0.5f;
		const float widestLabel =
		    (eastl::max)(ImGui::CalcTextSize(kAddComponentLabel).x, ImGui::CalcTextSize(kGoToComponentLabel).x);
		const bool sideBySide = halfWidth >= widestLabel + style.FramePadding.x * 2.0f;
		const float buttonWidth = sideBySide ? halfWidth : -FLT_MIN;

		DrawAddComponent(context, buttonWidth);
		if (sideBySide) ImGui::SameLine();
		if (PillButton(kGoToComponentLabel, ImVec2(buttonWidth, 0.0f))) ImGui::OpenPopup(kGoToComponentPopup);
		if (!ImGui::BeginPopup(kGoToComponentPopup)) return;

		navigation.listing = true;
		DrawComponents(context, navigation);
		DrawScript(context, navigation);
		navigation.listing = false;
		if (!navigation.hasSections) ImGui::TextDisabled("No components to show");
		ImGui::EndPopup();
	}

	void InspectorPanel::DrawAddComponent(EditorContext& context, float width)
	{
		ImGui::BeginDisabled(!context.CanEdit());
		if (PillButton(kAddComponentLabel, ImVec2(width, 0.0f))) ImGui::OpenPopup(kAddComponentPopup);
		ImGui::EndDisabled();
		ImGui::SetItemTooltip("Right-click a component header to remove it");

		if (!ImGui::BeginPopup(kAddComponentPopup)) return;
		if (!context.CanEdit())
		{
			ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
			return;
		}

		bool hasChoices = false;
		hasChoices |= DrawAddItem<ECS::TagComponent>(context, NENE_ICON_TAG, "Tag");
		hasChoices |= DrawAddItem<ECS::TransformComponent>(context, NENE_ICON_TRANSFORM, "Transform");
		hasChoices |= DrawAddItem<ECS::MeshRendererComponent>(context, NENE_ICON_MESH, "Mesh Renderer");
		hasChoices |= DrawAddItem<ECS::ColliderComponent>(context, NENE_ICON_COLLIDER, "Collider");
		hasChoices |= DrawAddItem<ECS::RigidbodyComponent>(context, NENE_ICON_RIGIDBODY, "Rigidbody");
		hasChoices |= DrawAddItem<ECS::MovementComponent>(context, NENE_ICON_MOVEMENT, "Movement");
		hasChoices |= DrawAddItem<ECS::PlayerControllerComponent>(context, NENE_ICON_CONTROLLER, "Player Controller");
		hasChoices |= DrawAddItem<ECS::PrimitiveControlComponent>(context, NENE_ICON_CONTROLLER, "Primitive Control");
		hasChoices |= DrawAddScript(context);
		if (!hasChoices) ImGui::TextDisabled("Every component is already added");
		ImGui::EndPopup();
	}

	bool InspectorPanel::DrawAddScript(EditorContext& context)
	{
		const ECS::Entity entity = context.selection.GetActiveEntity();
		if (context.world.HasComponent<ECS::ScriptComponent>(entity)) return false;
		if (!ImGui::BeginMenu(NENE_ICON_FILE_CODE " Script")) return true;

		if (ImGui::IsWindowAppearing()) m_scriptChoices = FindAttachableLuaScripts();

		if (m_scriptChoices.empty()) ImGui::TextDisabled("No attachable Lua scripts found in assets/scripts");
		for (const auto& path : m_scriptChoices)
		{
			if (!ImGui::MenuItem(path.c_str())) continue;
			m_pendingCommand = MakeAddScriptCommand(entity, path);
			break;
		}
		ImGui::EndMenu();
		return true;
	}

	void InspectorPanel::CommitPendingEdits(EditorContext& context)
	{
		if (context.CanEdit())
		{
			m_componentEdits.CommitPending(context.world, context.history);
			CommitPendingTint(context);
		}
		else
		{
			m_componentEdits.Clear();
			m_colorEntity = ECS::NullEntity;
		}
		m_scriptEdits.Finish(context, m_scriptEngine);
	}

	void InspectorPanel::Draw(EditorContext& context)
	{
		context.selection.RemoveInvalid(context.world.GetRegistry());

		if (context.selection.GetActiveEntity() == ECS::NullEntity)
		{
			CommitPendingEdits(context);
			m_componentEdits.Clear();
			m_colorEntity = ECS::NullEntity;
			m_materialError.clear();
			DrawEmptyState(context.GetMascot(EditorMascotPose::Search), "Select an entity to inspect it");
			return;
		}

		SectionNavigation navigation;
		DrawEntityHeader(context);
		if (context.selection.GetCount() > 1)
			ImGui::TextDisabled("%zu selected. Editing the active entity.", context.selection.GetCount());
		DrawComponentToolbar(context, navigation);
		ImGui::Separator();
		if (ImGui::BeginChild("##InspectorComponents", ImVec2(0.0f, 0.0f), ImGuiChildFlags_NavFlattened))
		{
			DrawComponents(context, navigation);
			if (!DrawScript(context, navigation)) m_scriptEdits.Finish(context, m_scriptEngine);
		}
		ImGui::EndChild();

		if (m_pendingCommand && context.CanEdit()) context.history.Execute(std::move(m_pendingCommand), context.world);
		m_pendingCommand.reset();
	}

	bool InspectorPanel::DrawScript(EditorContext& context, SectionNavigation& navigation)
	{
		const ECS::Entity entity = context.selection.GetActiveEntity();
		const auto* script = context.world.GetComponent<ECS::ScriptComponent>(entity);
		if (script == nullptr || !navigation.DrawHeader(NENE_ICON_FILE_CODE, "Script")) return false;
		return m_scriptSection.Draw(context, m_scriptEngine, m_scriptEdits, entity, *script);
	}

	void InspectorPanel::DrawEntityHeader(EditorContext& context)
	{
		const auto& registry = context.world.GetRegistry();
		const ECS::Entity entity = context.selection.GetActiveEntity();
		ImGui::TextWrapped("%s", GetEntityName(registry, entity));
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("ID: %u", static_cast<uint32_t>(entt::to_integral(entity)));

		if (!context.CanEdit()) DrawReadOnlyPill(*context.themeColors);

		if (const auto* hierarchy = registry.try_get<ECS::HierarchyComponent>(entity))
		{
			if (hierarchy->parent != ECS::NullEntity && registry.valid(hierarchy->parent))
				ImGui::TextDisabled("Parent: %s", GetEntityLabel(registry, hierarchy->parent).c_str());
			if (!hierarchy->children.empty()) ImGui::TextDisabled("Children: %zu", hierarchy->children.size());
		}
	}

	void InspectorPanel::DrawComponents(EditorContext& context, SectionNavigation& navigation)
	{
		const ECS::Entity entity = context.selection.GetActiveEntity();

		DrawComponent<ECS::TagComponent>(context, navigation, NENE_ICON_TAG, "Tag",
		                                 [](ECS::TagComponent& tag, InspectorFieldEdits& edits)
		                                 {
			                                 ImGui::InputText("Name", &tag.name);
			                                 TrackItem(edits);
		                                 });

		DrawComponent<ECS::TransformComponent>(context, navigation, NENE_ICON_TRANSFORM, "Transform",
		                                       [this, entity](ECS::TransformComponent& transform, InspectorFieldEdits& edits)
		                                       { DrawTransformFields(entity, transform, edits); });

		DrawComponent<ECS::MeshRendererComponent>(context, navigation, NENE_ICON_MESH, "Mesh Renderer",
		                                          [](ECS::MeshRendererComponent& meshRenderer, InspectorFieldEdits& edits)
		                                          {
			                                          EnumCombo("Primitive", meshRenderer.primitiveType,
			                                                    kPrimitiveTypeNames, edits);
			                                          Checkbox("Visible", meshRenderer.visible, edits);
			                                          ImGui::BeginDisabled(!meshRenderer.CanOcclude() && !meshRenderer.occluder);
			                                          Checkbox("Occluder", meshRenderer.occluder, edits);
			                                          ImGui::SetItemTooltip("Use this untextured opaque cube to hide fully covered objects");
			                                          ImGui::EndDisabled();
		                                          });

		DrawMaterial(context, navigation);

		DrawComponent<ECS::ColliderComponent>(
		    context, navigation, NENE_ICON_COLLIDER, "Collider",
		    [](ECS::ColliderComponent& collider, InspectorFieldEdits& edits)
		    {
			    EnumCombo("Type", collider.type, kColliderTypeNames, edits);
			    if (collider.type == ECS::ColliderType::Box)
				    DragVec3("Half Extents", collider.halfExtents, 0.01f, edits, kMinColliderSize, kMaxScale);
			    else
				    DragFloat("Radius", collider.radius, 0.01f, edits, kMinColliderSize, kMaxScale);
			    DragVec3("Offset", collider.offset, 0.01f, edits);
		    });

		DrawComponent<ECS::RigidbodyComponent>(context, navigation, NENE_ICON_RIGIDBODY, "Rigidbody",
		                                       [](ECS::RigidbodyComponent& rigidbody, InspectorFieldEdits& edits)
		                                       {
			                                       DragFloat("Mass", rigidbody.mass, 0.01f, edits, kMinMass, 10000.0f);
			                                       Checkbox("Use Gravity", rigidbody.useGravity, edits);
			                                       Checkbox("Freeze Rotation", rigidbody.freezeRotation, edits);
			                                       DragVec3("Acceleration", rigidbody.acceleration, 0.05f, edits);
			                                       ReadOnlyVec3("Velocity", rigidbody.velocity, edits);
		                                       });

		if (const auto* contactState = context.world.GetComponent<ECS::ContactStateComponent>(entity);
		    contactState != nullptr && navigation.DrawHeader(NENE_ICON_SNAP, "Contact State"))
		{
			ComponentCardScope card;
			const std::string contactCount = std::to_string(contactState->contactCount);
			DrawReadOnlyValue(context.monospaceFont, "Contacts", contactCount.c_str());
			DrawReadOnlyValue(context.monospaceFont, "Grounded", contactState->isGrounded ? "yes" : "no");
		}

		DrawComponent<ECS::MovementComponent>(context, navigation, NENE_ICON_MOVEMENT, "Movement",
		                                      [](ECS::MovementComponent& movement, InspectorFieldEdits& edits)
		                                      {
			                                      DragVec3("Velocity", movement.velocity, 0.05f, edits);
			                                      Checkbox("Oscillate", movement.useOscillation, edits);
			                                      if (!movement.useOscillation) return;

			                                      DragVec3("Origin", movement.origin, 0.05f, edits);
			                                      DragVec3("Axis", movement.oscillationAxis, 0.01f, edits);
			                                      DragFloat("Amplitude", movement.oscillationAmplitude, 0.01f, edits);
			                                      DragFloat("Speed", movement.oscillationSpeed, 0.01f, edits);
		                                      });

		DrawComponent<ECS::PlayerControllerComponent>(
		    context, navigation, NENE_ICON_CONTROLLER, "Player Controller",
		    [](ECS::PlayerControllerComponent& controller, InspectorFieldEdits& edits)
		    {
			    DragFloat("Move Speed", controller.moveSpeed, 0.05f, edits, 0.0f, 100.0f);
			    DragFloat("Jump Speed", controller.jumpSpeed, 0.05f, edits, 0.0f, 100.0f);
		    });

		DrawComponent<ECS::PrimitiveControlComponent>(
		    context, navigation, NENE_ICON_CONTROLLER, "Primitive Control",
		    [](ECS::PrimitiveControlComponent& control, InspectorFieldEdits& edits)
		    {
			    DragFloat("Move Speed", control.moveSpeed, 0.05f, edits, 0.0f, 100.0f);
			    DragFloat("Scale Smoothing", control.scaleSmoothing, 0.1f, edits, 0.0f, 100.0f);
			    DragFloat("Rotation Smoothing", control.rotationSmoothing, 0.1f, edits, 0.0f, 100.0f);
		    });

		DrawComponent<ECS::CameraComponent>(
		    context, navigation, NENE_ICON_CAMERA, "Camera",
		    [](ECS::CameraComponent& camera, InspectorFieldEdits& edits)
		    {
			    DragFloat("FOV", camera.fovDegrees, 0.1f, edits, 1.0f, 179.0f);
			    DragFloat("Near", camera.nearPlane, 0.01f, edits, 0.001f, camera.farPlane);
			    DragFloat("Far", camera.farPlane, 1.0f, edits, camera.nearPlane, 100000.0f);
			    DrawReadOnlyValue(edits.valueFont, "Primary", camera.isPrimary ? "yes" : "no");
		    });

		DrawComponent<ECS::CameraControllerComponent>(
		    context, navigation, NENE_ICON_CONTROLLER, "Camera Controller",
		    [](ECS::CameraControllerComponent& controller, InspectorFieldEdits& edits)
		    {
			    DragFloat("Move Speed", controller.moveSpeed, 0.05f, edits, 0.0f, 100.0f);
			    DragFloat("Sprint Multiplier", controller.sprintMultiplier, 0.05f, edits, 1.0f, 20.0f);
			    DragFloat("Look Sensitivity", controller.lookSensitivity, 0.0001f, edits, 0.0001f, 0.1f);
		    });
	}

	void InspectorPanel::DrawMaterialAsset(EditorContext& context, ECS::Entity entity,
	                                       const ECS::MeshRendererComponent& material, bool texture)
	{
		const auto& path = texture ? material.texturePath : material.shaderPath;
		const auto kind = texture ? AssetKind::Texture : AssetKind::Shader;
		const std::string label =
		    path.empty() ? (texture ? "None" : "Default") : GenericPathToUtf8(PathFromUtf8(path).filename());

		const auto selectAsset = [&](const std::string& selectedPath)
		{ m_materialError = SetMaterialAsset(context, entity, selectedPath, texture); };

		if (context.monospaceFont != nullptr) ImGui::PushFont(context.monospaceFont, 0.0f);
		if (ImGui::BeginCombo(texture ? "##Texture" : "##Shader", label.c_str()))
		{
			if (ImGui::Selectable(texture ? "None" : "Default", path.empty()))
				selectAsset("");
			if (!texture && ImGui::Selectable("Textured Mesh", path == kTexturedMeshShaderPath))
				selectAsset(kTexturedMeshShaderPath);
			for (const auto& entry : context.assets.Entries())
				if (entry.kind == kind && ImGui::Selectable(entry.path.c_str(), entry.path == path))
					selectAsset(entry.path);
			ImGui::EndCombo();
		}
		if (context.monospaceFont != nullptr) ImGui::PopFont();

		if (ImGui::BeginDragDropTarget())
		{
			if (const auto* payload = ImGui::AcceptDragDropPayload(texture ? TextureAssetPayload : ShaderAssetPayload))
				selectAsset(static_cast<const char*>(payload->Data));
			ImGui::EndDragDropTarget();
		}
		if (!path.empty()) ImGui::SetItemTooltip("%s", path.c_str());

		ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
		ImGui::TextUnformatted(texture ? "Texture" : "Shader");
	}

	void InspectorPanel::DrawMaterialPreview(EditorContext& context, const ECS::MeshRendererComponent& material)
	{
		if (material.texturePath.empty()) return;

		const auto texture = context.assetResolver.Texture(material.texturePath, *context.renderer);
		if (context.assetResolver.GetTextureState(material.texturePath, *context.renderer) ==
		    ResourceLoadState::Loading)
			ImGui::TextDisabled("Loading texture...");
		if (!texture.IsValid()) return;

		if (context.monospaceFont != nullptr) ImGui::PushFont(context.monospaceFont, 0.0f);
		ImGui::Text("%u x %u", texture.width, texture.height);
		if (context.monospaceFont != nullptr) ImGui::PopFont();

		const float width = (eastl::min)(ImGui::GetContentRegionAvail().x, ScaledSize(kMaterialPreviewMaxWidth));
		ImGui::Image(static_cast<ImTextureID>(context.renderer->GetTextureHandle(texture.textureId)),
		             ImVec2(width, width * texture.height / texture.width));
	}

	void InspectorPanel::DrawMaterial(EditorContext& context, SectionNavigation& navigation)
	{
		const ECS::Entity entity = context.selection.GetActiveEntity();
		auto* material = context.world.GetComponent<ECS::MeshRendererComponent>(entity);
		if (material == nullptr)
		{
			if (!navigation.listing && HasMeshChild(context.world.GetRegistry(), entity))
				StatusText(*context.themeColors, EditorStatusKind::Muted, "Select a mesh part to edit its material");
			return;
		}
		if (context.renderer == nullptr || !navigation.DrawHeader(NENE_ICON_PALETTE, "Material")) return;

		const EditorThemeColorsConfig& colors = *context.themeColors;
		ComponentCardScope card;
		ImGui::PushID("Material");
		ImGui::BeginDisabled(!context.CanEdit());
		const auto beforeTint = material->tint;
		const bool tintChanged = ImGui::ColorEdit4("Tint", glm::value_ptr(material->tint));
		if (context.CanEdit() && tintChanged && m_colorEntity != entity)
		{
			CommitPendingTint(context);
			m_tintBefore = beforeTint;
			m_colorEntity = entity;
		}
		if (context.CanEdit() && m_colorEntity == entity &&
		    (ImGui::IsItemDeactivatedAfterEdit() || (tintChanged && !ImGui::IsItemActive())))
		{
			CommitPendingTint(context);
			m_colorEntity = ECS::NullEntity;
		}
		if (!material->meshPath.empty() ||
		    (material->primitiveType != PrimitiveType::Line && material->primitiveType != PrimitiveType::DebugLine))
		{
			DrawMaterialAsset(context, entity, *material, true);
			DrawMaterialAsset(context, entity, *material, false);
		}
		else
			StatusText(colors, EditorStatusKind::Muted, "Line material uses the built-in shader");
		ImGui::EndDisabled();
		if (!m_materialError.empty()) StatusText(colors, EditorStatusKind::Danger, m_materialError.c_str());
		DrawMaterialPreview(context, *material);
		if (!material->texturePath.empty() &&
		    context.assetResolver.GetTextureState(material->texturePath, *context.renderer) ==
		        ResourceLoadState::Failed)
			StatusText(colors, EditorStatusKind::Danger, "Texture loading failed. Refresh assets to retry.");
		if (!material->shaderPath.empty() &&
		    context.assetResolver.GetShaderState(material->shaderPath, *context.renderer) == ResourceLoadState::Failed)
			StatusText(colors, EditorStatusKind::Danger, "Shader loading failed. Refresh assets to retry.");
		ImGui::PopID();
	}

	void InspectorPanel::CommitPendingTint(EditorContext& context)
	{
		if (!context.world.GetRegistry().valid(m_colorEntity)) return;
		const auto* material = context.world.GetComponent<ECS::MeshRendererComponent>(m_colorEntity);
		if (material == nullptr || material->tint == m_tintBefore) return;

		auto before = *material;
		before.tint = m_tintBefore;
		context.history.RecordComponentChange("Change Tint", m_colorEntity, before, *material);
		m_tintBefore = material->tint;
	}

	void InspectorPanel::DrawTransformFields(ECS::Entity entity, ECS::TransformComponent& transform, InspectorFieldEdits& edits)
	{
		DragVec3("Position", transform.position, kPositionDragSpeed, edits);

		if (entity != m_eulerEntity || transform.rotation != m_eulerSource)
		{
			m_eulerEntity = entity;
			m_eulerSource = transform.rotation;
			m_eulerDegrees = glm::degrees(glm::eulerAngles(transform.rotation));
		}
		if (DragVec3("Rotation", m_eulerDegrees, kRotationDragSpeed, edits))
		{
			transform.rotation = glm::quat(glm::radians(m_eulerDegrees));
			m_eulerSource = transform.rotation;
		}

		DragVec3("Scale", transform.scale, kScaleDragSpeed, edits, kMinScale, kMaxScale);
	}

} // namespace NeneEngine
