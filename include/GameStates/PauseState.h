// PauseState.h

#pragma once

#include "IGameState.h"

namespace NeneEngine
{

	class PauseState final : public IGameState
	{
	  public:
		explicit PauseState(GameStateContext& context) : IGameState(context) {}

		void RequestStep() { m_stepRequested = true; }

		void OnEnter() override;
		void OnPause() override;
		void OnResume() override;
		void OnExit() override;
		void Update(float dt) override;
		void HandleInput() override;

	  private:
		bool m_stepRequested = false;
	};

} // namespace NeneEngine
