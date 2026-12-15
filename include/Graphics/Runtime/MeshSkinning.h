#pragma once

#include <glm/glm.hpp>
#include <span>

namespace NeneEngine
{
	struct MeshData;
	struct SkinnedMeshPart;

	[[nodiscard]] bool DeformSkinnedMesh(const SkinnedMeshPart& part, std::span<const glm::mat4> skinningMatrices,
	                                     MeshData& output);
}
