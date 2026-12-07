#include "ECS/OcclusionBuffer.h"

#include "ECS/VisibilityRegistry.h"
#include "Graphics/Runtime/GeometryBounds.h"

#include <EASTL/algorithm.h>
#include <EASTL/optional.h>
#include <EASTL/sort.h>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <limits>

namespace NeneEngine::ECS
{
	namespace
	{
		constexpr double kScreenMargin = 0.001;
		constexpr double kDepthMargin = 0.0001;
		constexpr double kUncovered = std::numeric_limits<double>::infinity();

		struct ProjectedBox
		{
			eastl::array<glm::dvec2, 8> corners;
			glm::dvec2 min{kUncovered};
			glm::dvec2 max{-kUncovered};
			double nearest = kUncovered;
			double farthest = 0.0;
		};

		eastl::optional<ProjectedBox> ProjectBox(const glm::mat4& matrix, const glm::vec3& min, const glm::vec3& max,
		                                       int tileCount)
		{
			ProjectedBox box;
			const glm::dmat4 projection(matrix);
			for (int index = 0; index < 8; ++index)
			{
				const glm::dvec4 corner((index & 1) ? max.x : min.x, (index & 2) ? max.y : min.y,
				                        (index & 4) ? max.z : min.z, 1.0);
				const glm::dvec4 clip = projection * corner;
				// D3D clips depth to [0, w]. Boxes touching a depth plane are left out of the test.
				const double margin = kDepthMargin * (eastl::max)(1.0, std::abs(clip.w));
				if (!std::isfinite(clip.w) || !std::isfinite(clip.z) || clip.w <= margin ||
				    clip.z <= margin || clip.z >= clip.w - margin)
					return eastl::nullopt;

				const glm::dvec2 screen = (glm::dvec2(clip) / clip.w * 0.5 + 0.5) * static_cast<double>(tileCount);
				if (!std::isfinite(screen.x) || !std::isfinite(screen.y)) return eastl::nullopt;
				box.corners[index] = screen;
				box.min = glm::min(box.min, screen);
				box.max = glm::max(box.max, screen);
				box.nearest = (eastl::min)(box.nearest, clip.w);
				box.farthest = (eastl::max)(box.farthest, clip.w);
			}
			return box;
		}

		double Cross(const glm::dvec2& left, const glm::dvec2& right)
		{
			return left.x * right.y - left.y * right.x;
		}

		struct Silhouette
		{
			eastl::array<glm::dvec2, 16> vertices;
			size_t count = 0;

			[[nodiscard]] bool CoversTile(int x, int y) const
			{
				for (size_t index = 0; index < count; ++index)
				{
					const auto& origin = vertices[index];
					const glm::dvec2 edge = vertices[(index + 1) % count] - origin;
					// Use the corner farthest to the right of each counter-clockwise hull edge.
					const glm::dvec2 corner(x + (edge.y > 0.0), y + (edge.x < 0.0));
					if (Cross(edge, corner - origin) <= kScreenMargin * glm::length(edge)) return false;
				}
				return true;
			}
		};

		Silhouette BuildSilhouette(eastl::array<glm::dvec2, 8> points)
		{
			eastl::sort(points.begin(), points.end(), [](const auto& left, const auto& right)
			{ return left.x < right.x || (left.x == right.x && left.y < right.y); });
			Silhouette hull;
			const auto append = [&](const glm::dvec2& point, size_t lowerLimit)
			{
				while (hull.count > lowerLimit)
				{
					const auto& previous = hull.vertices[hull.count - 2];
					const auto& last = hull.vertices[hull.count - 1];
					if (Cross(last - previous, point - last) > 0.0) break;
					--hull.count;
				}
				hull.vertices[hull.count++] = point;
			};
			for (const auto& point : points) append(point, 1);
			const auto lowerCount = hull.count;
			for (size_t index = points.size() - 1; index > 0; --index) append(points[index - 1], lowerCount);
			--hull.count;
			return hull;
		}
	}

	void OcclusionBuffer::Clear()
	{
		eastl::fill_n(m_depth.begin(), kTileCount * kTileCount, kUncovered);
		m_hasCoverage = false;
	}

	OcclusionBuffer::TileRect OcclusionBuffer::OverlappingTiles(const glm::dvec2& min, const glm::dvec2& max)
	{
		const auto clamp = [](double value)
		{ return static_cast<int>(eastl::clamp(value, 0.0, static_cast<double>(kTileCount))); };
		return {clamp(std::floor(min.x)), clamp(std::floor(min.y)), clamp(std::ceil(max.x)), clamp(std::ceil(max.y))};
	}

	void OcclusionBuffer::AddOccluder(const glm::mat4& clipFromUnitCube)
	{
		const auto cube = GetPrimitiveLocalBounds(PrimitiveType::Cube);
		if (!cube) return;
		const auto box = ProjectBox(clipFromUnitCube, cube->min, cube->max, kTileCount);
		if (!box) return;

		const auto hull = BuildSilhouette(box->corners);
		if (hull.count < 3) return;
		const auto rect = OverlappingTiles(box->min, box->max);
		for (int y = rect.top; y < rect.bottom; ++y)
		{
			for (int x = rect.left; x < rect.right; ++x)
			{
				if (!hull.CoversTile(x, y)) continue;
				auto& depth = m_depth[Index(kTileCount, x, y)];
				// A covered tile only rejects objects behind the entire occluder.
				depth = (eastl::min)(depth, box->farthest);
				m_hasCoverage = true;
			}
		}
	}

	bool OcclusionBuffer::BuildHierarchy()
	{
		if (!m_hasCoverage) return false;
		for (int size = kTileCount / 2; size >= 1; size /= 2)
		{
			// The coarser tile is only as strong as its least occluding child.
			for (int y = 0; y < size; ++y)
				for (int x = 0; x < size; ++x)
					m_depth[Index(size, x, y)] =
					    (eastl::max)({m_depth[Index(size * 2, x * 2, y * 2)], m_depth[Index(size * 2, x * 2 + 1, y * 2)],
					                m_depth[Index(size * 2, x * 2, y * 2 + 1)], m_depth[Index(size * 2, x * 2 + 1, y * 2 + 1)]});
		}
		return true;
	}

	bool OcclusionBuffer::IsOccluded(const glm::mat4& clipFromWorld, const WorldAabb& bounds) const
	{
		if (!m_hasCoverage) return false;
		const auto box = ProjectBox(clipFromWorld, bounds.min, bounds.max, kTileCount);
		if (!box) return false;
		const auto rect = OverlappingTiles(box->min - glm::dvec2(kScreenMargin), box->max + glm::dvec2(kScreenMargin));
		if (rect.left >= rect.right || rect.top >= rect.bottom) return false;
		return Covers(1, 0, 0, rect, box->nearest - kDepthMargin * (eastl::max)(1.0, box->nearest));
	}

	bool OcclusionBuffer::Covers(int size, int x, int y, const TileRect& rect, double nearestDepth) const
	{
		const int width = kTileCount / size;
		const int left = x * width, top = y * width, right = left + width, bottom = top + width;
		if (right <= rect.left || bottom <= rect.top || left >= rect.right || top >= rect.bottom) return true;
		if (m_depth[Index(size, x, y)] < nearestDepth) return true;
		if (size == kTileCount ||
		    (rect.left <= left && rect.top <= top && right <= rect.right && bottom <= rect.bottom))
			return false;

		const int next = size * 2;
		return Covers(next, x * 2, y * 2, rect, nearestDepth) &&
		       Covers(next, x * 2 + 1, y * 2, rect, nearestDepth) &&
		       Covers(next, x * 2, y * 2 + 1, rect, nearestDepth) &&
		       Covers(next, x * 2 + 1, y * 2 + 1, rect, nearestDepth);
	}
}
