// AnimationPlaybackComponent.h

#pragma once

#include "Graphics/Runtime/AnimationClip.h"
#include "Graphics/Runtime/ClipPlayer.h"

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
		};

		ClipPlayer player;

		[[nodiscard]] bool ConfigureStateClips(StateClips clips);
		void SetMoving(bool moving) noexcept { m_moving = moving; }
		bool ToggleMovementTransition() noexcept;
		void RequestAction() noexcept { m_actionRequested = true; }
		[[nodiscard]] std::optional<State> GetState() const noexcept { return m_state; }

		[[nodiscard]] bool Play(eastl::shared_ptr<const AnimationClip> clip,
		                        ClipPlayer::Mode mode = ClipPlayer::Mode::OneShot);
		[[nodiscard]] ozz::span<const ozz::math::SoaTransform> GetLocalPose() const noexcept
		{
			return {m_localPose.data(), m_localPose.size()};
		}

	  private:
		friend class AnimationPlaybackSystem;

		void Update(float deltaTime);
		[[nodiscard]] bool EnterState(State state);
		void SamplePose();
		void Reset();

		eastl::shared_ptr<const AnimationClip> m_clip;
		std::unique_ptr<ozz::animation::SamplingJob::Context> m_samplingContext;
		std::vector<ozz::math::SoaTransform> m_localPose;
		StateClips m_stateClips;
		std::optional<State> m_state;
		std::optional<glm::vec4> m_tintBeforeAction;
		bool m_moving = false;
		bool m_movementTransitionEnabled = true;
		bool m_actionRequested = false;
	};

} // namespace NeneEngine::ECS
