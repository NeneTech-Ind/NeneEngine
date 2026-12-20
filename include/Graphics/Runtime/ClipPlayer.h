// ClipPlayer.h

#pragma once

namespace NeneEngine
{

	class ClipPlayer
	{
	  public:
		enum class Mode
		{
			OneShot,
			Loop
		};

		enum class State
		{
			Stopped,
			Playing,
			Finished
		};

		[[nodiscard]] bool Play(double clipDurationSeconds, Mode mode = Mode::OneShot,
		                        double startPhase = 0.0) noexcept;
		[[nodiscard]] bool Retarget(double clipDurationSeconds, Mode mode) noexcept;
		void Stop() noexcept;
		[[nodiscard]] bool SetSpeed(double speed) noexcept;
		void Update(double deltaTimeSeconds) noexcept;

		[[nodiscard]] State GetState() const noexcept { return m_state; }
		[[nodiscard]] double GetTimeSeconds() const noexcept { return m_timeSeconds; }
		[[nodiscard]] double GetSpeed() const noexcept { return m_speed; }

	  private:
		State m_state = State::Stopped;
		Mode m_mode = Mode::OneShot;
		double m_clipDurationSeconds = 0.0;
		double m_timeSeconds = 0.0;
		double m_speed = 1.0;
	};

} // namespace NeneEngine
