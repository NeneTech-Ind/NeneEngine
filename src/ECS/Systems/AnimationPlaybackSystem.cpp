// AnimationPlaybackSystem.cpp

#include "ECS/Systems/AnimationPlaybackSystem.h"

#include "Core/PathResolver.h"
#include "Core/ResourceManager.h"
#include "ECS/Components/AnimationPlaybackComponent.h"
#include "ECS/Components/AnimationSceneClipsComponent.h"
#include "ECS/Components/MeshRendererComponent.h"
#include "ECS/World.h"
#include "Graphics/Loaders/AnimatedModelLoader.h"
#include "Graphics/Loaders/SkeletonLoader.h"

#include <chrono>
#include <utility>

namespace NeneEngine::ECS
{
	namespace
	{
		eastl::shared_ptr<const ozz::animation::Skeleton> ResolvePlaybackSkeleton(
		    const MeshRendererComponent* renderer, const AnimationSceneClipsComponent& clips,
		    const ImportedAnimatedModel& model)
		{
			if (!renderer || renderer->meshPath.empty() || renderer->meshPath == clips.modelPath)
				return model.GetSkeleton().GetSharedSkeleton();

			const auto meshPath = ResolveFromExecutionRoots(PathFromUtf8(renderer->meshPath));
			if (meshPath.empty())
			{
				NENE_LOG_ERROR("Animation target mesh was not found: '{}'", renderer->meshPath);
				return {};
			}
			const auto target = ResourceManager::GetInstance().Load<ImportedSkeleton>(GenericPathToUtf8(meshPath));
			if (!target) return {};
			return target->GetData().GetSharedSkeleton();
		}

		void UpdateActionTint(MeshRendererComponent& renderer, std::optional<glm::vec4>& previousTint,
		                      const std::optional<glm::vec4>& actionTint)
		{
			if (actionTint && !previousTint)
			{
				previousTint = renderer.tint;
				renderer.tint = *actionTint;
			}
			else if (!actionTint && previousTint)
			{
				renderer.tint = *previousTint;
				previousTint.reset();
			}
		}
	} // namespace

	void AnimationPlaybackSystem::Update(World& world, float deltaTime)
	{
		auto& registry = world.GetRegistry();
		std::uint32_t activeInstanceCount = 0;
		auto view = registry.view<AnimationPlaybackComponent>();
		const auto startedAt = std::chrono::steady_clock::now();
		for (auto [entity, playback] : view.each())
		{
			const auto previousState = playback.GetState();
			playback.Update(deltaTime);
			if (playback.m_clip) ++activeInstanceCount;
			const auto* clips = registry.try_get<AnimationSceneClipsComponent>(entity);
			if (!clips) continue;
			const auto state = playback.GetState();
			if (clips->liveControls && state && state != previousState)
			{
				constexpr const char* stateNames[] = {"Idle", "Move", "Action"};
				NENE_LOG_INFO("Animation state: {}", stateNames[static_cast<unsigned>(*state)]);
			}
			if (!clips->actionTint) continue;
			if (auto* renderer = registry.try_get<MeshRendererComponent>(entity))
			{
				const bool inAction = state == AnimationPlaybackComponent::State::Action;
				UpdateActionTint(*renderer, playback.m_tintBeforeAction, inAction ? clips->actionTint : std::nullopt);
			}
		}
		const auto elapsed = std::chrono::steady_clock::now() - startedAt;
		const float updateMs = std::chrono::duration<float, std::milli>(elapsed).count();
		registry.ctx().insert_or_assign(AnimationPlaybackStats{activeInstanceCount, updateMs});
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

			const auto findClip = [&model, &clips](const std::string& name, const char* state)
			{
				const auto* clip = model->GetData().FindClip(name);
				if (!clip)
				{
					NENE_LOG_ERROR("Animation clip '{}' for state '{}' was not found in '{}'", name, state,
					               clips.modelPath);
					return eastl::shared_ptr<const AnimationClip>{};
				}
				return eastl::shared_ptr<const AnimationClip>(model, clip);
			};
			AnimationPlaybackComponent::StateClips stateClips{
			    findClip(clips.idle, "Idle"), findClip(clips.move, "Move"), findClip(clips.action, "Action")};
			if (!stateClips.idle || !stateClips.move || !stateClips.action) continue;

			auto skeleton =
			    ResolvePlaybackSkeleton(registry.try_get<MeshRendererComponent>(entity), clips, model->GetData());
			if (!skeleton) continue;

			AnimationPlaybackComponent playback;
			if (!playback.BindSkeleton(std::move(skeleton)))
			{
				NENE_LOG_ERROR("Could not bind the skeleton for animation model '{}'", clips.modelPath);
				continue;
			}
			if (playback.ConfigureStateClips(std::move(stateClips)))
				registry.emplace_or_replace<AnimationPlaybackComponent>(entity, std::move(playback));
		}
	}

	void AnimationPlaybackSystem::OnPlayStopping(World& world)
	{
		ResetPlayback(world);
		auto& registry = world.GetRegistry();
		for (const auto entity : registry.view<const AnimationSceneClipsComponent>())
			registry.remove<AnimationPlaybackComponent>(entity);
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
		for (auto [entity, playback] : view.each())
		{
			if (playback.m_tintBeforeAction)
			{
				if (auto* renderer = registry.try_get<MeshRendererComponent>(entity))
					UpdateActionTint(*renderer, playback.m_tintBeforeAction, std::nullopt);
			}
			playback.Reset();
		}
	}

} // namespace NeneEngine::ECS
