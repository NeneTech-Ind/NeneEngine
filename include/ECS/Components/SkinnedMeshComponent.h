#pragma once

#include "ECS/Components/MeshRendererComponent.h"

namespace NeneEngine
{
	class ImportedSkinnedModel;
}

namespace NeneEngine::ECS
{
	struct SkinnedMeshComponent
	{
		eastl::shared_ptr<const ImportedSkinnedModel> model;
		std::string meshPath;
		int meshPart = -1;
		eastl::shared_ptr<const MeshData> geometry;
		eastl::optional<LocalAabb> localBounds;

		[[nodiscard]] bool Matches(const MeshRendererComponent& renderer) const
		{
			return meshPath == renderer.meshPath && meshPart == renderer.meshPart;
		}
	};
}
