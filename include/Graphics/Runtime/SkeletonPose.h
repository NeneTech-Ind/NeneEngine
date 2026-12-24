#pragma once

#include <ozz/animation/runtime/skeleton.h>
#include <ozz/base/maths/simd_math.h>
#include <ozz/base/maths/soa_transform.h>
#include <ozz/base/span.h>

namespace NeneEngine
{
	[[nodiscard]] bool ComputeGlobalPose(const ozz::animation::Skeleton& skeleton,
	                                     ozz::span<const ozz::math::SoaTransform> localPose,
	                                     ozz::span<ozz::math::Float4x4> modelSpacePose);
}
