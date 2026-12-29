// AnimationSettings.h

#pragma once

#include <cstdint>
#include <optional>

namespace NeneEngine::ECS
{
	struct AnimationSettings
	{
		bool enableLOD = false;
		float mediumDistance = 20.0f;
		float farDistance = 25.0f;
		std::uint32_t mediumUpdateInterval = 2;
		std::uint32_t farUpdateInterval = 4;
		bool useJobSystem = false;
	};

	enum class AnimationLOD
	{
		Near,
		Medium,
		Far
	};

	struct AnimationLODInfo
	{
		AnimationLOD level = AnimationLOD::Near;
		std::optional<double> distanceSquared;
		std::uint32_t updateInterval = 1;
		std::uint64_t poseEvaluations = 0;
	};
} // namespace NeneEngine::ECS
