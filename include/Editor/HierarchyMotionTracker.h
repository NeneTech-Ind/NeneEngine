// HierarchyMotionTracker.h

#pragma once

#include "ECS/Entity.h"

#include <EASTL/unordered_map.h>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

namespace NeneEngine
{
	class HierarchyMotionTracker
	{
	  public:
		void Update(const entt::registry& registry, bool playing, double now);
		[[nodiscard]] bool IsMoving(ECS::Entity entity, double now) const;

	  private:
		struct MotionSample
		{
			glm::vec3 position{};
			glm::quat rotation{};
			glm::vec3 scale{};
			double lastChangeTime = 0.0;
		};

		eastl::unordered_map<uint32_t, MotionSample> m_samples;
	};
} // namespace NeneEngine
