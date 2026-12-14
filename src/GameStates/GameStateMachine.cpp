// GameStateMachine.cpp

#include "GameStates/GameStateMachine.h"
#include "Core/NeneLogger.h"
#include "GameStates/PauseState.h"
#include "GameStates/PlayState.h"

namespace NeneEngine
{

	GameStateMachine::~GameStateMachine()
	{
		Clear();
	}

	void GameStateMachine::PushState(eastl::unique_ptr<IGameState> newState)
	{
		if (!m_states.empty())
		{
			m_states.back()->OnPause();
		}

		m_states.push_back(eastl::move(newState));

		if (!m_states.empty())
		{
			m_states.back()->OnEnter();
			NENE_LOG_INFO("Pushed state: {}", typeid(*m_states.back()).name());
		}
	}

	void GameStateMachine::PushPauseState(GameStateContext& context)
	{
		PushState(eastl::make_unique<PauseState>(context));
	}

	void GameStateMachine::PopState()
	{
		if (m_states.empty()) return;

		m_states.back()->OnExit();
		NENE_LOG_INFO("Popped state: {}", typeid(*m_states.back()).name());

		m_states.pop_back();

		if (!m_states.empty())
		{
			m_states.back()->OnResume();
		}
	}

	void GameStateMachine::PopToBaseState()
	{
		while (m_states.size() > 1) PopState();
	}

	void GameStateMachine::Clear()
	{
		while (!m_states.empty())
		{
			m_states.back()->OnExit();
			NENE_LOG_INFO("Popped state during Clear: {}", typeid(*m_states.back()).name());
			m_states.pop_back();
		}
	}

	void GameStateMachine::Update(float deltaTime)
	{
		// Overlay states can keep lower states ticking by returning false from IsPausing().
		for (int i = static_cast<int>(m_states.size()) - 1; i >= 0; --i)
		{
			auto& state = m_states[static_cast<size_t>(i)];

			state->Update(deltaTime);

			if (state->IsPausing())
			{
				break;
			}
		}
	}

	void GameStateMachine::HandleInput()
	{
		if (!m_states.empty())
		{
			m_states.back()->HandleInput();
		}
	}

	bool GameStateMachine::IsPaused() const
	{
		return dynamic_cast<const PauseState*>(GetCurrentState()) != nullptr;
	}

	void GameStateMachine::TogglePause()
	{
		if (IsPaused())
			PopState();
		else if (auto* playState = dynamic_cast<PlayState*>(GetCurrentState()))
			playState->Pause();
	}

	void GameStateMachine::RequestStep()
	{
		if (auto* pauseState = dynamic_cast<PauseState*>(GetCurrentState())) pauseState->RequestStep();
	}

} // namespace NeneEngine
