#pragma once

#include <EASTL/span.h>
#include <EASTL/vector.h>
#include <cstdint>
#include <glm/glm.hpp>

namespace NeneEngine
{
	class IRenderAdapter;
	class JobSystem;
}

namespace NeneEngine::ECS
{
	class World;
	struct ColliderComponent;

	class ColliderDebugRenderer
	{
	  public:
		void Render(const World& world, IRenderAdapter& renderer, const glm::mat4& viewProjection,
		            eastl::span<const glm::mat4> worldMatrices, eastl::span<const uint32_t> indexByEntity,
		            JobSystem* jobs);

	  private:
		struct DebugBounds
		{
			glm::vec3 min{0.0f};
			glm::vec3 max{0.0f};
			glm::vec4 color{1.0f};
		};

		void ComputeBounds(eastl::span<const glm::mat4> worldMatrices, uint32_t begin, uint32_t end);

		eastl::vector<const ColliderComponent*> m_colliders;
		eastl::vector<uint32_t> m_transformIndices;
		eastl::vector<DebugBounds> m_bounds;
	};
}
