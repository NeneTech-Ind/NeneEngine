#include "Graphics/Runtime/AnimationClip.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace NeneEngine
{
	bool AnimationClip::SampleLocalPose(double timeSeconds, ozz::animation::SamplingJob::Context& context,
	                                    ozz::span<ozz::math::SoaTransform> localPose) const
	{
		const double duration = GetDurationSeconds();
		const auto poseSize = static_cast<std::size_t>(m_animation.num_soa_tracks());
		if (!std::isfinite(timeSeconds) || !std::isfinite(duration) || duration <= 0.0 || poseSize == 0 ||
		    localPose.size() < poseSize)
			return false;

		ozz::animation::SamplingJob job;
		job.animation = &m_animation;
		job.context = &context;
		job.ratio = static_cast<float>(std::clamp(timeSeconds, 0.0, duration) / duration);
		job.output = localPose;
		return job.Run();
	}
}
