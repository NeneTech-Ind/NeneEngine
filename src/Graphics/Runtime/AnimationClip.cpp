#include "Graphics/Runtime/AnimationClip.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>

namespace NeneEngine
{
	std::string AnimationClip::GetSkeletonMismatch(const ozz::animation::Skeleton& target) const
	{
		if (m_animation.num_tracks() != target.num_joints())
			return std::format("expected {} joints, got {} tracks", target.num_joints(), m_animation.num_tracks());

		if (!m_sourceSkeleton || m_sourceSkeleton.get() == &target) return {};
		const auto& source = *m_sourceSkeleton;
		if (source.num_joints() != m_animation.num_tracks())
			return std::format("source skeleton has {} joints for {} tracks", source.num_joints(),
			                   m_animation.num_tracks());

		for (int index = 0; index < target.num_joints(); ++index)
		{
			const std::string_view name = target.joint_names()[index];
			if (name != source.joint_names()[index])
				return std::format("joint {} expected '{}', got '{}'", index, name, source.joint_names()[index]);

			const auto expected = target.joint_parents()[index];
			const auto actual = source.joint_parents()[index];
			if (expected != actual)
				return std::format("joint '{}' expected parent '{}', got '{}'", name,
				                   expected < 0 ? "<root>" : target.joint_names()[expected],
				                   actual < 0 ? "<root>" : source.joint_names()[actual]);
		}
		return {};
	}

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
} // namespace NeneEngine
