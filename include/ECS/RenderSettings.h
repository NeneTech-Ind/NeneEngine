// RenderSettings.h

#pragma once

#include "ECS/Entity.h"
#include "Graphics/Runtime/RenderTypes.h"

#include <EASTL/array.h>
#include <cstdint>
#include <string>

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

	enum class VisibilitySource
	{
		Query,
		AllObjects,
		External
	};

	struct RenderStats
	{
		float preparationMs = 0.0f;
		uint32_t transformCount = 0;
		uint32_t hierarchyDepth = 0;
		uint32_t itemCount = 0;
		uint32_t sceneObjectCount = 0;
		uint32_t enabledObjectCount = 0;
		uint32_t candidateCount = 0;
		uint32_t selectedObjectCount = 0;
		uint32_t culledObjectCount = 0;
		float queryMs = 0.0f;
		VisibilitySource visibilitySource = VisibilitySource::Query;
		bool usedJobSystem = false;
		bool sortingEnabled = false;
		bool hasCamera = false;
		eastl::array<Entity, 8> querySample{};
		uint32_t querySampleCount = 0;
	};

	enum class RenderViewState
	{
		Rendered,
		Minimized,
		Closed,
		MissingCamera,
		Unavailable
	};

	struct RenderViewStats
	{
		Entity cameraEntity = NullEntity;
		std::string cameraName;
		std::string windowTitle;
		bool isMain = false;
		RenderViewState state = RenderViewState::Unavailable;
		RenderStats preparation;
		RenderSubmissionStats submission;
		float renderCpuMs = 0.0f;
	};

	struct RenderFrameStats
	{
		uint64_t frameNumber = 0;
		eastl::vector<RenderViewStats> views;
	};

} // namespace NeneEngine::ECS
