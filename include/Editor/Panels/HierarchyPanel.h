// HierarchyPanel.h

#pragma once

#include "ECS/Entity.h"
#include "Editor/IEditorPanel.h"
#include "Editor/Theme/EditorIcons.h"

#include <EASTL/optional.h>
#include <EASTL/unordered_map.h>
#include <EASTL/vector.h>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>
#include <string>

namespace NeneEngine
{
	namespace ECS
	{
		class World;
	}

	class HierarchyPanel final : public IEditorPanel
	{
	  public:
		[[nodiscard]] const char* GetName() const override { return "Scene Hierarchy"; }
		[[nodiscard]] const char* GetTitle() const override { return "Scene"; }
		[[nodiscard]] const char* GetIcon() const override { return NENE_ICON_HIERARCHY; }
		[[nodiscard]] EditorDockSlot GetDefaultDockSlot() const override { return EditorDockSlot::Left; }

		void Draw(EditorContext& context) override;

	  private:
		struct MotionSample
		{
			glm::vec3 position{};
			glm::quat rotation{};
			glm::vec3 scale{};
			double lastChangeTime = 0.0;
		};

		struct PrefabDraft
		{
			ECS::Entity entity;
			uint64_t sceneGeneration;
			std::string name;
			std::string error;
		};

		struct ParentChange
		{
			ECS::Entity entity;
			ECS::Entity parent;
		};

		struct ParentDrag
		{
			ECS::Entity entity;
			ImVec2 start;
		};

		void UpdateMotionTracking(const EditorContext& context);
		void DrawMotionDot(const EditorContext& context, ECS::Entity entity) const;
		void CollectRoots(const ECS::World& world);
		void UpdateRevealPath(const EditorContext& context);
		void DrawEntityTree(EditorContext& context, ECS::Entity entity, int depth);
		void DrawFilteredList(EditorContext& context);
		void SelectRow(EditorContext& context, const eastl::vector<ECS::Entity>& rows, ECS::Entity entity);
		void DrawParentDropTarget(const EditorContext& context, ECS::Entity entity);
		void DrawEntityContextMenu(EditorContext& context, ECS::Entity entity);
		void DrawPrefabDialog(EditorContext& context);

		ImGuiTextFilter m_filter;
		eastl::optional<PrefabDraft> m_prefabDraft;
		eastl::optional<ParentChange> m_parentChange;
		eastl::optional<ParentDrag> m_parentDrag;
		eastl::vector<ECS::Entity> m_roots;
		eastl::vector<ECS::Entity> m_matches;
		eastl::vector<ECS::Entity> m_treeRows;
		ECS::Entity m_clickedEntity = ECS::NullEntity;
		ECS::Entity m_duplicateEntity = ECS::NullEntity;
		ECS::Entity m_deleteEntity = ECS::NullEntity;
		ECS::Entity m_selectionAnchor = ECS::NullEntity;
		uint64_t m_sceneGeneration = 0;

		ECS::Entity m_revealedEntity = ECS::NullEntity;
		eastl::vector<ECS::Entity> m_revealPath;
		eastl::unordered_map<uint32_t, MotionSample> m_motionSamples;
	};

} // namespace NeneEngine
