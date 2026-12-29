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

		bool ValidateMachine(const ozz::animation::Skeleton* skeleton, const AnimationStateMachine& machine,
		                     const AnimationClip* current = nullptr)
		{
			const auto& states = machine.states;
			return ValidateClips(skeleton, {current, states[0].clip.get(), states[1].clip.get(), states[2].clip.get()});
		}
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
		if (!skeleton || skeleton->num_joints() == 0 || !ValidateMachine(skeleton.get(), m_machine, m_clip.get()))
			return false;

		std::vector<ozz::math::Float4x4> pose(skeleton->num_joints());
		const auto localPose = m_clip ? GetLocalPose() : skeleton->joint_rest_poses();
		if (!ComputeGlobalPose(*skeleton, localPose, {pose.data(), pose.size()})) return false;

		m_forcePoseUpdate = true;
		m_skeleton = std::move(skeleton);
		m_modelSpacePose = std::move(pose);
		return true;
	}

	bool AnimationPlaybackComponent::ConfigureStateClips(StateClips clips, double startPhase)
	{
		if (!clips.idle || !clips.move || !clips.action) return false;
		using Condition = AnimationStateMachine::Condition;
		AnimationStateMachine machine;
		machine.transitionDurationSeconds = clips.transitionDurationSeconds;
		machine.states = {{{std::move(clips.idle), ClipPlayer::Mode::Loop},
		                   {std::move(clips.move), ClipPlayer::Mode::Loop},
		                   {std::move(clips.action), ClipPlayer::Mode::OneShot}}};
		machine.transitions = {
		    {State::Idle, State::Move, Condition::Moving},
		    {State::Move, State::Action, Condition::ActionRequested},
		    {State::Move, State::Idle, Condition::NotMoving},
		    {State::Action, State::Move, Condition::FinishedAndMoving},
		    {State::Action, State::Idle, Condition::FinishedAndNotMoving},
		};
		return ApplyStateMachine(std::move(machine), startPhase, false);
	}

	bool AnimationPlaybackComponent::ApplyStateMachine(AnimationStateMachine machine, double startPhase, bool reload)
	{
		if (!std::isfinite(machine.transitionDurationSeconds) || machine.transitionDurationSeconds < 0.0 ||
		    !ValidateMachine(m_skeleton.get(), machine))
			return false;

		const bool keepState = reload && m_state && machine.Get(*m_state).clip;
		const State state = keepState ? *m_state : machine.initialState;
		const auto& next = machine.Get(state);
		// Editing only the rules must leave the current sampling context and any in-flight blend intact.
		if (!keepState || next.clip != m_clip || next.mode != m_machine.Get(state).mode)
		{
			const double duration = reload ? machine.transitionDurationSeconds : 0.0;
			if (!PlayClip(next.clip, next.mode, duration, startPhase, keepState)) return false;
		}
		m_machine = std::move(machine);
		m_state = state;
		if (!keepState) m_actionRequested = false;
		return true;
	}

	bool AnimationPlaybackComponent::EnterState(State state)
	{
		const auto& playback = m_machine.Get(state);
		const double duration = m_state ? m_machine.transitionDurationSeconds : 0.0;
		if (!PlayClip(playback.clip, playback.mode, duration)) return false;
		m_state = state;
		return true;
	}

	bool AnimationPlaybackComponent::ToggleMovementTransition() noexcept
	{
		m_movementTransitionEnabled = !m_movementTransitionEnabled;
		return m_movementTransitionEnabled;
	}

	bool AnimationPlaybackComponent::UpdatePlayback(float deltaTime)
	{
		if (!m_state && m_machine.Get(m_machine.initialState).clip) (void)EnterState(m_machine.initialState);

		const auto previousPlayerState = player.GetState();
		player.Update(deltaTime);
		if (previousPlayerState != player.GetState()) m_forcePoseUpdate = true;
		const bool actionRequested = std::exchange(m_actionRequested, false);
		if (m_state)
		{
			const bool finished = player.GetState() == ClipPlayer::State::Finished;
			const bool moving = m_moving && m_movementTransitionEnabled;
			const auto next = m_machine.NextState(*m_state, moving, actionRequested, finished);
			if (next && EnterState(*next)) return true;
		}
		// Blend time follows the simulation even on frames that reuse the previous pose.
		if (m_poseTransition.IsBlending())
		{
			m_poseTransition.Update(deltaTime);
			if (m_poseTransition.IsFinished()) m_forcePoseUpdate = true;
		}
		return false;
	}

	bool AnimationPlaybackComponent::Play(eastl::shared_ptr<const AnimationClip> clip, ClipPlayer::Mode mode,
	                                      double startPhase)
	{
		if (!clip) return false;
		if (m_skeleton)
		{
			if (!ValidateClips(m_skeleton.get(), {clip.get()})) return false;
		}
		else if (!ValidateMachine(nullptr, m_machine, clip.get()) ||
		         !ValidateClips(nullptr, {m_clip.get(), clip.get()}))
			return false;
		return PlayClip(std::move(clip), mode, 0.0, startPhase);
	}

	bool AnimationPlaybackComponent::PlayClip(eastl::shared_ptr<const AnimationClip> clip, ClipPlayer::Mode mode,
	                                          double transitionDurationSeconds, double startPhase, bool preservePhase)
	{
		if (!clip) return false;
		ClipPlayer nextPlayer = player;
		const bool ready = preservePhase ? nextPlayer.Retarget(clip->GetDurationSeconds(), mode)
		                                 : nextPlayer.Play(clip->GetDurationSeconds(), mode, startPhase);
		if (!ready) return false;

		const auto& animation = clip->GetAnimation();
		auto context = std::make_unique<ozz::animation::SamplingJob::Context>(animation.num_tracks());
		std::vector<ozz::math::SoaTransform> pose(animation.num_soa_tracks());
		if (!clip->SampleLocalPose(nextPlayer.GetTimeSeconds(), *context, {pose.data(), pose.size()})) return false;
		PoseTransition transition;
		if (transitionDurationSeconds > 0.0 && m_clip && transition.Start(transitionDurationSeconds))
		{
			m_transitionSource = m_localPose;
			m_poseTransition = transition;
			m_transitionTarget = std::move(pose);
		}
		else
		{
			ResetTransition();
			m_localPose = std::move(pose);
			UpdateModelSpacePose();
		}

		m_samplingContext = std::move(context);
		m_clip = std::move(clip);
		player = nextPlayer;
		m_forcePoseUpdate = true;
		return true;
	}

	void AnimationPlaybackComponent::EvaluatePose()
	{
		if (!m_clip) return;

		// The transition target stays alive until its final pose is published.
		if (m_transitionTarget.empty())
		{
			if (m_clip->SampleLocalPose(player.GetTimeSeconds(), *m_samplingContext,
			                            {m_localPose.data(), m_localPose.size()}))
				UpdateModelSpacePose();
			return;
		}

		const ozz::span<ozz::math::SoaTransform> target{m_transitionTarget.data(), m_transitionTarget.size()};
		if (!m_clip->SampleLocalPose(player.GetTimeSeconds(), *m_samplingContext, target)) return;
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

	std::optional<glm::mat4> AnimationPlaybackComponent::FindJointModelMatrix(std::string_view joint) const noexcept
	{
		if (!m_skeleton) return std::nullopt;
		const auto names = m_skeleton->joint_names();
		for (size_t index = 0; index < names.size() && index < m_modelSpacePose.size(); ++index)
			if (joint == names[index]) return ToGlmJointMatrix(m_modelSpacePose[index]);
		return std::nullopt;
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
		m_lastReloadResult.reset();
		m_tintBeforeAction.reset();
		m_moving = false;
		m_movementTransitionEnabled = true;
		m_actionRequested = false;
		player = ClipPlayer{};
		ResetTransition();
		if (m_samplingContext) m_samplingContext->Invalidate();
		m_lod = {};
		m_forcePoseUpdate = true;
		m_skinVisible = false;
		EvaluatePose();
	}

} // namespace NeneEngine::ECS
