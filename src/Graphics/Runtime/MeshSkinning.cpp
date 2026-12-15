#include "Graphics/Runtime/MeshSkinning.h"

#include "Graphics/Loaders/SkinnedModelLoader.h"

#include <cmath>
#include <glm/gtc/matrix_inverse.hpp>
#include <utility>

namespace NeneEngine
{
	bool DeformSkinnedMesh(const SkinnedMeshPart& part, std::span<const glm::mat4> skinningMatrices,
	                       MeshData& output)
	{
		const auto& source = part.geometry.data;
		const auto& offsets = part.influenceOffsets;
		if (offsets.empty())
		{
			if (!part.influences.empty()) return false;
			output = source;
			return true;
		}
		if (offsets.size() - 1 != source.vertices.size() || offsets.front() != 0 ||
		    offsets.back() != part.influences.size())
			return false;

		MeshData deformed = source;
		for (size_t index = 0; index < source.vertices.size(); ++index)
		{
			if (offsets[index] > offsets[index + 1] || offsets[index + 1] > part.influences.size()) return false;
			const auto influences = part.GetVertexInfluences(index);
			if (influences.empty()) continue;

			glm::mat4 blended(0.0f);
			float totalWeight = 0.0f;
			for (const auto& influence : influences)
			{
				if (influence.jointIndex >= skinningMatrices.size() || !std::isfinite(influence.weight) ||
				    influence.weight < 0.0f)
					return false;
				if (influence.weight == 0.0f) continue;
				blended += skinningMatrices[influence.jointIndex] * influence.weight;
				totalWeight += influence.weight;
			}
			if (!(totalWeight > 0.0f) || !std::isfinite(totalWeight)) return false;
			blended /= totalWeight;

			const Vertex& original = source.vertices[index];
			Vertex& vertex = deformed.vertices[index];
			vertex.position = glm::vec3(blended * glm::vec4(original.position, 1.0f));

			const glm::mat3 linear(blended);
			const float determinant = glm::determinant(linear);
			if (determinant == 0.0f || !std::isfinite(determinant)) continue;
			const glm::vec3 normal = glm::inverseTranspose(linear) * original.normal;
			const float lengthSquared = glm::dot(normal, normal);
			if (lengthSquared > 0.0f && std::isfinite(lengthSquared)) vertex.normal = normal / std::sqrt(lengthSquared);
		}
		output = std::move(deformed);
		return true;
	}
}
