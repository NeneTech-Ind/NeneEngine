// AnimationPlaybackSystem.cpp

#include "ECS/Systems/AnimationPlaybackSystem.h"

#include "ECS/Components/AnimationPlaybackComponent.h"
#include "ECS/World.h"

namespace NeneEngine::ECS
{

	void AnimationPlaybackSystem::Update(World& world, float deltaTime)
	{
		auto view = world.GetRegistry().view<AnimationPlaybackComponent>();
		view.each([deltaTime](AnimationPlaybackComponent& playback)
		{
			playback.player.Update(deltaTime);
			playback.SamplePose();
		});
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
		auto view = world.GetRegistry().view<AnimationPlaybackComponent>();
		view.each([](AnimationPlaybackComponent& playback) { playback.Reset(); });
	}

} // namespace NeneEngine::ECS
