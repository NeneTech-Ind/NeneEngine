// AnimationPlaybackComponent.cpp

#include "ECS/Components/AnimationPlaybackComponent.h"

namespace NeneEngine::ECS
{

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
		player = ClipPlayer{};
		if (m_samplingContext) m_samplingContext->Invalidate();
		SamplePose();
	}

} // namespace NeneEngine::ECS
