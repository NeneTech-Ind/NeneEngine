#include "ECS/Systems/Rendering/ColliderDebugRenderer.h"

#include "ECS/Components/ColliderComponent.h"

#include <EASTL/algorithm.h>

namespace NeneEngine::ECS
{
	namespace
	{
		void ComputeColliderBounds(const glm::mat4& worldMatrix, const ColliderComponent& collider, glm::vec3& min,
		                           glm::vec3& max)
		{
			const glm::vec3 center = glm::vec3(worldMatrix * glm::vec4(collider.offset, 1.0f));
			const glm::vec3 basisX = glm::vec3(worldMatrix[0]);
			const glm::vec3 basisY = glm::vec3(worldMatrix[1]);
			const glm::vec3 basisZ = glm::vec3(worldMatrix[2]);

			glm::vec3 extent{0.0f};
			if (collider.type == ColliderType::Sphere)
			{
				const float maxScaleAxis = (eastl::max)({glm::length(basisX), glm::length(basisY), glm::length(basisZ)});
				extent = glm::vec3(collider.radius * maxScaleAxis);
			}
			else
			{
				const glm::mat3 absoluteBasis{glm::abs(basisX), glm::abs(basisY), glm::abs(basisZ)};
				extent = absoluteBasis * collider.halfExtents;
			}

			min = center - extent;
			max = center + extent;
		}
	} // namespace

	void ColliderDebugRenderer::Clear()
	{
		m_colliders.clear();
		m_transformIndices.clear();
		m_bounds.clear();
	}

	void ColliderDebugRenderer::Add(const ColliderComponent& collider, uint32_t transformIndex, const glm::vec4& color)
	{
		m_colliders.push_back(&collider);
		m_transformIndices.push_back(transformIndex);
		m_bounds.push_back({.color = color});
	}

	void ColliderDebugRenderer::ComputeBounds(eastl::span<const glm::mat4> worldMatrices, uint32_t begin, uint32_t end)
	{
		for (uint32_t index = begin; index < end; ++index)
		{
			auto& bounds = m_bounds[index];
			ComputeColliderBounds(worldMatrices[m_transformIndices[index]], *m_colliders[index], bounds.min, bounds.max);
		}
	}
}
