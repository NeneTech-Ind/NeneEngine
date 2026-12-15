// AnimationClip.h

#pragma once

#include <EASTL/shared_ptr.h>
#include <ozz/animation/runtime/animation.h>
#include <ozz/animation/runtime/sampling_job.h>
#include <ozz/animation/runtime/skeleton.h>
#include <ozz/base/maths/soa_transform.h>
#include <string>
#include <string_view>
#include <utility>

namespace NeneEngine
{

	class AnimationClip
	{
	  public:
		explicit AnimationClip(ozz::animation::Animation animation) : m_animation(std::move(animation)) {}
		AnimationClip(ozz::animation::Animation animation, eastl::shared_ptr<const ozz::animation::Skeleton> skeleton,
		              std::string sourcePath)
		    : m_animation(std::move(animation)), m_sourceSkeleton(std::move(skeleton)),
		      m_sourcePath(std::move(sourcePath))
		{
		}

		[[nodiscard]] std::string_view GetName() const noexcept { return m_animation.name(); }
		[[nodiscard]] std::string_view GetSourcePath() const noexcept { return m_sourcePath; }
		[[nodiscard]] const ozz::animation::Skeleton* GetSourceSkeleton() const noexcept
		{
			return m_sourceSkeleton.get();
		}
		[[nodiscard]] std::string GetSkeletonMismatch(const ozz::animation::Skeleton& target) const;
		[[nodiscard]] float GetDurationSeconds() const noexcept { return m_animation.duration(); }
		[[nodiscard]] bool SampleLocalPose(double timeSeconds, ozz::animation::SamplingJob::Context& context,
		                                   ozz::span<ozz::math::SoaTransform> localPose) const;

		// Track i stores local transforms for skeleton joint i. Playback state belongs to the instance.
		[[nodiscard]] const ozz::animation::Animation& GetAnimation() const noexcept { return m_animation; }

	  private:
		ozz::animation::Animation m_animation;
		eastl::shared_ptr<const ozz::animation::Skeleton> m_sourceSkeleton;
		std::string m_sourcePath;
	};

} // namespace NeneEngine
