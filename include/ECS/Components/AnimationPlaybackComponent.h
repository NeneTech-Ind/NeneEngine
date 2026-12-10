// AnimationPlaybackComponent.h

#pragma once

#include "Graphics/Runtime/AnimationClip.h"
#include "Graphics/Runtime/ClipPlayer.h"

#include <EASTL/shared_ptr.h>
#include <memory>
#include <vector>

namespace NeneEngine::ECS
{

	struct AnimationPlaybackComponent
	{
		ClipPlayer player;

		[[nodiscard]] bool Play(eastl::shared_ptr<const AnimationClip> clip,
		                        ClipPlayer::Mode mode = ClipPlayer::Mode::OneShot);
		[[nodiscard]] ozz::span<const ozz::math::SoaTransform> GetLocalPose() const noexcept
		{
			return {m_localPose.data(), m_localPose.size()};
		}

	  private:
		friend class AnimationPlaybackSystem;

		void SamplePose();
		void Reset();

		eastl::shared_ptr<const AnimationClip> m_clip;
		std::unique_ptr<ozz::animation::SamplingJob::Context> m_samplingContext;
		std::vector<ozz::math::SoaTransform> m_localPose;
	};

} // namespace NeneEngine::ECS
