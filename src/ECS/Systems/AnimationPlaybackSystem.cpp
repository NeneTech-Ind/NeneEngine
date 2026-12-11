// AnimationPlaybackSystem.cpp

#include "ECS/Systems/AnimationPlaybackSystem.h"

#include "ECS/Components/AnimationPlaybackComponent.h"
#include "ECS/World.h"

namespace NeneEngine::ECS
{

	void AnimationPlaybackSystem::Update(World& world, float deltaTime)
	{
		auto& registry = world.GetRegistry();
		std::uint32_t activeInstanceCount = 0;
		auto view = registry.view<AnimationPlaybackComponent>();
		view.each(
		    [deltaTime, &activeInstanceCount](AnimationPlaybackComponent& playback)
		    {
			    playback.Update(deltaTime);
			    if (playback.m_clip) ++activeInstanceCount;
		    });
		registry.ctx().insert_or_assign(AnimationPlaybackStats{activeInstanceCount});
	}

	void AnimationPlaybackSystem::OnPlayStopping(World& world)
	{
		ResetPlayback(world);
	}

	void AnimationPlaybackSystem::OnSceneRestored(World& world)
	{
		ResetPlayback(world);
	}

	void AnimationPlaybackSystem::ResetPlayback(World& world)
	{
		auto& registry = world.GetRegistry();
		registry.ctx().erase<AnimationPlaybackStats>();
		auto view = registry.view<AnimationPlaybackComponent>();
		view.each([](AnimationPlaybackComponent& playback) { playback.Reset(); });
	}

} // namespace NeneEngine::ECS
