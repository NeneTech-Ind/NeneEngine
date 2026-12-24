// GroupTranslation.h

#pragma once

#include "ECS/Entity.h"

#include <EASTL/vector.h>
#include <glm/glm.hpp>

namespace NeneEngine
{
	namespace ECS
	{
		class World;
	}

	class EditorHistory;
	class EditorSelection;

	class GroupTranslation
	{
	public:
		bool Begin(const ECS::World& world, const EditorSelection& selection, ECS::Entity camera);
		void Apply(ECS::World& world, const glm::vec3& worldOffset) const;
		void Record(const ECS::World& world, EditorHistory& history) const;
		void Clear() { m_targets.clear(); }
		[[nodiscard]] bool IsEmpty() const { return m_targets.empty(); }

		[[nodiscard]] static glm::mat4 ComputeWorldMatrix(const ECS::World& world, ECS::Entity entity);
		[[nodiscard]] static glm::mat4 ComputeParentWorldMatrix(const ECS::World& world, ECS::Entity entity);

	private:
		struct Target
		{
			ECS::Entity entity;
			glm::vec3 positionBeforeDrag;
			glm::mat3 worldToParent;
		};

		eastl::vector<Target> m_targets;
	};
} // namespace NeneEngine
