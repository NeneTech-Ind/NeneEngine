// VisibilityRegistry.cpp

#include "ECS/VisibilityRegistry.h"

#include "Core/JobSystem.h"

#include <EASTL/array.h>
#include <cmath>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <limits>

namespace NeneEngine::ECS
{
	namespace
	{
		constexpr float kFrustumBoundaryTolerance = 0.0001f;
		constexpr uint32_t kMinVisibilityJobRange = 256;
		using FrustumPlanes = eastl::array<glm::vec4, 5>;

		struct VisibilityCandidate
		{
			Entity entity;
			eastl::optional<WorldAabb> bounds;
		};

		eastl::optional<WorldAabb> TransformBounds(const LocalAabb& local, const glm::mat4& worldMatrix)
		{
			constexpr float infinity = std::numeric_limits<float>::infinity();
			WorldAabb world{glm::vec3(infinity), glm::vec3(-infinity)};
			for (unsigned cornerIndex = 0; cornerIndex < 8; ++cornerIndex)
			{
				const glm::vec4 corner{(cornerIndex & 1) ? local.max.x : local.min.x,
				                       (cornerIndex & 2) ? local.max.y : local.min.y,
				                       (cornerIndex & 4) ? local.max.z : local.min.z, 1.0f};
				const glm::vec3 position{worldMatrix * corner};
				if (glm::any(glm::isnan(position)) || glm::any(glm::isinf(position))) return eastl::nullopt;
				world.min = glm::min(world.min, position);
				world.max = glm::max(world.max, position);
			}
			return world;
		}

		FrustumPlanes ExtractFrustumPlanes(const glm::mat4& viewProjection)
		{
			const glm::mat4 rows = glm::transpose(viewProjection);
			const glm::vec4& w = rows[3];
#if defined(GLM_FORCE_DEPTH_ZERO_TO_ONE)
			const glm::vec4 nearPlane = rows[2];
#else
			const glm::vec4 nearPlane = w + rows[2];
#endif
			FrustumPlanes planes{w + rows[0], w - rows[0], w + rows[1], w - rows[1], nearPlane};
			for (glm::vec4& plane : planes) plane /= glm::length(glm::vec3(plane));
			return planes;
		}

		glm::vec3 FurthestCorner(const WorldAabb& bounds, const glm::vec3& direction)
		{
			return {direction.x >= 0.0f ? bounds.max.x : bounds.min.x,
			        direction.y >= 0.0f ? bounds.max.y : bounds.min.y,
			        direction.z >= 0.0f ? bounds.max.z : bounds.min.z};
		}

		bool IntersectsFrustum(const WorldAabb& bounds, const FrustumPlanes& planes, const VisibilityCamera& camera)
		{
			for (const glm::vec4& plane : planes)
			{
				const glm::vec3 normal{plane};
				const float distance = glm::dot(normal, FurthestCorner(bounds, normal)) + plane.w;
				if (distance < -kFrustumBoundaryTolerance) return false;
			}

			const glm::vec3 closestCorner = FurthestCorner(bounds, -camera.forward);
			const float closestDepth = glm::dot(camera.forward, closestCorner - camera.worldPosition);
			return closestDepth - camera.farPlane <= kFrustumBoundaryTolerance;
		}

		double GetSquaredDistanceLimit(eastl::optional<float> maxDistance)
		{
			if (!maxDistance || *maxDistance <= 0.0f || !std::isfinite(*maxDistance)) return 0.0;
			const double distance = *maxDistance;
			return distance * distance;
		}

		bool IsVisible(const eastl::optional<WorldAabb>& bounds, const FrustumPlanes& planes, const VisibilityCamera& camera,
		               double squaredDistanceLimit)
		{
			if (!bounds) return true;
			if (!IntersectsFrustum(*bounds, planes, camera)) return false;
			if (squaredDistanceLimit == 0.0) return true;

			const glm::vec3 closestPoint = glm::clamp(camera.worldPosition, bounds->min, bounds->max);
			const glm::dvec3 offset = glm::dvec3(closestPoint) - glm::dvec3(camera.worldPosition);
			return glm::dot(offset, offset) <= squaredDistanceLimit;
		}
	} // namespace

	bool VisibilityRegistry::Register(Entity entity, eastl::optional<WorldAabb> bounds)
	{
		if (entity == NullEntity) return false;
		return m_boundsByEntity.insert({entity, bounds}).second;
	}

	bool VisibilityRegistry::UpdateBounds(Entity entity, eastl::optional<WorldAabb> bounds)
	{
		const auto entry = m_boundsByEntity.find(entity);
		if (entry == m_boundsByEntity.end()) return false;
		entry->second = bounds;
		return true;
	}

	bool VisibilityRegistry::UpdateGeometryBounds(Entity entity, const eastl::optional<LocalAabb>& localBounds,
	                                              const glm::mat4& worldMatrix)
	{
		return UpdateBounds(entity, localBounds ? TransformBounds(*localBounds, worldMatrix) : eastl::nullopt);
	}

	bool VisibilityRegistry::Remove(Entity entity)
	{
		return m_boundsByEntity.erase(entity) != 0;
	}

	void VisibilityRegistry::Clear()
	{
		m_boundsByEntity.clear();
	}

	void VisibilityRegistry::QueryVisible(const VisibilityCamera& camera, eastl::vector<Entity>& visibleEntities,
	                                      eastl::optional<float> maxDistance) const
	{
		visibleEntities.clear();
		const FrustumPlanes planes = ExtractFrustumPlanes(camera.viewProjection);
		const double squaredDistanceLimit = GetSquaredDistanceLimit(maxDistance);
		for (const auto& [entity, bounds] : m_boundsByEntity)
		{
			if (IsVisible(bounds, planes, camera, squaredDistanceLimit)) visibleEntities.push_back(entity);
		}
	}

	void VisibilityRegistry::QueryVisible(const VisibilityCamera& camera, eastl::vector<Entity>& visibleEntities,
	                                      JobSystem& jobs, eastl::optional<float> maxDistance) const
	{
		if (m_boundsByEntity.size() <= kMinVisibilityJobRange || jobs.GetComputeWorkerCount() == 0)
		{
			QueryVisible(camera, visibleEntities, maxDistance);
			return;
		}

		eastl::vector<VisibilityCandidate> candidates;
		candidates.reserve(m_boundsByEntity.size());
		for (const auto& [entity, bounds] : m_boundsByEntity) candidates.push_back({entity, bounds});

		const FrustumPlanes planes = ExtractFrustumPlanes(camera.viewProjection);
		const double squaredDistanceLimit = GetSquaredDistanceLimit(maxDistance);
		eastl::vector<uint8_t> visible(candidates.size());
		const auto checkRange = [&](uint32_t begin, uint32_t end)
		{
			for (uint32_t index = begin; index < end; ++index)
				visible[index] = IsVisible(candidates[index].bounds, planes, camera, squaredDistanceLimit);
		};
		const JobHandle job = jobs.ParallelFor("Visibility Cull", static_cast<uint32_t>(candidates.size()),
		                                      kMinVisibilityJobRange, checkRange);
		if (job.IsValid()) jobs.Wait(job);
		if (!job.IsValid() || job.HasFailed())
		{
			QueryVisible(camera, visibleEntities, maxDistance);
			return;
		}

		visibleEntities.clear();
		for (std::size_t index = 0; index < candidates.size(); ++index)
		{
			if (visible[index]) visibleEntities.push_back(candidates[index].entity);
		}
	}

	const eastl::optional<WorldAabb>* VisibilityRegistry::FindBounds(Entity entity) const
	{
		const auto entry = m_boundsByEntity.find(entity);
		return entry != m_boundsByEntity.end() ? &entry->second : nullptr;
	}

} // namespace NeneEngine::ECS
