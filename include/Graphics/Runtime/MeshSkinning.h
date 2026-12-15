#pragma once

#include <glm/glm.hpp>
#include <ozz/base/maths/simd_math.h>
#include <ozz/base/span.h>
#include <span>

namespace NeneEngine
{
	class ImportedSkinnedModel;
	struct MeshData;
	struct MeshSkinBinding;
	struct SkinnedMeshPart;

	[[nodiscard]] bool BuildSkinningMatrices(ozz::span<const ozz::math::Float4x4> modelSpacePose,
	                                         const MeshSkinBinding& skin, std::span<glm::mat4> skinningMatrices);
	[[nodiscard]] bool DeformSkinnedMesh(const SkinnedMeshPart& part, std::span<const glm::mat4> skinningMatrices,
	                                     MeshData& output);
	[[nodiscard]] bool DeformSkinnedModel(const ImportedSkinnedModel& model,
	                                      ozz::span<const ozz::math::Float4x4> modelSpacePose, MeshData& output);
}
