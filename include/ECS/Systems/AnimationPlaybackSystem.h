// AnimationPlaybackSystem.h

#pragma once

#include "ECS/Systems/ISystem.h"
#include "Graphics/Runtime/AnimationStateMachine.h"

#include <EASTL/span.h>
#include <EASTL/vector.h>
#include <cstdint>
#include <optional>

namespace NeneEngine
{
	class IRenderAdapter;
	class JobSystem;
	class ResourceLoadQueue;
	class SceneAssetResolver;
}

namespace NeneEngine::ECS
{

	struct AnimationPlaybackComponent;
	struct SkinnedMeshComponent;

	struct AnimationPlaybackStats
	{
		std::uint32_t activeInstanceCount = 0;
		float updateMs = 0.0f;
		std::uint32_t evaluatedPoseCount = 0;
		std::uint32_t skippedPoseCount = 0;
		std::uint32_t skinnedMeshCount = 0;
		std::uint32_t nearInstanceCount = 0;
		std::uint32_t mediumInstanceCount = 0;
		std::uint32_t farInstanceCount = 0;
		float poseUpdateMs = 0.0f;
		bool usedJobSystem = false;
	};

	// Totals for the Play session, including representation changes outside the animation update.
	struct SkinningWorkStats
	{
		uint64_t cpuDeformations = 0;
		uint64_t palettesBuilt = 0;
		uint64_t cpuFallbacks = 0;
	};

	class AnimationPlaybackSystem final : public ISystem
	{
	  public:
		explicit AnimationPlaybackSystem(JobSystem* jobs = nullptr) : m_jobs(jobs) {}

		// Called on the main thread between world updates, including while Play is paused.
		[[nodiscard]] static bool ReloadStateMachine(World& world, Entity entity);
		static void PrepareSkinning(World& world, SceneAssetResolver* assets, ResourceLoadQueue* loads,
		                            eastl::span<IRenderAdapter* const> renderers, bool finalize = true);
		void Update(World& world, float deltaTime) override;
		void OnPlayStarted(World& world) override;
		void OnPlayStopping(World& world) override;
		void OnSceneRestored(World& world) override;

	  private:
		struct PoseUpdate
		{
			Entity entity;
			AnimationPlaybackComponent* playback;
			const SkinnedMeshComponent* skin;
			std::optional<double> distanceSquared;
			std::optional<AnimationStateMachine::State> previousState;
			bool skinAppeared;
			bool evaluated = false;
		};

		void ResetPlayback(World& world);

		JobSystem* m_jobs;
		eastl::vector<PoseUpdate> m_poseUpdates;
		std::uint64_t m_updateIndex = 0;
	};

} // namespace NeneEngine::ECS
