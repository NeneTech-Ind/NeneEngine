#include "ECS/Systems/Rendering/ColliderDebugRenderer.h"

#include "Core/Profiler.h"
#include "ECS/Components/ColliderComponent.h"
#include "ECS/Components/ContactStateComponent.h"
#include "ECS/Components/RigidbodyComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/Systems/Rendering/RenderJobRange.h"
#include "ECS/World.h"
#include "Graphics/Backend/IRenderAdapter.h"

#include <EASTL/algorithm.h>

namespace NeneEngine::ECS
{
	namespace
	{
		constexpr glm::vec4 kStaticColliderColor{0.3f, 0.6f, 1.0f, 1.0f};
		constexpr glm::vec4 kDynamicColliderColor{0.2f, 1.0f, 0.2f, 1.0f};
		constexpr glm::vec4 kTouchingColliderColor{1.0f, 0.15f, 0.15f, 1.0f};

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

	void ColliderDebugRenderer::Render(const World& world, IRenderAdapter& renderer, const glm::mat4& viewProjection,
	                                   eastl::span<const glm::mat4> worldMatrices,
	                                   eastl::span<const uint32_t> indexByEntity, JobSystem* jobs)
	{
		NENE_PROFILE_SCOPE("Render Collider Bounds");
		m_colliders.clear();
		m_transformIndices.clear();
		m_bounds.clear();

		const auto& registry = world.GetRegistry();
		const auto view = registry.view<const TransformComponent, const ColliderComponent>();
		for (const auto [entity, transform, collider] : view.each())
		{
			const auto slot = entt::to_entity(entity);
			if (slot >= indexByEntity.size() || indexByEntity[slot] >= worldMatrices.size()) continue;

			const auto* contact = registry.try_get<ContactStateComponent>(entity);
			auto color = registry.all_of<RigidbodyComponent>(entity) ? kDynamicColliderColor : kStaticColliderColor;
			if (contact && contact->contactCount > 0) color = kTouchingColliderColor;

			m_colliders.push_back(&collider);
			m_transformIndices.push_back(indexByEntity[slot]);
			m_bounds.push_back({.color = color});
		}

		ForEachRenderRange(jobs, "Collider Bounds", static_cast<uint32_t>(m_bounds.size()),
		                   [this, worldMatrices](uint32_t begin, uint32_t end)
		                   {
			                   ComputeBounds(worldMatrices, begin, end);
		                   });

		for (const auto& box : m_bounds)
			renderer.DrawDebugAABB(box.min, box.max, box.color, viewProjection);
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
