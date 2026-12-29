// AnimationPlaybackSystem.cpp

#include "ECS/Systems/AnimationPlaybackSystem.h"

#include "Core/JobSystem.h"
#include "Core/PathResolver.h"
#include "Core/Profiler.h"
#include "Core/ResourceManager.h"
#include "ECS/Components/AnimationPlaybackComponent.h"
#include "ECS/Components/AnimationSceneClipsComponent.h"
#include "ECS/Components/CameraComponent.h"
#include "ECS/Components/MeshRendererComponent.h"
#include "ECS/Components/SkinnedMeshComponent.h"
#include "ECS/World.h"
#include "ECS/WorldPosition.h"
#include "Graphics/Loaders/AnimatedModelLoader.h"
#include "Graphics/Loaders/AnimationStateMachineLoader.h"
#include "Graphics/Loaders/SkeletonLoader.h"
#include "Graphics/Backend/IRenderAdapter.h"
#include "Graphics/Runtime/GeometryBounds.h"
#include "Graphics/Runtime/MeshSkinning.h"
#include "Graphics/Runtime/SceneAssetResolver.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <utility>

namespace NeneEngine::ECS
{
	namespace
	{
		constexpr uint32_t kMinPoseJobRange = 4;
		constexpr uint32_t kMinParallelInstances = 2 * kMinPoseJobRange;
		constexpr std::size_t kMinParallelSoaTracks = 1024;

		bool IsPoseScheduled(std::uint64_t frame, Entity entity, uint32_t interval)
		{
			return (frame + entt::to_integral(entity)) % interval == 0;
		}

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

		std::optional<AnimationStateMachine> ReadStateMachine(
		    const AnimationSceneClipsComponent& clips, const ResourceManager::ResourcePtr<ImportedAnimatedModel>& model)
		{
			try
			{
				const auto path = ResolveFromExecutionRoots(PathFromUtf8(clips.stateMachinePath));
				if (path.empty()) throw std::runtime_error("File not found");
				const eastl::shared_ptr<const ImportedAnimatedModel> data(model, &model->GetData());
				return LoadAnimationStateMachineFromFile(path, data, {clips.idle, clips.move, clips.action});
			}
			catch (const std::exception& error)
			{
				NENE_LOG_ERROR("{} in '{}'", error.what(), clips.modelPath);
				NENE_LOG_ERROR("Could not load animation state machine '{}'", clips.stateMachinePath);
				return std::nullopt;
			}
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

		eastl::optional<glm::dvec3> FindLODCamera(const entt::registry& registry, const AnimationSettings& settings)
		{
			if (!settings.enableLOD || !std::isfinite(settings.mediumDistance) ||
			    !std::isfinite(settings.farDistance) || settings.mediumDistance < 0.0f ||
			    settings.farDistance <= settings.mediumDistance)
				return eastl::nullopt;

			for (const auto [entity, camera, transform] :
			     registry.view<const CameraComponent, const TransformComponent>().each())
				if (camera.isPrimary) return FindWorldPosition(registry, entity, transform);
			return eastl::nullopt;
		}

		AnimationLOD SelectLOD(double distanceSquared, const AnimationSettings& settings,
		                       const AnimationLODInfo& previous)
		{
			// Classify a new instance at the exact thresholds, then use a small dead band to avoid flicker.
			const double margin = previous.distanceSquared
			                          ? (std::min)(0.25f, (settings.farDistance - settings.mediumDistance) * 0.25f)
			                          : 0.0;
			const double farThreshold = settings.farDistance + (previous.level == AnimationLOD::Far ? -margin : margin);
			const double medium =
			    (std::max)(0.0, settings.mediumDistance + (previous.level == AnimationLOD::Near ? margin : -margin));
			if (distanceSquared >= farThreshold * farThreshold) return AnimationLOD::Far;
			if (distanceSquared >= medium * medium) return AnimationLOD::Medium;
			return AnimationLOD::Near;
		}

		std::optional<double> DistanceSquared(const entt::registry& registry, Entity entity,
		                                      const eastl::optional<glm::dvec3>& camera)
		{
			if (!camera) return std::nullopt;
			const auto* transform = registry.try_get<TransformComponent>(entity);
			if (!transform) return std::nullopt;
			const auto position = FindWorldPosition(registry, entity, *transform);
			if (!position) return std::nullopt;
			const auto offset = *position - *camera;
			const double squared = glm::dot(offset, offset);
			if (!std::isfinite(squared)) return std::nullopt;
			return squared;
		}

		bool UpdateLOD(std::optional<double> distanceSquared, const AnimationSettings& settings, AnimationLODInfo& info)
		{
			const auto level = distanceSquared ? SelectLOD(*distanceSquared, settings, info) : AnimationLOD::Near;
			std::uint32_t interval = 1;
			if (level == AnimationLOD::Medium)
				interval = (std::max)(1u, settings.mediumUpdateInterval);
			else if (level == AnimationLOD::Far)
				interval = (std::max)(1u, settings.farUpdateInterval);
			const bool changed = info.level != level || info.updateInterval != interval;
			info.level = level;
			info.updateInterval = interval;
			info.distanceSquared = distanceSquared;
			return changed;
		}

		const SkinnedMeshComponent* VisibleSkin(const entt::registry& registry, Entity entity)
		{
			const auto* skin = registry.try_get<SkinnedMeshComponent>(entity);
			const auto* renderer = registry.try_get<MeshRendererComponent>(entity);
			return skin && renderer && renderer->visible && skin->Matches(*renderer) ? skin : nullptr;
		}

		bool PublishCpuSkin(entt::registry& registry, Entity entity, const SkinnedMeshComponent& skin,
		                    ozz::span<const ozz::math::Float4x4> pose)
		{
			auto geometry = eastl::make_shared<MeshData>();
			const bool deformed = DeformSkinnedModel(*skin.model, pose, *geometry);
			auto& work = registry.ctx().emplace<SkinningWorkStats>();
			++work.cpuDeformations;
			if (const auto* settings = registry.ctx().find<SkinningSettings>();
			    settings && settings->mode == SkinningMode::Auto)
				++work.cpuFallbacks;
			registry.patch<SkinnedMeshComponent>(entity,
			                                     [&](SkinnedMeshComponent& mesh)
			                                     {
				                                     mesh.localBounds =
				                                         deformed ? ComputeLocalBounds(*geometry) : eastl::nullopt;
				                                     mesh.geometry = deformed ? std::move(geometry) : nullptr;
				                                     mesh.palette.reset();
				                                     mesh.needsCpuFallback = false;
			                                     });
			return deformed;
		}

		bool PublishSkinPose(entt::registry& registry, Entity entity, const SkinnedMeshComponent& skin,
		                     ozz::span<const ozz::math::Float4x4> pose)
		{
			if (skin.selectedSource == SkinGeometrySource::GPU)
			{
				const auto& packed = *skin.model->GetPackedGeometry();
				auto palette = eastl::make_shared<eastl::vector<glm::mat4>>();
				if (packed.BuildPalette(pose, *palette))
				{
					const auto bounds = packed.ComputeLocalBounds({palette->data(), palette->size()});
					registry.patch<SkinnedMeshComponent>(entity, [&](auto& mesh)
					                                     {
						                                     mesh.palette = std::move(palette);
						                                     mesh.geometry.reset();
						                                     mesh.localBounds = bounds;
						                                     mesh.paletteFailed = false;
					                                     });
					++registry.ctx().emplace<SkinningWorkStats>().palettesBuilt;
					return true;
				}
				registry.get<SkinnedMeshComponent>(entity).paletteFailed = true;
			}
			return PublishCpuSkin(registry, entity, skin, pose);
		}

		bool UpdateSkinPose(entt::registry& registry, Entity entity, const SkinnedMeshComponent& skin,
		                    const AnimationPlaybackComponent& playback)
		{
			const auto pose = playback.GetModelSpacePose();
			if (const auto* settings = registry.ctx().find<SkinningSettings>();
			    settings && settings->mode == SkinningMode::Auto)
			{
				auto snapshot = eastl::make_shared<SkinPose>();
				snapshot->matrices.assign(pose.begin(), pose.end());
				registry.get<SkinnedMeshComponent>(entity).lastPose = std::move(snapshot);
			}
			else if (skin.lastPose)
				registry.get<SkinnedMeshComponent>(entity).lastPose.reset();
			return PublishSkinPose(registry, entity, skin, pose);
		}

		eastl::shared_ptr<const IGPUSkinGeometry> ResolveSkinResources(
		    IRenderAdapter& renderer, SceneAssetResolver* assets, ResourceLoadQueue& loads,
		    const MeshRendererComponent& material, const eastl::shared_ptr<const PackedSkinnedGeometry>& geometry)
		{
			const auto binding = renderer.ResolveSkinGeometry(geometry, loads);
			if (binding.state != ResourceLoadState::Ready || !binding.geometry) return {};
			ShaderId shader{};
			TextureId texture{};
			if (!material.shaderPath.empty())
			{
				if (!assets || assets->GetShaderState(material.shaderPath, renderer) != ResourceLoadState::Ready)
					return {};
				shader = assets->Shader(material.shaderPath, renderer).shaderId;
			}
			if (!material.texturePath.empty())
			{
				if (!assets || assets->GetTextureState(material.texturePath, renderer) != ResourceLoadState::Ready)
					return {};
				texture = assets->Texture(material.texturePath, renderer).textureId;
			}
			if (!renderer.SupportsSkinMaterial(shader, texture)) return {};
			return binding.geometry;
		}
	} // namespace

	void AnimationPlaybackSystem::PrepareSkinning(World& world, SceneAssetResolver* assets, ResourceLoadQueue* loads,
	                                              eastl::span<IRenderAdapter* const> renderers, bool finalize)
	{
		auto& registry = world.GetRegistry();
		auto* settings = registry.ctx().find<SkinningSettings>();
		if (!settings || (settings->mode == SkinningMode::ForceCPU && !settings->hasGpuSelection)) return;
		const bool useGpu = settings->mode == SkinningMode::Auto && loads && !renderers.empty() &&
		                    std::ranges::all_of(renderers, [](auto* renderer)
		                                        { return renderer && renderer->SupportsSkinGeometry(); });
		bool pendingFallback = false;
		const auto selectCpu = [&](Entity entity, SkinnedMeshComponent& skin)
		{
			skin.gpuGeometry.clear();
			if (skin.selectedSource == SkinGeometrySource::GPU) skin.needsCpuFallback = true;
			skin.selectedSource = SkinGeometrySource::CPU;
			skin.paletteFailed = false;
			if (finalize && skin.needsCpuFallback && skin.lastPose && VisibleSkin(registry, entity))
			{
				const auto& pose = skin.lastPose->matrices;
				PublishCpuSkin(registry, entity, skin, {pose.data(), pose.size()});
			}
			pendingFallback |= skin.needsCpuFallback;
		};

		eastl::vector<Entity> candidates;
		size_t paletteCount = 0;
		for (auto [entity, skin] : registry.view<SkinnedMeshComponent>().each())
		{
			const auto* material = registry.try_get<MeshRendererComponent>(entity);
			if (!useGpu || !material || !material->visible || !skin.Matches(*material) ||
			    !skin.model || !skin.model->GetPackedGeometry())
			{
				selectCpu(entity, skin);
				continue;
			}
			const auto& packed = *skin.model->GetPackedGeometry();
			const eastl::shared_ptr<const PackedSkinnedGeometry> geometry(skin.model, &packed);
			bool ready = packed.GetPaletteSize() != 0 && packed.GetPaletteSize() <= SIZE_MAX - paletteCount;
			skin.gpuGeometry.clear();
			for (auto* renderer : renderers)
			{
				auto handle = ResolveSkinResources(*renderer, assets, *loads, *material, geometry);
				if (handle)
					skin.gpuGeometry.insert_or_assign(renderer->GetResourceDomainKey(), std::move(handle));
				else
					ready = false;
			}
			if (!ready)
			{
				selectCpu(entity, skin);
				continue;
			}
			paletteCount += packed.GetPaletteSize();
			candidates.push_back(entity);
		}

		const bool reserved = !candidates.empty() && std::ranges::all_of(renderers, [paletteCount](auto* renderer)
		                                                               { return renderer->ReserveSkinPalettes(paletteCount); });
		for (Entity entity : candidates)
		{
			auto& skin = registry.get<SkinnedMeshComponent>(entity);
			if (!reserved)
			{
				selectCpu(entity, skin);
				continue;
			}
			skin.selectedSource = SkinGeometrySource::GPU;
			skin.needsCpuFallback = false;
			if (!finalize || skin.palette || skin.paletteFailed) continue;
			if (skin.lastPose)
			{
				const auto& pose = skin.lastPose->matrices;
				PublishSkinPose(registry, entity, skin, {pose.data(), pose.size()});
			}
			else if (const auto* playback = registry.try_get<AnimationPlaybackComponent>(entity))
				UpdateSkinPose(registry, entity, skin, *playback);
		}
		registry.ctx().get<SkinningSettings>().hasGpuSelection = reserved || pendingFallback;
	}

	bool AnimationPlaybackSystem::ReloadStateMachine(World& world, Entity entity)
	{
		auto& registry = world.GetRegistry();
		if (!registry.valid(entity)) return false;
		auto* playback = registry.try_get<AnimationPlaybackComponent>(entity);
		const auto* clips = registry.try_get<AnimationSceneClipsComponent>(entity);
		if (!playback || !clips || clips->stateMachinePath.empty()) return false;

		playback->m_lastReloadResult = false;
		const auto path = ResolveFromExecutionRoots(PathFromUtf8(clips->modelPath));
		if (path.empty())
		{
			NENE_LOG_ERROR("Animation model was not found: '{}'", clips->modelPath);
			return false;
		}
		const auto model = ResourceManager::GetInstance().Load<ImportedAnimatedModel>(GenericPathToUtf8(path));
		if (!model) return false;
		auto machine = ReadStateMachine(*clips, model);
		if (!machine || !playback->ApplyStateMachine(std::move(*machine), 0.0, true))
		{
			NENE_LOG_ERROR("Animation reload failed for '{}', keeping previous configuration", clips->stateMachinePath);
			return false;
		}

		playback->m_lastReloadResult = true;
		if (auto* renderer = registry.try_get<MeshRendererComponent>(entity))
		{
			const bool inAction = playback->GetState() == AnimationPlaybackComponent::State::Action;
			UpdateActionTint(*renderer, playback->m_tintBeforeAction, inAction ? clips->actionTint : std::nullopt);
		}
		playback->EvaluatePose();
		++playback->m_lod.poseEvaluations;
		playback->m_forcePoseUpdate = true;
		if (const auto* skin = VisibleSkin(registry, entity)) UpdateSkinPose(registry, entity, *skin, *playback);
		NENE_LOG_INFO("Reloaded animation state machine '{}' in state '{}'", clips->stateMachinePath,
		              AnimationStateMachine::StateName(*playback->GetState()));
		return true;
	}

	void AnimationPlaybackSystem::Update(World& world, float deltaTime)
	{
		auto& registry = world.GetRegistry();
		AnimationPlaybackStats stats;
		const auto startedAt = std::chrono::steady_clock::now();
		const auto settings = registry.ctx().emplace<AnimationSettings>();
		const auto camera = FindLODCamera(registry, settings);

		m_poseUpdates.clear();
		const auto instances = registry.view<AnimationPlaybackComponent>();
		const bool allowJobs = settings.useJobSystem && m_jobs && instances.size() >= kMinParallelInstances &&
		                       m_jobs->GetComputeWorkerCount() > 0;
		std::size_t scheduledSoaTracks = 0;
		for (auto [entity, playback] : instances.each())
		{
			const auto* skin = VisibleSkin(registry, entity);
			const bool appeared = skin && (!playback.m_skinVisible || !skin->HasPoseGeometry());
			m_poseUpdates.push_back(
			    {entity, &playback, skin, DistanceSquared(registry, entity, camera), playback.GetState(), appeared});
			if (allowJobs && scheduledSoaTracks < kMinParallelSoaTracks && playback.m_clip &&
			    (appeared || playback.m_forcePoseUpdate ||
			     IsPoseScheduled(m_updateIndex, entity, playback.m_lod.updateInterval)))
				scheduledSoaTracks += playback.GetLocalPose().size();
		}

		const auto evaluate = [this, &settings, deltaTime](uint32_t begin, uint32_t end)
		{
			for (uint32_t index = begin; index < end; ++index)
			{
				auto& update = m_poseUpdates[index];
				auto& playback = *update.playback;
				const bool enteredState = playback.UpdatePlayback(deltaTime);
				if (!playback.m_clip) continue;

				auto& lod = playback.m_lod;
				const bool changed = UpdateLOD(update.distanceSquared, settings, lod);
				playback.m_skinVisible = update.skin != nullptr;

				// Stagger work by entity so distant meshes do not all deform in the same frame.
				const bool scheduled = IsPoseScheduled(m_updateIndex, update.entity, lod.updateInterval);
				if (scheduled || changed || update.skinAppeared || playback.m_forcePoseUpdate)
				{
					if (!enteredState) playback.EvaluatePose();
					playback.m_forcePoseUpdate = false;
					++lod.poseEvaluations;
					update.evaluated = true;
				}
			}
		};
		const auto poseStartedAt = std::chrono::steady_clock::now();
		const auto count = static_cast<uint32_t>(m_poseUpdates.size());
		JobHandle job;
		if (allowJobs && scheduledSoaTracks >= kMinParallelSoaTracks)
			job = m_jobs->ParallelFor("Animation Pose Evaluation", count, kMinPoseJobRange, evaluate);

		if (job.IsValid())
		{
			m_jobs->Wait(job);
			if (job.HasFailed()) throw std::runtime_error("Animation pose evaluation failed");
			stats.usedJobSystem = true;
		}
		else
			evaluate(0, count);
		const auto poseElapsed = std::chrono::steady_clock::now() - poseStartedAt;
		stats.poseUpdateMs = std::chrono::duration<float, std::milli>(poseElapsed).count();

		for (const auto& update : m_poseUpdates)
		{
			const auto entity = update.entity;
			auto& playback = *update.playback;
			if (!playback.m_clip) continue;
			++stats.activeInstanceCount;
			switch (playback.m_lod.level)
			{
			case AnimationLOD::Near:
				++stats.nearInstanceCount;
				break;
			case AnimationLOD::Medium:
				++stats.mediumInstanceCount;
				break;
			case AnimationLOD::Far:
				++stats.farInstanceCount;
				break;
			}

			if (update.evaluated)
			{
				++stats.evaluatedPoseCount;
				if (update.skin && UpdateSkinPose(registry, entity, *update.skin, playback)) ++stats.skinnedMeshCount;
			}
			else
				++stats.skippedPoseCount;

			const auto* clips = registry.try_get<AnimationSceneClipsComponent>(entity);
			if (!clips) continue;
			const auto state = playback.GetState();
			if (clips->liveControls && state && state != update.previousState)
			{
				NENE_LOG_INFO("Animation state: {}", AnimationStateMachine::StateName(*state));
			}
			if (!clips->actionTint) continue;
			if (auto* renderer = registry.try_get<MeshRendererComponent>(entity))
			{
				const bool inAction = state == AnimationPlaybackComponent::State::Action;
				UpdateActionTint(*renderer, playback.m_tintBeforeAction, inAction ? clips->actionTint : std::nullopt);
			}
		}
		++m_updateIndex;
		const auto elapsed = std::chrono::steady_clock::now() - startedAt;
		stats.updateMs = std::chrono::duration<float, std::milli>(elapsed).count();
		NENE_PROFILE_PLOT("Animation Active Instances", stats.activeInstanceCount);
		NENE_PROFILE_PLOT("Animation Evaluated Poses", stats.evaluatedPoseCount);
		NENE_PROFILE_PLOT("Animation Skipped Poses", stats.skippedPoseCount);
		NENE_PROFILE_PLOT("Animation Skinned Meshes", stats.skinnedMeshCount);
		if (const auto* work = registry.ctx().find<SkinningWorkStats>())
		{
			NENE_PROFILE_PLOT("CPU Skin Deformations", work->cpuDeformations);
			NENE_PROFILE_PLOT("Skin Palettes Built", work->palettesBuilt);
			NENE_PROFILE_PLOT("CPU Skin Fallbacks", work->cpuFallbacks);
		}
		NENE_PROFILE_PLOT("Animation Near Instances", stats.nearInstanceCount);
		NENE_PROFILE_PLOT("Animation Medium Instances", stats.mediumInstanceCount);
		NENE_PROFILE_PLOT("Animation Far Instances", stats.farInstanceCount);
		NENE_PROFILE_PLOT("Animation Pose Update CPU Time (ns)",
		                  std::chrono::duration_cast<std::chrono::nanoseconds>(poseElapsed).count());
		NENE_PROFILE_PLOT("Animation Update CPU Time (ns)",
		                  std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count());
		registry.ctx().insert_or_assign(std::move(stats));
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

			const auto* renderer = registry.try_get<MeshRendererComponent>(entity);
			auto skeleton = ResolvePlaybackSkeleton(renderer, clips, model->GetData());
			if (!skeleton) continue;

			AnimationPlaybackComponent playback;
			if (!playback.BindSkeleton(std::move(skeleton)))
			{
				NENE_LOG_ERROR("Could not bind the skeleton for animation model '{}'", clips.modelPath);
				continue;
			}
			if (!clips.stateMachinePath.empty())
			{
				auto machine = ReadStateMachine(clips, model);
				if (!machine || !playback.ApplyStateMachine(std::move(*machine), clips.startPhase, false)) continue;
			}
			else
			{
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

				if (!playback.ConfigureStateClips(std::move(stateClips), clips.startPhase))
				{
					NENE_LOG_ERROR("Could not configure animation clips '{}', '{}', '{}' for '{}' with startPhase {}",
					               clips.idle, clips.move, clips.action, clips.modelPath, clips.startPhase);
					continue;
				}
			}

			const auto& instance = registry.emplace_or_replace<AnimationPlaybackComponent>(entity, std::move(playback));
			const auto& skin = model->GetData().GetSkinnedModel();
			if (renderer != nullptr &&
			    ResolveAssetPath(renderer->meshPath).lexically_normal() == path.lexically_normal() &&
			    (renderer->meshPart < 0 || (renderer->meshPart == 0 && skin.GetMeshParts().size() == 1)))
			{
				registry.emplace_or_replace<SkinnedMeshComponent>(
				    entity, SkinnedMeshComponent{eastl::shared_ptr<const ImportedSkinnedModel>(model, &skin),
				                                 renderer->meshPath, renderer->meshPart});
				if (const auto* visible = VisibleSkin(registry, entity))
					UpdateSkinPose(registry, entity, *visible, instance);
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
		m_updateIndex = 0;
		m_poseUpdates.clear();
		registry.ctx().erase<AnimationPlaybackStats>();
		registry.ctx().erase<SkinningWorkStats>();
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
