// HierarchyTreeQueries.cpp

#include "Editor/HierarchyTreeQueries.h"

#include "ECS/Components/HierarchyComponent.h"

#include <entt/entity/registry.hpp>
#include <EASTL/sort.h>

namespace NeneEngine
{
	ECS::Entity GetValidParent(const entt::registry& registry, ECS::Entity entity)
	{
		const auto* hierarchy = registry.try_get<ECS::HierarchyComponent>(entity);
		if (hierarchy == nullptr || hierarchy->parent == ECS::NullEntity || !registry.valid(hierarchy->parent))
			return ECS::NullEntity;

		return hierarchy->parent;
	}

	void CollectHierarchyRoots(const entt::registry& registry, eastl::vector<ECS::Entity>& roots)
	{
		roots.clear();
		for (const ECS::Entity entity : registry.view<entt::entity>())
		{
			if (GetValidParent(registry, entity) == ECS::NullEntity) roots.push_back(entity);
		}
		eastl::sort(roots.begin(), roots.end());
	}

	void CollectHierarchyAncestors(const entt::registry& registry, ECS::Entity entity,
	                               eastl::vector<ECS::Entity>& ancestors)
	{
		ancestors.clear();
		if (entity == ECS::NullEntity) return;

		ECS::Entity ancestor = GetValidParent(registry, entity);
		for (int depth = 0; ancestor != ECS::NullEntity && depth < kMaxHierarchyDepth; ++depth)
		{
			ancestors.push_back(ancestor);
			ancestor = GetValidParent(registry, ancestor);
		}
	}
} // namespace NeneEngine
