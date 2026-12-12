// AnimationPlaybackComponent.cpp

#include "ECS/Components/AnimationPlaybackComponent.h"

#include <utility>

namespace NeneEngine::ECS
{
	namespace
	{
		using State = AnimationPlaybackComponent::State;
		using StateClips = AnimationPlaybackComponent::StateClips;

		struct Transition
		{
			State from;
			State to;
			bool (*matches)(bool moving, bool actionRequested, bool finished);
		};

		constexpr Transition kTransitions[] = {
		    {State::Idle, State::Move, [](bool moving, bool, bool) { return moving; }},
		    {State::Move, State::Action, [](bool, bool requested, bool) { return requested; }},
		    {State::Move, State::Idle, [](bool moving, bool, bool) { return !moving; }},
		    {State::Action, State::Move, [](bool moving, bool, bool finished) { return finished && moving; }},
		    {State::Action, State::Idle, [](bool moving, bool, bool finished) { return finished && !moving; }},
		};

		struct StatePlayback
		{
			eastl::shared_ptr<const AnimationClip> StateClips::* clip;
			ClipPlayer::Mode mode;
		};

		constexpr StatePlayback kStatePlayback[] = {
		    {&StateClips::idle, ClipPlayer::Mode::Loop},
		    {&StateClips::move, ClipPlayer::Mode::Loop},
		    {&StateClips::action, ClipPlayer::Mode::OneShot},
		};
	}

	bool AnimationPlaybackComponent::ConfigureStateClips(StateClips clips)
	{
		if (!clips.move || !clips.action || !Play(clips.idle, ClipPlayer::Mode::Loop)) return false;
		m_stateClips = std::move(clips);
		m_state = State::Idle;
		m_actionRequested = false;
		return true;
	}

	bool AnimationPlaybackComponent::EnterState(State state)
	{
		const auto& playback = kStatePlayback[static_cast<unsigned>(state)];
		if (!Play(m_stateClips.*playback.clip, playback.mode)) return false;
		m_state = state;
		return true;
	}

	bool AnimationPlaybackComponent::ToggleMovementTransition() noexcept
	{
		m_movementTransitionEnabled = !m_movementTransitionEnabled;
		return m_movementTransitionEnabled;
	}

	void AnimationPlaybackComponent::Update(float deltaTime)
	{
		if (m_stateClips.idle && !m_state) (void)EnterState(State::Idle);

		player.Update(deltaTime);
		const bool actionRequested = std::exchange(m_actionRequested, false);
		if (m_state)
		{
			const bool finished = player.GetState() == ClipPlayer::State::Finished;
			const bool moving = m_moving && m_movementTransitionEnabled;
			for (const auto& transition : kTransitions)
			{
				if (transition.from != m_state || !transition.matches(moving, actionRequested, finished)) continue;
				if (EnterState(transition.to)) return;
				break;
			}
		}
		SamplePose();
	}

	bool AnimationPlaybackComponent::Play(eastl::shared_ptr<const AnimationClip> clip, ClipPlayer::Mode mode)
	{
		ClipPlayer nextPlayer = player;
		if (!clip || !nextPlayer.Play(clip->GetDurationSeconds(), mode)) return false;

		const auto& animation = clip->GetAnimation();
		auto context = std::make_unique<ozz::animation::SamplingJob::Context>(animation.num_tracks());
		std::vector<ozz::math::SoaTransform> pose(animation.num_soa_tracks());
		if (!clip->SampleLocalPose(nextPlayer.GetTimeSeconds(), *context, {pose.data(), pose.size()})) return false;

		m_samplingContext = std::move(context);
		m_clip = std::move(clip);
		m_localPose = std::move(pose);
		player = nextPlayer;
		return true;
	}

	void AnimationPlaybackComponent::SamplePose()
	{
		if (m_clip)
			(void)m_clip->SampleLocalPose(player.GetTimeSeconds(), *m_samplingContext,
			                             {m_localPose.data(), m_localPose.size()});
	}

	void AnimationPlaybackComponent::Reset()
	{
		m_state.reset();
		m_tintBeforeAction.reset();
		m_moving = false;
		m_movementTransitionEnabled = true;
		m_actionRequested = false;
		player = ClipPlayer{};
		if (m_samplingContext) m_samplingContext->Invalidate();
		SamplePose();
	}

} // namespace NeneEngine::ECS
