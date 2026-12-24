// InspectorComponentEdits.h

#pragma once

#include "ECS/Components/MeshRendererComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/World.h"
#include "Editor/EditorHistory.h"

#include <EASTL/functional.h>
#include <string>
#include <type_traits>

namespace NeneEngine
{
	class InspectorComponentEdits final
	{
	  public:
		struct FrameEvents
		{
			bool activated = false;
			bool deactivatedAfterEdit = false;
			bool changedInstantly = false;
			bool changed = false;
		};

		template <typename Component>
		void RecordFrame(ECS::World& world, EditorHistory& history, ECS::Entity entity, const char* label,
		                 const Component& before, const Component& after, const FrameEvents& events)
		{
			auto& registry = world.GetRegistry();
			if constexpr (std::is_same_v<Component, ECS::TransformComponent>)
			{
				if (before.position != after.position || before.rotation != after.rotation || before.scale != after.scale)
					registry.patch<Component>(entity);
			}
			if constexpr (std::is_same_v<Component, ECS::MeshRendererComponent>)
			{
				if (before.visible != after.visible || before.primitiveType != after.primitiveType)
					registry.patch<Component>(entity);
			}

			if (events.changedInstantly)
				history.RecordComponentChange(std::string("Edit ") + label, entity, before, after);

			if (events.activated)
			{
				m_pendingEntity = entity;
				m_pendingLabel = label;
				m_pendingChanged = false;
				m_commitPending = [entity, baseline = Component(before), name = std::string("Edit ") + label](
				                      ECS::World& editWorld, EditorHistory& editHistory) mutable
				{
					if (!editWorld.GetRegistry().valid(entity)) return;
					if (const auto* current = editWorld.GetComponent<Component>(entity))
					{
						editHistory.RecordComponentChange(name, entity, baseline, *current);
						baseline = *current;
					}
				};
			}

			if (m_pendingEntity != entity || m_pendingLabel != label) return;
			m_pendingChanged |= events.changed;
			if (events.deactivatedAfterEdit)
			{
				CommitPending(world, history);
				Clear();
			}
		}

		void CommitPending(ECS::World& world, EditorHistory& history)
		{
			if (!m_pendingChanged || !m_commitPending) return;
			m_commitPending(world, history);
			m_pendingChanged = false;
		}

		void Clear()
		{
			m_commitPending = nullptr;
			m_pendingLabel = nullptr;
			m_pendingEntity = ECS::NullEntity;
			m_pendingChanged = false;
		}

	  private:
		eastl::function<void(ECS::World&, EditorHistory&)> m_commitPending;
		const char* m_pendingLabel = nullptr;
		ECS::Entity m_pendingEntity = ECS::NullEntity;
		bool m_pendingChanged = false;
	};
} // namespace NeneEngine
