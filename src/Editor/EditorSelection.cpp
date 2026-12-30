// EditorSelection.cpp

#include "Editor/EditorSelection.h"

#include "ECS/Components/HierarchyComponent.h"

#include <entt/entity/registry.hpp>
#include <EASTL/algorithm.h>

namespace NeneEngine
{
	void EditorSelection::Select(ECS::Entity entity)
	{
		Clear();
		Add(entity);
	}

	bool EditorSelection::SelectRange(const eastl::vector<ECS::Entity>& rows, ECS::Entity anchor, ECS::Entity target)
	{
		const auto first = eastl::find(rows.begin(), rows.end(), anchor);
		const auto last = eastl::find(rows.begin(), rows.end(), target);
		if (first == rows.end() || last == rows.end()) return false;

		Clear();
		const int step = first <= last ? 1 : -1;
		for (auto row = first; row != last; row += step) Add(*row);
		Add(target);
		return true;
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

	eastl::vector<ECS::Entity> EditorSelection::GetRoots(const entt::registry& registry) const
	{
		eastl::vector<ECS::Entity> roots;
		const auto* hierarchy = registry.storage<ECS::HierarchyComponent>();
		const size_t maxDepth = hierarchy != nullptr ? hierarchy->size() : 0;
		for (const ECS::Entity entity : m_entities)
		{
			if (!registry.valid(entity)) continue;

			ECS::Entity ancestor = entity;
			bool hasSelectedAncestor = false;
			for (size_t depth = 0; depth < maxDepth; ++depth)
			{
				const auto* node = registry.try_get<ECS::HierarchyComponent>(ancestor);
				if (node == nullptr || !registry.valid(node->parent)) break;
				ancestor = node->parent;
				if (Contains(ancestor))
				{
					hasSelectedAncestor = true;
					break;
				}
			}
			if (!hasSelectedAncestor) roots.push_back(entity);
		}
		return roots;
	}

} // namespace NeneEngine
