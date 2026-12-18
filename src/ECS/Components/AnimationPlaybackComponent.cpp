// AnimationPlaybackComponent.cpp

#include "ECS/Components/AnimationPlaybackComponent.h"

#include "Core/NeneLogger.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>

namespace NeneEngine::ECS
{
	namespace
	{
		using State = AnimationPlaybackComponent::State;
		using StateClips = AnimationPlaybackComponent::StateClips;

		bool ValidateClips(const ozz::animation::Skeleton* skeleton, std::initializer_list<const AnimationClip*> clips)
		{
			if (!skeleton)
			{
				for (const auto* clip : clips)
				{
					if (!clip || !clip->GetSourceSkeleton()) continue;
					skeleton = clip->GetSourceSkeleton();
					break;
				}
			}

			const AnimationClip* first = nullptr;
			for (const auto* clip : clips)
			{
				if (!clip) continue;
				if (!skeleton)
				{
					if (!first) first = clip;
					if (clip->GetAnimation().num_tracks() == first->GetAnimation().num_tracks()) continue;
					NENE_LOG_ERROR("Animation clip '{}' has {} tracks, expected {} for '{}'", clip->GetName(),
					               clip->GetAnimation().num_tracks(), first->GetAnimation().num_tracks(),
					               first->GetName());
					return false;
				}

				const auto mismatch = clip->GetSkeletonMismatch(*skeleton);
				if (mismatch.empty()) continue;
				NENE_LOG_ERROR("Animation clip '{}' is incompatible with the target skeleton: {} (source '{}')",
				               clip->GetName(), mismatch,
				               clip->GetSourcePath().empty() ? "<procedural>" : clip->GetSourcePath());
				return false;
			}
			return true;
		}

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
	} // namespace

	double AnimationPlaybackComponent::GetNormalizedTime() const noexcept
	{
		if (!m_clip) return 0.0;
		const double duration = m_clip->GetDurationSeconds();
		if (!std::isfinite(duration) || duration <= 0.0) return 0.0;
		return std::clamp(player.GetTimeSeconds() / duration, 0.0, 1.0);
	}

	bool AnimationPlaybackComponent::BindSkeleton(eastl::shared_ptr<const ozz::animation::Skeleton> skeleton)
	{
		if (!skeleton || skeleton->num_joints() == 0 ||
		    !ValidateClips(skeleton.get(),
		                   {m_clip.get(), m_stateClips.idle.get(), m_stateClips.move.get(), m_stateClips.action.get()}))
			return false;

		std::vector<ozz::math::Float4x4> pose(skeleton->num_joints());
		const auto localPose = m_clip ? GetLocalPose() : skeleton->joint_rest_poses();
		if (!ComputeGlobalPose(*skeleton, localPose, {pose.data(), pose.size()})) return false;

		m_skeleton = std::move(skeleton);
		m_modelSpacePose = std::move(pose);
		return true;
	}

	bool AnimationPlaybackComponent::ConfigureStateClips(StateClips clips, double startPhase)
	{
		if (!clips.idle || !clips.move || !clips.action || !std::isfinite(clips.transitionDurationSeconds) ||
		    clips.transitionDurationSeconds < 0.0 ||
		    !ValidateClips(m_skeleton.get(), {clips.idle.get(), clips.move.get(), clips.action.get()}))
			return false;
		if (!PlayClip(clips.idle, ClipPlayer::Mode::Loop, 0.0, startPhase))
		{
			NENE_LOG_ERROR("Could not start animation clip '{}' from '{}'", clips.idle->GetName(),
			               clips.idle->GetSourcePath());
			return false;
		}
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

	bool AnimationPlaybackComponent::Play(eastl::shared_ptr<const AnimationClip> clip, ClipPlayer::Mode mode,
	                                      double startPhase)
	{
		if (!clip) return false;
		if (m_skeleton)
		{
			if (!ValidateClips(m_skeleton.get(), {clip.get()})) return false;
		}
		else if (!ValidateClips(nullptr, {m_clip.get(), m_stateClips.idle.get(), m_stateClips.move.get(),
		                                  m_stateClips.action.get(), clip.get()}))
			return false;
		return PlayClip(std::move(clip), mode, 0.0, startPhase);
	}

	bool AnimationPlaybackComponent::PlayClip(eastl::shared_ptr<const AnimationClip> clip, ClipPlayer::Mode mode,
	                                          double transitionDurationSeconds, double startPhase)
	{
		ClipPlayer nextPlayer = player;
		if (!clip || !nextPlayer.Play(clip->GetDurationSeconds(), mode, startPhase)) return false;

		const auto& animation = clip->GetAnimation();
		auto context = std::make_unique<ozz::animation::SamplingJob::Context>(animation.num_tracks());
		std::vector<ozz::math::SoaTransform> pose(animation.num_soa_tracks());
		if (!clip->SampleLocalPose(nextPlayer.GetTimeSeconds(), *context, {pose.data(), pose.size()})) return false;
		ResetTransition();
		// Only the prevalidated state clips use a nonzero transition duration.
		if (transitionDurationSeconds > 0.0 && m_clip && m_poseTransition.Start(transitionDurationSeconds))
		{
			m_transitionSource = m_localPose;
			m_transitionTarget = std::move(pose);
		}
		else
		{
			m_localPose = std::move(pose);
			UpdateModelSpacePose();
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
			if (m_clip->SampleLocalPose(player.GetTimeSeconds(), *m_samplingContext,
			                            {m_localPose.data(), m_localPose.size()}))
				UpdateModelSpacePose();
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
		UpdateModelSpacePose();
	}

	void AnimationPlaybackComponent::UpdateModelSpacePose()
	{
		if (m_skeleton)
			(void)ComputeGlobalPose(*m_skeleton, GetLocalPose(), {m_modelSpacePose.data(), m_modelSpacePose.size()});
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
