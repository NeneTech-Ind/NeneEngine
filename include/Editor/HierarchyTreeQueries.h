// HierarchyTreeQueries.h

#pragma once

#include "ECS/Entity.h"

#include <EASTL/vector.h>

namespace NeneEngine
{
	inline constexpr int kMaxHierarchyDepth = 64;

	[[nodiscard]] ECS::Entity GetValidParent(const entt::registry& registry, ECS::Entity entity);
	void CollectHierarchyRoots(const entt::registry& registry, eastl::vector<ECS::Entity>& roots);
	void CollectHierarchyAncestors(const entt::registry& registry, ECS::Entity entity,
	                               eastl::vector<ECS::Entity>& ancestors);
} // namespace NeneEngine
