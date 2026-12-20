// AnimationStateMachine.h

#pragma once

#include "Graphics/Runtime/ClipPlayer.h"

#include <EASTL/shared_ptr.h>
#include <array>
#include <optional>
#include <vector>

namespace NeneEngine
{
	class AnimationClip;

	struct AnimationStateMachine
	{
		enum class State
		{
			Idle,
			Move,
			Action
		};

		enum class Condition
		{
			Moving,
			NotMoving,
			ActionRequested,
			FinishedAndMoving,
			FinishedAndNotMoving
		};

		struct Playback
		{
			eastl::shared_ptr<const AnimationClip> clip;
			ClipPlayer::Mode mode = ClipPlayer::Mode::Loop;
		};

		struct Transition
		{
			State from;
			State to;
			Condition condition;
		};

		State initialState = State::Idle;
		double transitionDurationSeconds = 0.25;
		std::array<Playback, 3> states{};
		std::vector<Transition> transitions;

		[[nodiscard]] static const char* StateName(State state) noexcept;
		[[nodiscard]] const Playback& Get(State state) const noexcept { return states[static_cast<unsigned>(state)]; }
		[[nodiscard]] std::optional<State> NextState(State current, bool moving, bool requested, bool finished) const;
	};
} // namespace NeneEngine
