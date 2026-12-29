#include "ECS/Systems/SocketAttachmentSystem.h"

#include "ECS/Components/AnimationPlaybackComponent.h"
#include "ECS/Components/HierarchyComponent.h"
#include "ECS/Components/SocketAttachmentComponent.h"
#include "ECS/World.h"
#include "Input/IInputHandler.h"
#include "Input/InputActions.h"

namespace NeneEngine::ECS
{
	bool SocketAttachmentSystem::SetActiveSocket(World& world, Entity item, std::size_t index)
	{
		auto& registry = world.GetRegistry();
		const auto* attachment = registry.try_get<SocketAttachmentComponent>(item);
		const auto* hierarchy = registry.try_get<HierarchyComponent>(item);
		if (!attachment || index >= attachment->sockets.size() || !hierarchy ||
		    !registry.all_of<TransformComponent>(item) || !registry.all_of<TransformComponent>(hierarchy->parent))
			return false;

		const auto* playback = registry.try_get<AnimationPlaybackComponent>(hierarchy->parent);
		if (!playback) return false;
		const auto& socket = attachment->sockets[index];
		const auto joint = playback->FindJointModelMatrix(socket.joint);
		if (!joint) return false;
		const auto matrix = *joint * socket.offset.GetModelMatrix();
		const auto* previous = registry.try_get<SocketAttachmentPose>(item);
		if (!previous || previous->activeSocket != index || previous->socketMatrix != matrix)
			registry.emplace_or_replace<SocketAttachmentPose>(item, SocketAttachmentPose{index, matrix});
		return true;
	}

	void SocketAttachmentSystem::Update(World& world, float)
	{
		UpdateAttachments(world, m_input && m_input->IsActionPressed(InputActions::CycleAnimationSocket));
	}

	void SocketAttachmentSystem::UpdateAttachments(World& world, bool cyclePressed)
	{
		auto& registry = world.GetRegistry();
		for (Entity item : registry.view<SocketAttachmentPose>(entt::exclude<SocketAttachmentComponent>))
			registry.remove<SocketAttachmentPose>(item);

		for (auto [item, attachment] : registry.view<const SocketAttachmentComponent>().each())
		{
			const auto* pose = registry.try_get<SocketAttachmentPose>(item);
			const auto active = pose ? pose->activeSocket : attachment.initialSocket;
			const auto count = attachment.sockets.size();
			bool switched = false;
			if (cyclePressed && attachment.cycleOnInput && active < count)
			{
				for (std::size_t step = 1; step < count; ++step)
				{
					const auto candidate = (active + step) % count;
					if (SetActiveSocket(world, item, candidate))
					{
						switched = true;
						break;
					}
				}
			}
			if (!switched && !SetActiveSocket(world, item, active) &&
			    (active == attachment.initialSocket || !SetActiveSocket(world, item, attachment.initialSocket)))
				registry.remove<SocketAttachmentPose>(item);
		}
	}

	void SocketAttachmentSystem::OnPlayStarted(World& world)
	{
		UpdateAttachments(world, false);
	}

	void SocketAttachmentSystem::OnPlayStopping(World& world)
	{
		world.GetRegistry().clear<SocketAttachmentPose>();
	}

	void SocketAttachmentSystem::OnSceneRestored(World& world)
	{
		world.GetRegistry().clear<SocketAttachmentPose>();
	}
}
