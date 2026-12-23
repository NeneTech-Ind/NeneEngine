#pragma once

#include "ECS/Components/MeshRendererComponent.h"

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

		[[nodiscard]] bool Matches(const MeshRendererComponent& renderer) const
		{
			return meshPath == renderer.meshPath && meshPart == renderer.meshPart;
		}
	};
}
