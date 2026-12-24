// EditorSelection.h

#pragma once

#include "ECS/Entity.h"

#include <EASTL/vector.h>
#include <cstddef>

namespace NeneEngine
{
	class EditorSelection
	{
	public:
		void Select(ECS::Entity entity);
		[[nodiscard]] bool SelectRange(const eastl::vector<ECS::Entity>& rows, ECS::Entity anchor, ECS::Entity target);
		void Add(ECS::Entity entity);
		void Remove(ECS::Entity entity);
		void Toggle(ECS::Entity entity);
		void Clear();
		void RemoveInvalid(const entt::registry& registry);

		[[nodiscard]] bool Contains(ECS::Entity entity) const;
		[[nodiscard]] bool IsEmpty() const { return m_entities.empty(); }
		[[nodiscard]] size_t GetCount() const { return m_entities.size(); }
		[[nodiscard]] ECS::Entity GetActiveEntity() const;
		[[nodiscard]] const eastl::vector<ECS::Entity>& GetEntities() const { return m_entities; }
		[[nodiscard]] eastl::vector<ECS::Entity> GetRoots(const entt::registry& registry) const;

	private:
		eastl::vector<ECS::Entity> m_entities;
	};

} // namespace NeneEngine
