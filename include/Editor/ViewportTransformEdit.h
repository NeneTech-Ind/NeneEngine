// ViewportTransformEdit.h

#pragma once

#include "ECS/Components/TransformComponent.h"
#include "Editor/GroupTranslation.h"

#include <EASTL/optional.h>

namespace NeneEngine
{
	enum class GizmoOperation
	{
		Translate,
		Rotate,
		Scale
	};

	class ViewportTransformEdit final
	{
	  public:
		struct Frame
		{
			glm::mat4 parentWorld;
			glm::mat4 worldMatrix;
		};

		[[nodiscard]] bool IsActive() const { return m_active; }
		[[nodiscard]] bool IsGroupTranslation(const EditorSelection& selection) const;
		[[nodiscard]] eastl::optional<Frame> PrepareFrame(const ECS::World& world, const EditorSelection& selection,
		                                                  ECS::Entity camera);
		void Apply(ECS::World& world, const Frame& frame, GizmoOperation operation) const;
		void UpdateUsage(const ECS::World& world, EditorHistory& history, bool isUsing, bool recordHistory);
		void Clear();

	  private:
		bool m_active = false;
		ECS::Entity m_entity = ECS::NullEntity;
		ECS::TransformComponent m_before{};
		GroupTranslation m_group;
		glm::vec3 m_groupOrigin{};
	};
} // namespace NeneEngine
