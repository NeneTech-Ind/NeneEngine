// AnimationClip.h

#pragma once

#include <ozz/animation/runtime/animation.h>
#include <ozz/animation/runtime/sampling_job.h>
#include <ozz/base/maths/soa_transform.h>
#include <string_view>
#include <utility>

namespace NeneEngine
{

	class AnimationClip
	{
	  public:
		explicit AnimationClip(ozz::animation::Animation animation) : m_animation(std::move(animation)) {}

		[[nodiscard]] std::string_view GetName() const noexcept { return m_animation.name(); }
		[[nodiscard]] float GetDurationSeconds() const noexcept { return m_animation.duration(); }
		[[nodiscard]] bool SampleLocalPose(double timeSeconds, ozz::animation::SamplingJob::Context& context,
		                                   ozz::span<ozz::math::SoaTransform> localPose) const;

		// Track i stores local transforms for skeleton joint i. Playback state belongs to the instance.
		[[nodiscard]] const ozz::animation::Animation& GetAnimation() const noexcept { return m_animation; }

	  private:
		ozz::animation::Animation m_animation;
	};

} // namespace NeneEngine
