// ClipPlayer.cpp

#include "Graphics/Runtime/ClipPlayer.h"

#include <cmath>

namespace NeneEngine
{

	bool ClipPlayer::Play(double clipDurationSeconds) noexcept
	{
		if (!std::isfinite(clipDurationSeconds) || clipDurationSeconds <= 0.0) return false;

		m_clipDurationSeconds = clipDurationSeconds;
		m_timeSeconds = 0.0;
		m_state = State::Playing;
		return true;
	}

	void ClipPlayer::Stop() noexcept
	{
		m_timeSeconds = 0.0;
		m_state = State::Stopped;
	}

	bool ClipPlayer::SetSpeed(double speed) noexcept
	{
		if (!std::isfinite(speed) || speed <= 0.0) return false;

		m_speed = speed;
		return true;
	}

	void ClipPlayer::Update(double deltaTimeSeconds) noexcept
	{
		if (m_state != State::Playing || !std::isfinite(deltaTimeSeconds) || deltaTimeSeconds <= 0.0) return;

		const double nextTime = m_timeSeconds + deltaTimeSeconds * m_speed;
		if (nextTime >= m_clipDurationSeconds)
		{
			m_timeSeconds = m_clipDurationSeconds;
			m_state = State::Finished;
			return;
		}

		m_timeSeconds = nextTime;
	}

} // namespace NeneEngine
