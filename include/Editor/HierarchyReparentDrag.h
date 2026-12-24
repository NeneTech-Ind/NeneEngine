// HierarchyReparentDrag.h

#pragma once

#include "ECS/Entity.h"

#include <EASTL/optional.h>
#include <cstdint>
#include <glm/vec2.hpp>

namespace NeneEngine
{
	class HierarchyReparentDrag
	{
	  public:
		struct ParentChange
		{
			ECS::Entity entity;
			ECS::Entity parent;
		};

		void BeginFrame(bool cancelDrag);
		void Press(ECS::Entity entity, glm::vec2 position);
		void Deliver(ECS::Entity entity, ECS::Entity target, uint64_t payloadGeneration, uint64_t sceneGeneration);
		void ReleaseOver(ECS::Entity target, glm::vec2 position, float threshold);
		void RequestMoveToRoot(ECS::Entity entity);
		[[nodiscard]] eastl::optional<ParentChange> EndFrame(bool mouseDown);

	  private:
		struct PressedRow
		{
			ECS::Entity entity;
			glm::vec2 position;
		};

		eastl::optional<PressedRow> m_pressedRow;
		eastl::optional<ParentChange> m_parentChange;
	};
} // namespace NeneEngine
