// InspectorMaterialSection.cpp

#include "Editor/Panels/InspectorMaterialSection.h"

#include "Core/PathResolver.h"
#include "ECS/Components/HierarchyComponent.h"
#include "ECS/Components/MeshRendererComponent.h"
#include "ECS/World.h"
#include "Editor/EditorAssetActions.h"
#include "Editor/EditorContext.h"
#include "Editor/InspectorMaterialEdits.h"
#include "Editor/Theme/EditorThemeConfig.h"
#include "Editor/Theme/EditorWidgets.h"
#include "Graphics/Backend/IRenderAdapter.h"

#include <EASTL/algorithm.h>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>

namespace NeneEngine
{
	namespace
	{
		constexpr float kMaterialPreviewMaxWidth = 128.0f;

		bool HasMeshChild(const entt::registry& registry, ECS::Entity entity)
		{
			const auto* hierarchy = registry.try_get<ECS::HierarchyComponent>(entity);
			return hierarchy != nullptr &&
			       eastl::any_of(hierarchy->children.begin(), hierarchy->children.end(), [&registry](ECS::Entity child)
			                   { return registry.valid(child) && registry.all_of<ECS::MeshRendererComponent>(child); });
		}

		void DrawMaterialPreview(EditorContext& context, const ECS::MeshRendererComponent& material)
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
	} // namespace

	void InspectorMaterialSection::DrawMeshChildHint(const EditorContext& context, ECS::Entity entity)
	{
		if (HasMeshChild(context.world.GetRegistry(), entity))
			StatusText(*context.themeColors, EditorStatusKind::Muted, "Select a mesh part to edit its material");
	}

	void InspectorMaterialSection::DrawAsset(EditorContext& context, ECS::Entity entity,
	                                         const ECS::MeshRendererComponent& material, bool texture)
	{
		const auto& path = texture ? material.texturePath : material.shaderPath;
		const auto kind = texture ? AssetKind::Texture : AssetKind::Shader;
		const std::string label =
		    path.empty() ? (texture ? "None" : "Default") : GenericPathToUtf8(PathFromUtf8(path).filename());

		const auto selectAsset = [&](const std::string& selectedPath)
		{ m_error = SetMaterialAsset(context, entity, selectedPath, texture); };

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

	void InspectorMaterialSection::Draw(EditorContext& context, InspectorMaterialEdits& edits, ECS::Entity entity,
	                                    ECS::MeshRendererComponent& material)
	{
		const EditorThemeColorsConfig& colors = *context.themeColors;
		ComponentCardScope card;
		ImGui::PushID("Material");
		ImGui::BeginDisabled(!context.CanEdit());
		const auto beforeTint = material.tint;
		const bool tintChanged = ImGui::ColorEdit4("Tint", glm::value_ptr(material.tint));
		if (context.CanEdit())
		{
			const bool tintFinished = ImGui::IsItemDeactivatedAfterEdit() || (tintChanged && !ImGui::IsItemActive());
			edits.UpdateTint(context.world, context.history, entity, beforeTint, tintChanged, tintFinished);
		}
		if (!material.meshPath.empty() ||
		    (material.primitiveType != PrimitiveType::Line && material.primitiveType != PrimitiveType::DebugLine))
		{
			DrawAsset(context, entity, material, true);
			DrawAsset(context, entity, material, false);
		}
		else
			StatusText(colors, EditorStatusKind::Muted, "Line material uses the built-in shader");
		ImGui::EndDisabled();
		if (!m_error.empty()) StatusText(colors, EditorStatusKind::Danger, m_error.c_str());
		DrawMaterialPreview(context, material);
		if (!material.texturePath.empty() &&
		    context.assetResolver.GetTextureState(material.texturePath, *context.renderer) ==
		        ResourceLoadState::Failed)
			StatusText(colors, EditorStatusKind::Danger, "Texture loading failed. Refresh assets to retry.");
		if (!material.shaderPath.empty() &&
		    context.assetResolver.GetShaderState(material.shaderPath, *context.renderer) == ResourceLoadState::Failed)
			StatusText(colors, EditorStatusKind::Danger, "Shader loading failed. Refresh assets to retry.");
		ImGui::PopID();
	}
} // namespace NeneEngine
