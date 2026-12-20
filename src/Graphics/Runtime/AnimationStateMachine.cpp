// AnimationStateMachine.cpp

#include "Graphics/Runtime/AnimationStateMachine.h"

namespace NeneEngine
{
	const char* AnimationStateMachine::StateName(State state) noexcept
	{
		switch (state)
		{
		case State::Idle:
			return "Idle";
		case State::Move:
			return "Move";
		case State::Action:
			return "Action";
		}
		return "Unknown";
	}

	std::optional<AnimationStateMachine::State> AnimationStateMachine::NextState(State current, bool moving,
	                                                                             bool requested, bool finished) const
	{
		const auto matches = [&](Condition condition)
		{
			switch (condition)
			{
			case Condition::Moving:
				return moving;
			case Condition::NotMoving:
				return !moving;
			case Condition::ActionRequested:
				return requested;
			case Condition::FinishedAndMoving:
				return finished && moving;
			case Condition::FinishedAndNotMoving:
				return finished && !moving;
			}
			return false;
		};

		// The first matching rule wins, including simultaneous input and clip completion.
		for (const auto& transition : transitions)
			if (transition.from == current && matches(transition.condition)) return transition.to;
		return std::nullopt;
	}
} // namespace NeneEngine
