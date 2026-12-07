#pragma once

#include <EASTL/array.h>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>

namespace NeneEngine::ECS
{
	struct WorldAabb;

	class OcclusionBuffer final
	{
	  public:
		// Clear and add cube silhouettes, then build the hierarchy before querying it.
		void Clear();
		void AddOccluder(const glm::mat4& clipFromUnitCube);
		[[nodiscard]] bool BuildHierarchy();
		[[nodiscard]] bool IsOccluded(const glm::mat4& clipFromWorld, const WorldAabb& bounds) const;

	  private:
		static constexpr int kTileCount = 64;
		static constexpr int kHierarchySize = (4 * kTileCount * kTileCount - 1) / 3;

		struct TileRect
		{
			int left, top, right, bottom;
		};

		[[nodiscard]] static TileRect OverlappingTiles(const glm::dvec2& min, const glm::dvec2& max);
		[[nodiscard]] static constexpr int Index(int size, int x, int y)
		{
			// Dense levels from the finest grid down to a single tile.
			return 4 * (kTileCount * kTileCount - size * size) / 3 + y * size + x;
		}
		[[nodiscard]] bool Covers(int size, int x, int y, const TileRect& rect, double nearestDepth) const;

		eastl::array<double, kHierarchySize> m_depth{};
		bool m_hasCoverage = false;
	};
}
