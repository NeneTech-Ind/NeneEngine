// ClipPlayer.cpp

#include "Graphics/Runtime/ClipPlayer.h"

#include <cmath>

namespace NeneEngine
{

	bool ClipPlayer::Play(double clipDurationSeconds, Mode mode, double startPhase) noexcept
	{
		if (!std::isfinite(clipDurationSeconds) || clipDurationSeconds <= 0.0) return false;
		if (!std::isfinite(startPhase) || startPhase < 0.0 || startPhase >= 1.0) return false;

		m_clipDurationSeconds = clipDurationSeconds;
		m_mode = mode;
		m_timeSeconds = clipDurationSeconds * startPhase;
		m_state = State::Playing;
		return true;
	}

	bool ClipPlayer::Retarget(double clipDurationSeconds, Mode mode) noexcept
	{
		if (m_clipDurationSeconds <= 0.0 || !std::isfinite(clipDurationSeconds) || clipDurationSeconds <= 0.0)
			return false;

		m_timeSeconds = (m_timeSeconds / m_clipDurationSeconds) * clipDurationSeconds;
		m_clipDurationSeconds = clipDurationSeconds;
		m_mode = mode;
		if (m_state == State::Finished && mode == Mode::Loop)
		{
			m_timeSeconds = 0.0;
			m_state = State::Playing;
		}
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

		const double advance = deltaTimeSeconds * m_speed;
		const double nextTime = m_timeSeconds + advance;
		if (nextTime >= m_clipDurationSeconds)
		{
			if (m_mode == Mode::Loop)
			{
				if (!std::isfinite(advance)) return;

				const double remainder = std::fmod(advance, m_clipDurationSeconds);
				const double timeToEnd = m_clipDurationSeconds - m_timeSeconds;
				m_timeSeconds = remainder >= timeToEnd ? remainder - timeToEnd : m_timeSeconds + remainder;
				return;
			}

			m_timeSeconds = m_clipDurationSeconds;
			m_state = State::Finished;
			return;
		}

		m_timeSeconds = nextTime;
	}

} // namespace NeneEngine
