#pragma once

#include "ECS/Components/TransformComponent.h"
#include "ECS/Entity.h"

#include <EASTL/vector.h>
#include <cstddef>
#include <entt/entity/registry.hpp>
#include <string>

namespace NeneEngine::ECS
{
	struct AnimationSocket
	{
		std::string joint;
		TransformComponent offset;
	};

	struct SocketAttachmentComponent
	{
		eastl::vector<AnimationSocket> sockets;
		std::size_t initialSocket = 0;
		bool cycleOnInput = false;
	};

	struct SocketAttachmentPose
	{
		std::size_t activeSocket;
		glm::mat4 socketMatrix;
	};

	[[nodiscard]] inline glm::mat4 GetLocalTransformMatrix(const TransformComponent& transform,
	                                                       const SocketAttachmentPose* socket)
	{
		const auto local = transform.GetModelMatrix();
		return socket ? socket->socketMatrix * local : local;
	}

	[[nodiscard]] inline glm::mat4 GetLocalTransformMatrix(const entt::registry& registry, Entity entity,
	                                                       const TransformComponent& transform)
	{
		return GetLocalTransformMatrix(transform, registry.try_get<SocketAttachmentPose>(entity));
	}
}
