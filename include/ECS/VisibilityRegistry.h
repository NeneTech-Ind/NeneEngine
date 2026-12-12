// VisibilityRegistry.h

#pragma once

#include "ECS/Entity.h"
#include "Graphics/Runtime/LocalAabb.h"

#include <EASTL/optional.h>
#include <EASTL/unordered_map.h>
#include <EASTL/vector.h>
#include <cstddef>
#include <functional>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace NeneEngine
{
	class JobSystem;
}

namespace NeneEngine::ECS
{

	struct WorldAabb
	{
		glm::vec3 min{0.0f};
		glm::vec3 max{0.0f};
	};

	struct VisibilityCamera
	{
		VisibilityCamera(const glm::mat4& viewProjection, const glm::vec3& worldPosition, const glm::vec3& forward,
		                 float farPlane)
		    : viewProjection(viewProjection), worldPosition(worldPosition), forward(forward), farPlane(farPlane)
		{
		}

		glm::mat4 viewProjection;
		glm::vec3 worldPosition;
		glm::vec3 forward;
		float farPlane;
	};

	class VisibilityRegistry
	{
	  public:
		[[nodiscard]] bool Register(Entity entity, eastl::optional<WorldAabb> bounds = eastl::nullopt);
		[[nodiscard]] bool UpdateBounds(Entity entity, eastl::optional<WorldAabb> bounds);
		[[nodiscard]] bool UpdateGeometryBounds(Entity entity, const eastl::optional<LocalAabb>& localBounds,
		                                        const glm::mat4& worldMatrix);
		[[nodiscard]] bool Remove(Entity entity);
		void Clear();

		void QueryVisible(const VisibilityCamera& camera, eastl::vector<Entity>& visibleEntities,
		                  eastl::optional<float> maxDistance = eastl::nullopt) const;
		void QueryVisible(const VisibilityCamera& camera, eastl::vector<Entity>& visibleEntities, JobSystem& jobs,
		                  eastl::optional<float> maxDistance = eastl::nullopt) const;

		[[nodiscard]] const eastl::optional<WorldAabb>* FindBounds(Entity entity) const;
		[[nodiscard]] std::size_t Size() const { return m_boundsByEntity.size(); }

	  private:
		eastl::unordered_map<Entity, eastl::optional<WorldAabb>, std::hash<Entity>> m_boundsByEntity;
	};

} // namespace NeneEngine::ECS
