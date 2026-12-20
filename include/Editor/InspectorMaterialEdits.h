// InspectorMaterialEdits.h

#pragma once

#include "ECS/Entity.h"

#include <glm/vec4.hpp>

namespace NeneEngine
{
	class EditorHistory;

	namespace ECS
	{
		class World;
	}

	class InspectorMaterialEdits final
	{
	  public:
		void UpdateTint(ECS::World& world, EditorHistory& history, ECS::Entity entity, const glm::vec4& before,
		                bool changed, bool finished);
		void CommitPending(ECS::World& world, EditorHistory& history);
		void Clear() { m_entity = ECS::NullEntity; }

	  private:
		ECS::Entity m_entity = ECS::NullEntity;
		glm::vec4 m_tintBefore{};
	};
} // namespace NeneEngine
