// AnimationPlaybackSystem.cpp

#include "ECS/Systems/AnimationPlaybackSystem.h"

#include "Core/PathResolver.h"
#include "Core/ResourceManager.h"
#include "ECS/Components/AnimationPlaybackComponent.h"
#include "ECS/Components/AnimationSceneClipsComponent.h"
#include "ECS/World.h"
#include "Graphics/Loaders/AnimatedModelLoader.h"

namespace NeneEngine::ECS
{

	void AnimationPlaybackSystem::Update(World& world, float deltaTime)
	{
		auto view = world.GetRegistry().view<AnimationPlaybackComponent>();
		view.each([deltaTime](AnimationPlaybackComponent& playback) { playback.Update(deltaTime); });
	}

	void AnimationPlaybackSystem::OnPlayStarted(World& world)
	{
		auto& registry = world.GetRegistry();
		auto view = registry.view<const AnimationSceneClipsComponent>();
		for (const auto entity : view)
		{
			const auto& clips = view.get<const AnimationSceneClipsComponent>(entity);
			const auto path = ResolveFromExecutionRoots(PathFromUtf8(clips.modelPath));
			if (path.empty())
			{
				NENE_LOG_ERROR("Animation model was not found: '{}'", clips.modelPath);
				continue;
			}

			const auto model = ResourceManager::GetInstance().Load<ImportedAnimatedModel>(GenericPathToUtf8(path));
			if (!model) continue;

			const auto findClip = [&model](const std::string& name)
			{
				const auto* clip = model->GetData().FindClip(name);
				if (!clip) return eastl::shared_ptr<const AnimationClip>{};
				return eastl::shared_ptr<const AnimationClip>(model, clip);
			};
			AnimationPlaybackComponent playback;
			if (playback.ConfigureStateClips({findClip(clips.idle), findClip(clips.move), findClip(clips.action)}))
				registry.emplace_or_replace<AnimationPlaybackComponent>(entity, std::move(playback));
			else
				NENE_LOG_ERROR("Could not configure animation clips '{}', '{}', '{}' for '{}'", clips.idle, clips.move,
				               clips.action, clips.modelPath);
		}
	}

	void AnimationPlaybackSystem::OnPlayStopping(World& world)
	{
		auto& registry = world.GetRegistry();
		for (const auto entity : registry.view<const AnimationSceneClipsComponent>())
			registry.remove<AnimationPlaybackComponent>(entity);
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
