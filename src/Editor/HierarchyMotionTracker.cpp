// HierarchyMotionTracker.cpp

#include "Editor/HierarchyMotionTracker.h"

#include "ECS/Components/TransformComponent.h"

#include <entt/entity/registry.hpp>
#include <glm/common.hpp>
#include <glm/vector_relational.hpp>
#include <utility>

namespace NeneEngine
{
	namespace
	{
		constexpr float kMotionEpsilon = 1.0e-4f;
		constexpr double kMotionHoldSeconds = 0.3;

		bool HasChanged(const glm::vec3& current, const glm::vec3& previous)
		{
			return glm::any(glm::greaterThan(glm::abs(current - previous), glm::vec3(kMotionEpsilon)));
		}
	}

	void HierarchyMotionTracker::Update(const entt::registry& registry, bool playing, double now)
	{
		if (!playing)
		{
			m_samples.clear();
			return;
		}

		eastl::unordered_map<uint32_t, MotionSample> samples;
		for (const auto [entity, transform] : registry.view<ECS::TransformComponent>().each())
		{
			MotionSample sample{transform.position, transform.rotation, transform.scale, -kMotionHoldSeconds};
			const uint32_t key = static_cast<uint32_t>(entt::to_integral(entity));
			if (const auto previous = m_samples.find(key); previous != m_samples.end())
			{
				const MotionSample& last = previous->second;
				const bool hasMoved = HasChanged(transform.position, last.position) ||
				                      HasChanged(transform.scale, last.scale) ||
				                      glm::abs(glm::dot(transform.rotation, last.rotation)) < 1.0f - kMotionEpsilon;
				sample.lastChangeTime = hasMoved ? now : last.lastChangeTime;
			}
			samples.emplace(key, sample);
		}
		m_samples = std::move(samples);
	}

	bool HierarchyMotionTracker::IsMoving(ECS::Entity entity, double now) const
	{
		const auto sample = m_samples.find(static_cast<uint32_t>(entt::to_integral(entity)));
		return sample != m_samples.end() && now - sample->second.lastChangeTime <= kMotionHoldSeconds;
	}
} // namespace NeneEngine
