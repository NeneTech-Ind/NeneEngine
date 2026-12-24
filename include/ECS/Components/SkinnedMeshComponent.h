#pragma once

#include "ECS/Components/MeshRendererComponent.h"

#include <EASTL/unordered_map.h>

namespace NeneEngine
{
	class ImportedSkinnedModel;
	struct SkinPose;
}

namespace NeneEngine::ECS
{
	enum class SkinningMode { ForceCPU, Auto };
	enum class SkinGeometrySource { CPU, GPU };

	struct SkinningSettings
	{
		SkinningMode mode = SkinningMode::ForceCPU;
		bool hasGpuSelection = false;
	};

	struct SkinnedMeshComponent
	{
		eastl::shared_ptr<const ImportedSkinnedModel> model;
		std::string meshPath;
		int meshPart = -1;
		eastl::shared_ptr<const MeshData> geometry;
		eastl::optional<LocalAabb> localBounds;
		eastl::shared_ptr<const SkinPose> lastPose;
		SkinGeometrySource selectedSource = SkinGeometrySource::CPU;
		eastl::shared_ptr<const eastl::vector<glm::mat4>> palette;
		eastl::unordered_map<uintptr_t, eastl::shared_ptr<const IGPUSkinGeometry>> gpuGeometry;
		bool needsCpuFallback = false;
		bool paletteFailed = false;

		[[nodiscard]] bool HasPoseGeometry() const { return geometry || palette; }

		[[nodiscard]] bool Matches(const MeshRendererComponent& renderer) const
		{
			return meshPath == renderer.meshPath && meshPart == renderer.meshPart;
		}
	};
}
