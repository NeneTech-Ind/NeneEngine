// ClipPlaybackTests.cpp

#include "ECS/Components/AnimationPlaybackComponent.h"
#include "ECS/Systems/AnimationPlaybackSystem.h"
#include "ECS/World.h"
#include "Graphics/Loaders/AnimatedModelLoader.h"
#include "Graphics/Runtime/ClipPlayer.h"

#include <EASTL/shared_ptr.h>
#include <ozz/animation/offline/animation_builder.h>
#include <ozz/animation/offline/raw_animation.h>

#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <iostream>
#include <limits>

namespace
{

	using NeneEngine::ClipPlayer;
	using Mode = ClipPlayer::Mode;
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

	void CheckPlaybackModes()
	{
		ClipPlayer player;
		constexpr double clipDurationSeconds = 2.0;
		Expect(player.Play(clipDurationSeconds, Mode::Loop), "Expected looping playback to start");

		player.Update(2.0);
		Expect(player.GetState() == State::Playing && player.GetTimeSeconds() == 0.0,
		       "A loop should wrap to zero at the exact end");
		player.Update(4.5);
		Expect(player.GetState() == State::Playing && player.GetTimeSeconds() == 0.5,
		       "A loop should retain the remainder after crossing multiple ends");

		Expect(player.SetSpeed(2.0), "Expected to accept 2x loop speed");
		player.Update(1.0);
		Expect(player.GetState() == State::Playing && player.GetTimeSeconds() == 0.5,
		       "A full loop at 2x should return to the same position");
		player.Update(0.875);
		Expect(player.GetTimeSeconds() == 0.25, "Expected to retain the remainder after wrapping from a nonzero time");
		player.Update(std::numeric_limits<double>::max());
		Expect(player.GetState() == State::Playing && player.GetTimeSeconds() == 0.25,
		       "An unrepresentable loop advance must preserve the current position");

		Expect(player.SetSpeed(1.0), "Expected to restore normal speed");
		Expect(player.Play(clipDurationSeconds, Mode::OneShot), "Expected to restart in one-shot mode");
		player.Update(2.0);
		Expect(player.GetState() == State::Finished && player.GetTimeSeconds() == clipDurationSeconds,
		       "One-shot playback should finish at the exact end");
		player.Update(4.5);
		Expect(player.GetTimeSeconds() == clipDurationSeconds, "A finished one-shot should hold its final time");
	}

	void CheckWorldPlayback()
	{
		using namespace NeneEngine::ECS;

		World world;
		world.AddSystem(eastl::make_unique<AnimationPlaybackSystem>());
		world.NotifyPlayStarted();
		const Entity first = world.CreateEntity("First player");
		const Entity second = world.CreateEntity("Second player");
		world.AddComponent<AnimationPlaybackComponent>(first);
		auto& secondPlayer = world.AddComponent<AnimationPlaybackComponent>(second).player;
		auto& firstPlayer = world.GetComponent<AnimationPlaybackComponent>(first)->player;
		constexpr double clipDurationSeconds = 2.0;
		Expect(firstPlayer.Play(clipDurationSeconds, Mode::Loop) && secondPlayer.Play(clipDurationSeconds, Mode::Loop),
		       "Expected both animation components to start playback");

		world.Update(0.5f);
		Expect(firstPlayer.GetTimeSeconds() == 0.5 && secondPlayer.GetTimeSeconds() == 0.5,
		       "World updates should advance both players");
		Expect(firstPlayer.SetSpeed(2.0), "Expected to change only the first player's speed");
		world.Update(0.5f);
		Expect(firstPlayer.GetTimeSeconds() == 1.5 && secondPlayer.GetTimeSeconds() == 1.0,
		       "Changing one player's speed must not affect the other");

		firstPlayer.Stop();
		world.Update(0.25f);
		Expect(firstPlayer.GetState() == State::Stopped && firstPlayer.GetTimeSeconds() == 0.0 &&
		           secondPlayer.GetTimeSeconds() == 1.25,
		       "Stopping one player must not affect the other");
		world.DestroyEntity(first);
		world.Update(0.25f);
		Expect(!world.HasComponent<AnimationPlaybackComponent>(first) &&
		           world.GetComponent<AnimationPlaybackComponent>(second)->player.GetTimeSeconds() == 1.5,
		       "The remaining player should advance after the first entity is destroyed");

		Expect(world.GetComponent<AnimationPlaybackComponent>(second)->player.SetSpeed(2.0),
		       "Expected to change the speed during Play");
		world.NotifyPlayStopping();
		world.NotifyPlayStarted();
		auto& remainingPlayer = world.GetComponent<AnimationPlaybackComponent>(second)->player;
		Expect(remainingPlayer.GetState() == State::Stopped && remainingPlayer.GetTimeSeconds() == 0.0 &&
		           remainingPlayer.GetSpeed() == 1.0,
		       "Leaving Play should stop and reset the remaining player");
		Expect(remainingPlayer.Play(clipDurationSeconds, Mode::Loop), "Expected to restart playback after reentering Play");
		world.Update(0.5f);
		Expect(remainingPlayer.GetTimeSeconds() == 0.5, "A new Play session should use the initial speed");

		World preparedScene;
		const Entity replacement = preparedScene.CreateEntity("Replacement player");
		auto& preparedPlayer = preparedScene.AddComponent<AnimationPlaybackComponent>(replacement).player;
		Expect(preparedPlayer.Play(clipDurationSeconds, Mode::Loop) && preparedPlayer.SetSpeed(2.0),
		       "Expected to prepare a player with transient state");
		preparedPlayer.Update(0.5);
		world.SwapSceneRegistry(preparedScene);
		Expect(!world.HasComponent<AnimationPlaybackComponent>(second),
		       "The previous scene's animation component should leave the active world");
		const auto& replacementPlayer = world.GetComponent<AnimationPlaybackComponent>(replacement)->player;
		Expect(replacementPlayer.GetState() == State::Stopped && replacementPlayer.GetTimeSeconds() == 0.0 &&
		           replacementPlayer.GetSpeed() == 1.0,
		       "A replacement scene should start with fresh playback state");
	}

	void CheckWorldPoseSampling()
	{
		using namespace NeneEngine;
		using namespace NeneEngine::ECS;

		ozz::animation::offline::RawAnimation rawClip;
		rawClip.duration = 2.0f;
		rawClip.tracks.resize(1);
		rawClip.tracks[0].translations = {{0.0f, {2.0f, 0.0f, 0.0f}}, {2.0f, {6.0f, 0.0f, 0.0f}}};
		auto animation = ozz::animation::offline::AnimationBuilder{}(rawClip);
		Expect(static_cast<bool>(animation), "Expected to build the fixture clip");
		auto clip = eastl::make_shared<AnimationClip>(std::move(*animation));

		const auto expectPose = [](const AnimationPlaybackComponent& playback, float expected)
		{
			const auto pose = playback.GetLocalPose();
			Expect(pose.size() == 1, "Expected one block of local joint transforms");
			Expect(std::abs(ozz::math::GetX(pose[0].translation.x) - expected) < 0.01f,
			       "The sampled joint translation should match the playback time");
		};

		const auto expectActiveCount = [](World& world, std::uint32_t expected, const char* message)
		{
			const auto* stats = world.GetRegistry().ctx().find<AnimationPlaybackStats>();
			Expect(stats != nullptr, "Expected animation stats after an update");
			Expect(stats->activeInstanceCount == expected, message);
			Expect(std::isfinite(stats->updateMs) && stats->updateMs >= 0.0f,
			       "Expected a finite non-negative animation update time");
		};

		World world;
		world.AddSystem(eastl::make_unique<AnimationPlaybackSystem>());
		world.NotifyPlayStarted();
		const Entity empty = world.CreateEntity("Unconfigured animated entity");
		world.AddComponent<AnimationPlaybackComponent>(empty);
		world.Update(0.0f);
		expectActiveCount(world, 0, "An instance without a clip must not be counted");

		const Entity entity = world.CreateEntity("Animated entity");
		auto& playback = world.AddComponent<AnimationPlaybackComponent>(entity);
		Expect(playback.Play(clip), "Expected to start the fixture clip");
		expectPose(playback, 2.0f);
		world.Update(1.0f);
		expectPose(playback, 4.0f);
		expectActiveCount(world, 1, "Expected one active animation instance");
		world.Update(1.5f);
		Expect(playback.player.GetState() == State::Finished, "Expected the one-shot clip to finish");
		expectPose(playback, 6.0f);
		world.Update(0.5f);
		expectPose(playback, 6.0f);
		expectActiveCount(world, 1, "A finished clip still samples its final pose");

		Expect(playback.Play(clip, Mode::Loop), "Expected to restart in loop mode");
		world.Update(2.5f);
		expectPose(playback, 3.0f);

		const Entity second = world.CreateEntity("Second animated entity");
		Expect(world.AddComponent<AnimationPlaybackComponent>(second).Play(clip), "Expected to reuse the fixture clip");
		world.Update(0.0f);
		expectActiveCount(world, 2, "Two instances sharing a clip must be counted separately");
		world.DeferDestroyEntity(second);
		world.Update(0.0f);
		Expect(!world.HasComponent<AnimationPlaybackComponent>(second), "Expected deferred destruction to finish");
		expectActiveCount(world, 2, "The snapshot must describe the pass before deferred destruction");
		world.Update(0.0f);
		expectActiveCount(world, 1, "The next pass must reflect deferred destruction");

		world.NotifyPlayStopping();
		Expect(world.GetRegistry().ctx().find<AnimationPlaybackStats>() == nullptr,
		       "Stopping Play must clear the published animation stats");
		expectPose(playback, 2.0f);
		world.DestroyEntity(entity);
		Expect(!world.HasComponent<AnimationPlaybackComponent>(entity), "Expected to remove the animated instance");
		world.NotifyPlayStarted();
		world.Update(0.0f);
		expectActiveCount(world, 0, "Expected no active instances after the last clip was removed");

		World preparedScene;
		preparedScene.AddSystem(eastl::make_unique<AnimationPlaybackSystem>());
		const Entity replacement = preparedScene.CreateEntity("Replacement animated entity");
		auto& preparedPlayback = preparedScene.AddComponent<AnimationPlaybackComponent>(replacement);
		Expect(preparedPlayback.Play(clip), "Expected to bind the clip in the replacement scene");
		preparedScene.Update(1.0f);
		expectPose(preparedPlayback, 4.0f);
		expectActiveCount(preparedScene, 1, "Expected the prepared scene to have its own stats");
		world.SwapSceneRegistry(preparedScene);
		Expect(world.GetRegistry().ctx().find<AnimationPlaybackStats>() == nullptr,
		       "Restoring a scene must discard stats carried by the replacement registry");
		const auto& replacementPlayback = *world.GetComponent<AnimationPlaybackComponent>(replacement);
		Expect(replacementPlayback.player.GetTimeSeconds() == 0.0, "Expected a new scene to start at zero");
		expectPose(replacementPlayback, 2.0f);
		world.Update(0.0f);
		expectActiveCount(world, 1, "The next pass must count the restored scene's instances");
	}

	void CheckAnimationStateTransitions()
	{
		using namespace NeneEngine;
		using namespace NeneEngine::ECS;
		using AnimationState = AnimationPlaybackComponent::State;

		const auto model = eastl::make_shared<ImportedAnimatedModel>(
		    LoadAnimatedModelFromFile(NENE_TEST_ASSET_DIR "/models/momosuzu_nene_posed/momosuzu_nene.gltf"));
		const auto findClip = [&model](std::string_view name)
		{
			const auto* clip = model->FindClip(name);
			Expect(clip != nullptr, "Expected a named clip in the model");
			return eastl::shared_ptr<const AnimationClip>(model, clip);
		};
		const auto idle = findClip("Idle");
		const auto move = findClip("Move");
		const auto action = findClip("Action");
		const float actionDuration = action->GetDurationSeconds();

		World world;
		world.AddSystem(eastl::make_unique<AnimationPlaybackSystem>());
		const auto entity = world.CreateEntity("Character with animation transitions");
		auto& playback = world.AddComponent<AnimationPlaybackComponent>(entity);
		Expect(playback.ConfigureStateClips({idle, move, action}), "Expected to configure the imported clips");
		world.NotifyPlayStarted();
		Expect(playback.GetState() == AnimationState::Idle && !playback.GetLocalPose().empty(),
		       "Expected to start with an imported Idle pose");

		playback.SetMoving(true);
		world.Update(0.0f);
		Expect(playback.GetState() == AnimationState::Move, "Expected to enter Move");
		const float moveStep = move->GetDurationSeconds() / 4.0f;
		world.Update(moveStep);
		world.Update(moveStep);
		Expect(playback.player.GetTimeSeconds() == 2.0 * moveStep, "Move should advance without restarting");
		playback.SetMoving(false);
		world.Update(0.0f);
		Expect(playback.GetState() == AnimationState::Idle, "Expected to return to Idle when movement stops");

		playback.SetMoving(true);
		world.Update(0.0f);
		playback.RequestAction();
		world.Update(0.0f);
		Expect(playback.GetState() == AnimationState::Action, "Expected Action to start from Move");
		playback.RequestAction();
		world.Update(actionDuration);
		Expect(playback.GetState() == AnimationState::Move, "Expected Move after Action with movement still active");
		world.Update(0.0f);
		Expect(playback.GetState() == AnimationState::Move, "Requests during Action must not queue another Action");

		playback.RequestAction();
		world.Update(0.0f);
		Expect(playback.GetState() == AnimationState::Action, "Expected another Action to start from Move");
		playback.SetMoving(false);
		world.Update(actionDuration / 2.0f);
		Expect(playback.GetState() == AnimationState::Action && playback.player.GetTimeSeconds() > 0.0,
		       "Action should keep playing when movement stops");
		world.Update(actionDuration / 2.0f);
		Expect(playback.GetState() == AnimationState::Idle, "Expected Idle after Action when movement has stopped");

		playback.SetMoving(true);
		world.Update(0.0f);
		playback.RequestAction();
		world.NotifyPlayStopping();
		world.NotifyPlayStarted();
		world.Update(0.0f);
		Expect(playback.GetState() == AnimationState::Idle, "Expected Idle after restarting Play");
		playback.SetMoving(true);
		world.Update(0.0f);
		world.Update(0.0f);
		Expect(playback.GetState() == AnimationState::Move, "A request from the previous Play session must be cleared");
		playback.SetMoving(false);
		playback.RequestAction();
		world.Update(0.0f);
		Expect(playback.GetState() == AnimationState::Action, "Action should take priority over stopping in Move");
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
	CheckPlaybackModes();
	CheckWorldPlayback();
	CheckWorldPoseSampling();
	CheckAnimationStateTransitions();
	CheckInvalidInputs();
}
