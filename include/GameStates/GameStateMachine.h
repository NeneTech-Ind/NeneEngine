#pragma once

#include "GameStates/IGameState.h"

#include <EASTL/unique_ptr.h>
#include <EASTL/vector.h>
#include <memory>

namespace NeneEngine
{

	class GameStateMachine
	{
	  public:
		GameStateMachine() = default;
		~GameStateMachine();

		void PushState(eastl::unique_ptr<IGameState> newState);
		void PushPauseState(GameStateContext& context);

		void PopState();
		void PopToBaseState();
		void Clear();

		void Update(float deltaTime);

		void HandleInput();

		[[nodiscard]] bool IsPaused() const;
		void TogglePause();
		void RequestStep();

		bool IsEmpty() const { return m_states.empty(); }

		IGameState* GetCurrentState() const { return m_states.empty() ? nullptr : m_states.back().get(); }

	  private:
		eastl::vector<eastl::unique_ptr<IGameState>> m_states;
	};

} // namespace NeneEngine
