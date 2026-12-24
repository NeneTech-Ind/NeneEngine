// MeshImport.h

#pragma once

#include "Graphics/Loaders/MeshLoader.h"

struct aiMesh;
struct aiScene;

namespace NeneEngine::MeshImport
{

	[[nodiscard]] MeshPart ReadMeshPart(const aiScene& scene, const aiMesh& mesh, unsigned meshIndex,
	                                    const std::filesystem::path& modelPath);

} // namespace NeneEngine::MeshImport
