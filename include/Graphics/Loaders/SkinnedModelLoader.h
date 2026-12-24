// SkinnedModelLoader.h

#pragma once

#include "Graphics/Loaders/MeshLoader.h"
#include "Graphics/Loaders/SkeletonLoader.h"
#include "Graphics/Runtime/MeshSkinning.h"

#include <cstddef>
#include <span>

namespace NeneEngine
{

	struct VertexInfluence
	{
		JointIndex jointIndex = 0;
		float weight = 0.0f;
	};

	struct SkinnedMeshPart
	{
		uint32_t meshIndex = 0;
		MeshPart geometry;
		eastl::vector<size_t> influenceOffsets;
		eastl::vector<VertexInfluence> influences;

		[[nodiscard]] bool HasSkin() const noexcept { return !influenceOffsets.empty(); }

		[[nodiscard]] std::span<const VertexInfluence> GetVertexInfluences(size_t vertexIndex) const noexcept
		{
			if (!HasSkin() || vertexIndex >= geometry.data.vertices.size()) return {};
			const size_t first = influenceOffsets[vertexIndex];
			const size_t last = influenceOffsets[vertexIndex + 1];
			return std::span<const VertexInfluence>(influences.data(), influences.size()).subspan(first, last - first);
		}
	};

	struct SkinnedModelNode
	{
		std::string name;
		int32_t parentIndex = -1;
		glm::mat4 localTransform{1.0f};
		eastl::vector<uint32_t> meshIndices;
	};

	class ImportedSkinnedModel
	{
	  public:
		ImportedSkinnedModel(ImportedSkeleton skeleton, eastl::vector<SkinnedMeshPart> meshParts,
		                     eastl::vector<SkinnedModelNode> nodes);

		[[nodiscard]] const ImportedSkeleton& GetSkeleton() const noexcept { return m_skeleton; }
		[[nodiscard]] const eastl::vector<SkinnedMeshPart>& GetMeshParts() const noexcept { return m_meshParts; }
		[[nodiscard]] const eastl::vector<SkinnedModelNode>& GetNodes() const noexcept { return m_nodes; }
		[[nodiscard]] const std::optional<PackedSkinnedGeometry>& GetPackedGeometry() const noexcept
		{
			return m_packedGeometry;
		}

	  private:
		ImportedSkeleton m_skeleton;
		eastl::vector<SkinnedMeshPart> m_meshParts;
		eastl::vector<SkinnedModelNode> m_nodes;
		std::optional<PackedSkinnedGeometry> m_packedGeometry;
	};

	[[nodiscard]] ImportedSkinnedModel LoadSkinnedModelFromFile(const std::string& path);

} // namespace NeneEngine
