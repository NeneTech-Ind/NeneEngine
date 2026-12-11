// AnimationPlaybackSystem.cpp

#include "ECS/Systems/AnimationPlaybackSystem.h"

#include "ECS/Components/AnimationPlaybackComponent.h"
#include "ECS/World.h"

#include <chrono>

namespace NeneEngine::ECS
{

	void AnimationPlaybackSystem::Update(World& world, float deltaTime)
	{
		auto& registry = world.GetRegistry();
		std::uint32_t activeInstanceCount = 0;
		auto view = registry.view<AnimationPlaybackComponent>();
		const auto startedAt = std::chrono::steady_clock::now();
		view.each(
		    [deltaTime, &activeInstanceCount](AnimationPlaybackComponent& playback)
		    {
			    playback.Update(deltaTime);
			    if (playback.m_clip) ++activeInstanceCount;
		    });
		const auto elapsed = std::chrono::steady_clock::now() - startedAt;
		const float updateMs = std::chrono::duration<float, std::milli>(elapsed).count();
		registry.ctx().insert_or_assign(AnimationPlaybackStats{activeInstanceCount, updateMs});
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
