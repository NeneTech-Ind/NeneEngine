// AnimationPlaybackComponent.h

#pragma once

#include "Graphics/Runtime/AnimationClip.h"
#include "Graphics/Runtime/ClipPlayer.h"
#include "Graphics/Runtime/PoseBlend.h"
#include "Graphics/Runtime/SkeletonPose.h"

#include <EASTL/shared_ptr.h>
#include <glm/vec4.hpp>
#include <memory>
#include <optional>
#include <vector>

namespace NeneEngine::ECS
{

	struct AnimationPlaybackComponent
	{
		enum class State
		{
			Idle,
			Move,
			Action
		};

		struct StateClips
		{
			eastl::shared_ptr<const AnimationClip> idle;
			eastl::shared_ptr<const AnimationClip> move;
			eastl::shared_ptr<const AnimationClip> action;
			double transitionDurationSeconds = 0.25;
		};

		ClipPlayer player;

		[[nodiscard]] bool BindSkeleton(eastl::shared_ptr<const ozz::animation::Skeleton> skeleton);
		[[nodiscard]] bool ConfigureStateClips(StateClips clips, double startPhase = 0.0);
		void SetMoving(bool moving) noexcept { m_moving = moving; }
		bool ToggleMovementTransition() noexcept;
		void RequestAction() noexcept { m_actionRequested = true; }
		[[nodiscard]] std::optional<State> GetState() const noexcept { return m_state; }
		[[nodiscard]] const AnimationClip* GetCurrentClip() const noexcept { return m_clip.get(); }
		[[nodiscard]] double GetNormalizedTime() const noexcept;
		[[nodiscard]] double GetTransitionTargetWeight() const noexcept { return m_poseTransition.GetTargetWeight(); }
		[[nodiscard]] bool IsBlending() const noexcept { return m_poseTransition.IsBlending(); }

		[[nodiscard]] bool Play(eastl::shared_ptr<const AnimationClip> clip,
		                        ClipPlayer::Mode mode = ClipPlayer::Mode::OneShot, double startPhase = 0.0);
		[[nodiscard]] ozz::span<const ozz::math::SoaTransform> GetLocalPose() const noexcept
		{
			return {m_localPose.data(), m_localPose.size()};
		}
		[[nodiscard]] ozz::span<const ozz::math::Float4x4> GetModelSpacePose() const noexcept
		{
			return {m_modelSpacePose.data(), m_modelSpacePose.size()};
		}

	  private:
		friend class AnimationPlaybackSystem;

		void Update(float deltaTime);
		[[nodiscard]] bool EnterState(State state);
		[[nodiscard]] bool PlayClip(eastl::shared_ptr<const AnimationClip> clip, ClipPlayer::Mode mode,
		                            double transitionDurationSeconds, double startPhase = 0.0);
		void SamplePose(float deltaTime);
		void UpdateModelSpacePose();
		void ResetTransition();
		void Reset();

		eastl::shared_ptr<const AnimationClip> m_clip;
		std::unique_ptr<ozz::animation::SamplingJob::Context> m_samplingContext;
		std::vector<ozz::math::SoaTransform> m_localPose;
		std::vector<ozz::math::SoaTransform> m_transitionSource;
		std::vector<ozz::math::SoaTransform> m_transitionTarget;
		PoseTransition m_poseTransition;
		eastl::shared_ptr<const ozz::animation::Skeleton> m_skeleton;
		std::vector<ozz::math::Float4x4> m_modelSpacePose;
		StateClips m_stateClips;
		std::optional<State> m_state;
		std::optional<glm::vec4> m_tintBeforeAction;
		bool m_moving = false;
		bool m_movementTransitionEnabled = true;
		bool m_actionRequested = false;
	};

} // namespace NeneEngine::ECS
