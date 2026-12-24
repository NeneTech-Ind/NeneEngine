// HierarchyReparentDrag.cpp

#include "Editor/HierarchyReparentDrag.h"

namespace NeneEngine
{
	void HierarchyReparentDrag::BeginFrame(bool cancelDrag)
	{
		m_parentChange.reset();
		if (cancelDrag) m_pressedRow.reset();
	}

	void HierarchyReparentDrag::Press(ECS::Entity entity, glm::vec2 position)
	{
		m_pressedRow = PressedRow{entity, position};
	}

	void HierarchyReparentDrag::Deliver(ECS::Entity entity, ECS::Entity target, uint64_t payloadGeneration,
	                                    uint64_t sceneGeneration)
	{
		if (payloadGeneration == sceneGeneration) m_parentChange = ParentChange{entity, target};
	}

	void HierarchyReparentDrag::ReleaseOver(ECS::Entity target, glm::vec2 position, float threshold)
	{
		if (m_parentChange || !m_pressedRow || m_pressedRow->entity == target) return;

		const glm::vec2 delta = position - m_pressedRow->position;
		if (delta.x * delta.x + delta.y * delta.y >= threshold * threshold)
			m_parentChange = ParentChange{m_pressedRow->entity, target};
	}

	void HierarchyReparentDrag::RequestMoveToRoot(ECS::Entity entity)
	{
		m_parentChange = ParentChange{entity, ECS::NullEntity};
	}

	eastl::optional<HierarchyReparentDrag::ParentChange> HierarchyReparentDrag::EndFrame(bool mouseDown)
	{
		if (!mouseDown) m_pressedRow.reset();
		return m_parentChange;
	}
} // namespace NeneEngine
