// WorldPosition.h

#pragma once

#include "ECS/Components/HierarchyComponent.h"
#include "ECS/Components/SocketAttachmentComponent.h"
#include "ECS/Components/TransformComponent.h"

#include <EASTL/optional.h>
#include <cstddef>
#include <entt/entity/registry.hpp>

namespace NeneEngine::ECS
{
	[[nodiscard]] inline eastl::optional<glm::dvec3> FindWorldPosition(const entt::registry& registry, Entity entity,
	                                                                   const TransformComponent& transform)
	{
		const auto* socket = registry.try_get<SocketAttachmentPose>(entity);
		glm::dvec4 position(glm::dvec3(transform.position), 1.0);
		if (socket) position = glm::dmat4(socket->socketMatrix) * position;
		// Brent's cycle detection follows the same parent chain without allocating a visited set.
		Entity checkpoint = entity;
		std::size_t interval = 1;
		std::size_t steps = 0;
		while (const auto* hierarchy = registry.try_get<HierarchyComponent>(entity))
		{
			entity = hierarchy->parent;
			if (!registry.valid(entity)) break;
			if (entity == checkpoint) return eastl::nullopt;
			if (++steps == interval)
			{
				checkpoint = entity;
				interval *= 2;
				steps = 0;
			}
			if (const auto* parent = registry.try_get<TransformComponent>(entity))
				position = glm::dmat4(GetLocalTransformMatrix(registry, entity, *parent)) * position;
		}
		return glm::dvec3(position);
	}
} // namespace NeneEngine::ECS
