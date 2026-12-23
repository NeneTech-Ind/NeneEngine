#pragma once

#include "Graphics/Loaders/SkeletonLoader.h"
#include "Graphics/Runtime/RenderTypes.h"

#include <EASTL/optional.h>
#include <glm/glm.hpp>
#include <ozz/base/maths/simd_math.h>
#include <ozz/base/span.h>
#include <optional>
#include <span>

namespace NeneEngine
{
	class ImportedSkinnedModel;
	struct SkinnedMeshPart;
	struct SkinPose
	{
		eastl::vector<ozz::math::Float4x4> matrices;
	};

	struct SkinInfluenceRange
	{
		uint32_t first = 0;
		uint32_t count = 0;
	};

	struct PackedSkinInfluence
	{
		uint32_t paletteSlot = 0;
		float weight = 0.0f;
	};

	class PackedSkinnedGeometry
	{
	  public:
		[[nodiscard]] const MeshData& GetGeometry() const noexcept { return m_geometry; }
		[[nodiscard]] const eastl::vector<SkinInfluenceRange>& GetInfluenceRanges() const noexcept { return m_ranges; }
		[[nodiscard]] const eastl::vector<PackedSkinInfluence>& GetInfluences() const noexcept { return m_influences; }
		[[nodiscard]] size_t GetPaletteSize() const noexcept { return m_paletteSize; }
		[[nodiscard]] bool BuildPalette(ozz::span<const ozz::math::Float4x4> modelSpacePose,
		                                eastl::vector<glm::mat4>& palette) const;
		[[nodiscard]] eastl::optional<LocalAabb> ComputeLocalBounds(std::span<const glm::mat4> palette) const;

	  private:
		friend class ImportedSkinnedModel;
		PackedSkinnedGeometry() = default;
		[[nodiscard]] static std::optional<PackedSkinnedGeometry> Build(const ImportedSkinnedModel& model);

		struct PaletteBinding
		{
			MeshSkinBinding skin;
			uint32_t firstSlot = 0;
		};

		MeshData m_geometry;
		eastl::vector<SkinInfluenceRange> m_ranges;
		eastl::vector<PackedSkinInfluence> m_influences;
		eastl::vector<PaletteBinding> m_bindings;
		eastl::vector<eastl::optional<LocalAabb>> m_slotBounds;
		eastl::optional<LocalAabb> m_unweightedBounds;
		uint32_t m_maxInfluenceCount = 0;
		size_t m_jointCount = 0;
		size_t m_paletteSize = 0;
	};

	[[nodiscard]] bool BuildSkinningMatrices(ozz::span<const ozz::math::Float4x4> modelSpacePose,
	                                         const MeshSkinBinding& skin, std::span<glm::mat4> skinningMatrices);
	[[nodiscard]] bool DeformSkinnedMesh(const SkinnedMeshPart& part, std::span<const glm::mat4> skinningMatrices,
	                                     MeshData& output);
	[[nodiscard]] bool DeformSkinnedModel(const ImportedSkinnedModel& model,
	                                      ozz::span<const ozz::math::Float4x4> modelSpacePose, MeshData& output);
}
