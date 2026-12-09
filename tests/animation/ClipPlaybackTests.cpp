// ClipPlaybackTests.cpp

#include "Graphics/Runtime/ClipPlayer.h"

#include <cstdlib>
#include <initializer_list>
#include <iostream>
#include <limits>

namespace
{

	using NeneEngine::ClipPlayer;
	using State = ClipPlayer::State;

	void Expect(bool condition, const char* message)
	{
		if (condition) return;

		std::cerr << message << '\n';
		std::exit(EXIT_FAILURE);
	}

	void CheckPlaybackControls()
	{
		ClipPlayer player;
		constexpr double clipDurationSeconds = 2.0;
		Expect(player.GetState() == State::Stopped && player.GetSpeed() == 1.0, "Invalid initial playback state");

		Expect(player.Play(clipDurationSeconds), "A clip with a valid duration should start");
		player.Update(0.5);
		Expect(player.GetState() == State::Playing && player.GetTimeSeconds() == 0.5, "Expected 0.5 s at 1x speed");

		Expect(player.SetSpeed(2.0), "Expected to accept 2x speed");
		Expect(player.GetTimeSeconds() == 0.5, "Changing speed must preserve the current position");
		player.Update(0.5);
		Expect(player.GetTimeSeconds() == 1.5, "Expected a 1 s advance at 2x speed");

		player.Update(1.0);
		Expect(player.GetState() == State::Finished && player.GetTimeSeconds() == clipDurationSeconds,
		       "An update past the end should finish at the clip duration");
		player.Update(1.0);
		Expect(player.GetTimeSeconds() == clipDurationSeconds, "A finished clip must retain its final time");

		Expect(player.Play(clipDurationSeconds), "Expected to replay a finished clip");
		Expect(player.GetState() == State::Playing && player.GetTimeSeconds() == 0.0, "Replay should start at zero");
		player.Update(0.25);
		Expect(player.GetTimeSeconds() == 0.5, "Replay should retain the configured speed");

		player.Stop();
		player.Update(1.0);
		Expect(player.GetState() == State::Stopped && player.GetTimeSeconds() == 0.0,
		       "A stopped clip must stay at zero");
		Expect(player.Play(clipDurationSeconds), "Expected to start again after stopping");
		player.Update(1.0);
		Expect(player.GetState() == State::Finished && player.GetTimeSeconds() == clipDurationSeconds,
		       "Reaching the exact end should finish playback");
	}

	void CheckInvalidInputs()
	{
		ClipPlayer player;
		Expect(player.Play(2.0) && player.SetSpeed(2.0), "Expected to start playback at 2x speed");
		player.Update(0.25);

		constexpr double infinity = std::numeric_limits<double>::infinity();
		const double nan = std::numeric_limits<double>::quiet_NaN();
		for (const double value : {0.0, -1.0, infinity, nan})
		{
			Expect(!player.Play(value), "Expected to reject invalid clip duration");
			Expect(!player.SetSpeed(value), "Expected to reject invalid playback speed");
			player.Update(value);
			Expect(player.GetTimeSeconds() == 0.5 && player.GetSpeed() == 2.0 && player.GetState() == State::Playing,
			       "Invalid input must preserve playback state");
		}
	}

} // namespace

int main()
{
	CheckPlaybackControls();
	CheckInvalidInputs();
}
