// EditorSelection.cpp

#include "Editor/EditorSelection.h"

#include <EASTL/algorithm.h>

namespace NeneEngine
{
	void EditorSelection::Select(ECS::Entity entity)
	{
		Clear();
		Add(entity);
	}

	void EditorSelection::Add(ECS::Entity entity)
	{
		if (entity != ECS::NullEntity && !Contains(entity)) m_entities.push_back(entity);
	}

	void EditorSelection::Remove(ECS::Entity entity)
	{
		eastl::erase(m_entities, entity);
	}

	void EditorSelection::Toggle(ECS::Entity entity)
	{
		const auto selected = eastl::find(m_entities.begin(), m_entities.end(), entity);
		if (selected != m_entities.end())
			m_entities.erase(selected);
		else if (entity != ECS::NullEntity)
			m_entities.push_back(entity);
	}

	void EditorSelection::Clear()
	{
		m_entities.clear();
	}

	void EditorSelection::RemoveInvalid(const entt::registry& registry)
	{
		eastl::erase_if(m_entities, [&registry](ECS::Entity entity) { return !registry.valid(entity); });
	}

	bool EditorSelection::Contains(ECS::Entity entity) const
	{
		return eastl::find(m_entities.begin(), m_entities.end(), entity) != m_entities.end();
	}

	ECS::Entity EditorSelection::GetActiveEntity() const
	{
		return IsEmpty() ? ECS::NullEntity : m_entities.back();
	}

} // namespace NeneEngine
