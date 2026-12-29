#pragma once

#include <glm/mat4x4.hpp>
#include <ozz/animation/runtime/skeleton.h>
#include <ozz/base/maths/simd_math.h>
#include <ozz/base/maths/soa_transform.h>
#include <ozz/base/span.h>

namespace NeneEngine
{
	[[nodiscard]] inline glm::mat4 ToGlmJointMatrix(const ozz::math::Float4x4& pose)
	{
		glm::mat4 matrix(1.0f);
		for (int column = 0; column < matrix.length(); ++column)
			ozz::math::StorePtrU(pose.cols[column], &matrix[column].x);
		return matrix;
	}

	[[nodiscard]] bool ComputeGlobalPose(const ozz::animation::Skeleton& skeleton,
	                                     ozz::span<const ozz::math::SoaTransform> localPose,
	                                     ozz::span<ozz::math::Float4x4> modelSpacePose);
}
