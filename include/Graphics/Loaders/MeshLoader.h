// MeshLoader.h

#pragma once

#include "Graphics/Runtime/RenderTypes.h"

#include <EASTL/optional.h>
#include <EASTL/vector.h>
#include <filesystem>
#include <string>

namespace NeneEngine
{

	struct MeshPart
	{
		MeshData data;
		std::filesystem::path diffuseTexturePath;
		std::string name;
		eastl::optional<LocalAabb> localBounds;
	};

	struct ImportedModel
	{
		eastl::vector<MeshPart> parts;
		eastl::optional<LocalAabb> localBounds;

		[[nodiscard]] eastl::optional<LocalAabb> GetLocalBounds(int part) const;
	};

	MeshData LoadMeshDataFromFile(const std::string& path);
	ImportedModel LoadMeshPartsFromFile(const std::string& path);
	Mesh LoadMeshFromFile(const std::string& path);

} // namespace NeneEngine
