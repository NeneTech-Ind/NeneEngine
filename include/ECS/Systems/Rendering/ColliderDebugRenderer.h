#pragma once

#include <EASTL/span.h>
#include <EASTL/vector.h>
#include <cstdint>
#include <glm/glm.hpp>

namespace NeneEngine::ECS
{
	struct ColliderComponent;

	class ColliderDebugRenderer
	{
	  public:
		struct DebugBounds
		{
			glm::vec3 min{0.0f};
			glm::vec3 max{0.0f};
			glm::vec4 color{1.0f};
		};

		void Clear();
		void Add(const ColliderComponent& collider, uint32_t transformIndex, const glm::vec4& color);
		void ComputeBounds(eastl::span<const glm::mat4> worldMatrices, uint32_t begin, uint32_t end);
		[[nodiscard]] eastl::span<const DebugBounds> GetBounds() const { return m_bounds; }

	  private:
		eastl::vector<const ColliderComponent*> m_colliders;
		eastl::vector<uint32_t> m_transformIndices;
		eastl::vector<DebugBounds> m_bounds;
	};
}
