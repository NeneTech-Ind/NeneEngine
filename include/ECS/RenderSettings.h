// RenderSettings.h

#pragma once

#include <cstdint>

namespace NeneEngine::ECS
{

	struct RenderSettings
	{
		bool useJobSystem = true;
		bool distanceCullingEnabled = false;
		float maxDrawDistance = 50.0f;
		bool submitAllObjects = false;
		bool sortRenderItems = true;
		bool occlusionCullingEnabled = false;
	};

	struct RenderStats
	{
		float preparationMs = 0.0f;
		uint32_t transformCount = 0;
		uint32_t hierarchyDepth = 0;
		uint32_t itemCount = 0;
		bool usedJobSystem = false;
	};

} // namespace NeneEngine::ECS
