// AnimationPlaybackComponent.cpp

#include "ECS/Components/AnimationPlaybackComponent.h"

#include <cmath>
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
		if (!clips.move || !clips.action || !std::isfinite(clips.transitionDurationSeconds) ||
		    clips.transitionDurationSeconds < 0.0 || !Play(clips.idle, ClipPlayer::Mode::Loop))
			return false;
		m_stateClips = std::move(clips);
		m_state = State::Idle;
		m_actionRequested = false;
		return true;
	}

	bool AnimationPlaybackComponent::EnterState(State state)
	{
		const auto& playback = kStatePlayback[static_cast<unsigned>(state)];
		const double duration = m_state ? m_stateClips.transitionDurationSeconds : 0.0;
		if (!PlayClip(m_stateClips.*playback.clip, playback.mode, duration)) return false;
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
		SamplePose(deltaTime);
	}

	bool AnimationPlaybackComponent::Play(eastl::shared_ptr<const AnimationClip> clip, ClipPlayer::Mode mode)
	{
		return PlayClip(std::move(clip), mode, 0.0);
	}

	bool AnimationPlaybackComponent::PlayClip(eastl::shared_ptr<const AnimationClip> clip, ClipPlayer::Mode mode,
	                                          double transitionDurationSeconds)
	{
		ClipPlayer nextPlayer = player;
		if (!clip || !nextPlayer.Play(clip->GetDurationSeconds(), mode)) return false;

		const auto& animation = clip->GetAnimation();
		auto context = std::make_unique<ozz::animation::SamplingJob::Context>(animation.num_tracks());
		std::vector<ozz::math::SoaTransform> pose(animation.num_soa_tracks());
		if (!clip->SampleLocalPose(nextPlayer.GetTimeSeconds(), *context, {pose.data(), pose.size()})) return false;

		ResetTransition();
		const bool canBlend = transitionDurationSeconds > 0.0 && m_clip &&
		                      m_clip->GetAnimation().num_tracks() == animation.num_tracks();
		if (canBlend && m_poseTransition.Start(transitionDurationSeconds))
		{
			m_transitionSource = m_localPose;
			m_transitionTarget = std::move(pose);
		}
		else
		{
			m_localPose = std::move(pose);
		}

		m_samplingContext = std::move(context);
		m_clip = std::move(clip);
		player = nextPlayer;
		return true;
	}

	void AnimationPlaybackComponent::SamplePose(float deltaTime)
	{
		if (!m_clip) return;

		if (!m_poseTransition.IsBlending())
		{
			(void)m_clip->SampleLocalPose(player.GetTimeSeconds(), *m_samplingContext,
			                             {m_localPose.data(), m_localPose.size()});
			return;
		}

		const ozz::span<ozz::math::SoaTransform> target{m_transitionTarget.data(), m_transitionTarget.size()};
		if (!m_clip->SampleLocalPose(player.GetTimeSeconds(), *m_samplingContext, target)) return;
		m_poseTransition.Update(deltaTime);
		if (m_poseTransition.IsFinished() ||
		    !BlendLocalPoses({m_transitionSource.data(), m_transitionSource.size()}, target,
		                     m_poseTransition.GetTargetWeight(), {m_localPose.data(), m_localPose.size()}))
		{
			m_localPose.swap(m_transitionTarget);
			m_transitionSource.clear();
			m_transitionTarget.clear();
			if (!m_poseTransition.IsFinished()) m_poseTransition = {};
		}
	}

	void AnimationPlaybackComponent::ResetTransition()
	{
		m_poseTransition = {};
		m_transitionSource.clear();
		m_transitionTarget.clear();
	}

	void AnimationPlaybackComponent::Reset()
	{
		m_state.reset();
		m_tintBeforeAction.reset();
		m_moving = false;
		m_movementTransitionEnabled = true;
		m_actionRequested = false;
		player = ClipPlayer{};
		ResetTransition();
		if (m_samplingContext) m_samplingContext->Invalidate();
		SamplePose(0.0f);
	}

} // namespace NeneEngine::ECS
