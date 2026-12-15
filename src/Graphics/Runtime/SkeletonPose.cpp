#include "Graphics/Runtime/SkeletonPose.h"

#include <ozz/animation/runtime/local_to_model_job.h>

namespace NeneEngine
{
	bool ComputeGlobalPose(const ozz::animation::Skeleton& skeleton, ozz::span<const ozz::math::SoaTransform> localPose,
	                       ozz::span<ozz::math::Float4x4> modelSpacePose)
	{
		ozz::animation::LocalToModelJob job;
		job.skeleton = &skeleton;
		job.input = localPose;
		job.output = modelSpacePose;
		return job.Run();
	}
}
