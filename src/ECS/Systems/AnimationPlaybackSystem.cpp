// AnimationPlaybackSystem.cpp

#include "ECS/Systems/AnimationPlaybackSystem.h"

#include "Core/PathResolver.h"
#include "Core/Profiler.h"
#include "Core/ResourceManager.h"
#include "ECS/Components/AnimationPlaybackComponent.h"
#include "ECS/Components/AnimationSceneClipsComponent.h"
#include "ECS/Components/MeshRendererComponent.h"
#include "ECS/Components/SkinnedMeshComponent.h"
#include "ECS/World.h"
#include "Graphics/Loaders/AnimatedModelLoader.h"
#include "Graphics/Loaders/SkeletonLoader.h"
#include "Graphics/Runtime/GeometryBounds.h"
#include "Graphics/Runtime/MeshSkinning.h"
#include "Graphics/Runtime/SceneAssetResolver.h"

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

		void UpdateSkinnedMesh(entt::registry& registry, Entity entity, const AnimationPlaybackComponent& playback)
		{
			const auto* skin = registry.try_get<SkinnedMeshComponent>(entity);
			const auto* renderer = registry.try_get<MeshRendererComponent>(entity);
			if (skin == nullptr || renderer == nullptr || !renderer->visible || !skin->Matches(*renderer)) return;

			auto geometry = eastl::make_shared<MeshData>();
			const bool deformed = DeformSkinnedModel(*skin->model, playback.GetModelSpacePose(), *geometry);
			registry.patch<SkinnedMeshComponent>(entity, [&](SkinnedMeshComponent& mesh)
			{
				mesh.localBounds = deformed ? ComputeLocalBounds(*geometry) : eastl::nullopt;
				mesh.geometry = deformed ? std::move(geometry) : nullptr;
			});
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
			UpdateSkinnedMesh(registry, entity, playback);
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
		NENE_PROFILE_PLOT("Animation Active Instances", activeInstanceCount);
		NENE_PROFILE_PLOT("Animation Update CPU Time (ns)",
		                  std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count());
	}

	void AnimationPlaybackSystem::OnPlayStarted(World& world)
	{
		auto& registry = world.GetRegistry();
		auto view = registry.view<const AnimationSceneClipsComponent>();
		for (const auto entity : view)
		{
			registry.remove<SkinnedMeshComponent>(entity);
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

			const auto* renderer = registry.try_get<MeshRendererComponent>(entity);
			auto skeleton = ResolvePlaybackSkeleton(renderer, clips, model->GetData());
			if (!skeleton) continue;

			AnimationPlaybackComponent playback;
			if (!playback.BindSkeleton(std::move(skeleton)))
			{
				NENE_LOG_ERROR("Could not bind the skeleton for animation model '{}'", clips.modelPath);
				continue;
			}
			if (!playback.ConfigureStateClips(std::move(stateClips), clips.startPhase))
			{
				NENE_LOG_ERROR("Could not configure animation clips '{}', '{}', '{}' for '{}' with startPhase {}",
				               clips.idle, clips.move, clips.action, clips.modelPath, clips.startPhase);
				continue;
			}

			const auto& instance =
			    registry.emplace_or_replace<AnimationPlaybackComponent>(entity, std::move(playback));
			const auto& skin = model->GetData().GetSkinnedModel();
			if (renderer != nullptr &&
			    ResolveAssetPath(renderer->meshPath).lexically_normal() == path.lexically_normal() &&
			    (renderer->meshPart < 0 || (renderer->meshPart == 0 && skin.GetMeshParts().size() == 1)))
			{
				registry.emplace_or_replace<SkinnedMeshComponent>(
				    entity, SkinnedMeshComponent{eastl::shared_ptr<const ImportedSkinnedModel>(model, &skin),
				                                 renderer->meshPath, renderer->meshPart});
				UpdateSkinnedMesh(registry, entity, instance);
			}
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
		registry.clear<SkinnedMeshComponent>();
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
