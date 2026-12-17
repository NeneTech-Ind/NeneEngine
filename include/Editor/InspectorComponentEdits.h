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
				m_pendingLabel = label;
				m_commitPending = [entity, before, name = std::string("Edit ") + label](
				                      ECS::World& editWorld, EditorHistory& editHistory)
				{
					if (!editWorld.GetRegistry().valid(entity)) return;
					if (const auto* current = editWorld.GetComponent<Component>(entity))
						editHistory.RecordComponentChange(name, entity, before, *current);
				};
			}

			if (events.deactivatedAfterEdit && m_pendingLabel == label && m_commitPending)
			{
				m_commitPending(world, history);
				Clear();
			}
		}

		void Clear()
		{
			m_commitPending = nullptr;
			m_pendingLabel = nullptr;
		}

	  private:
		eastl::function<void(ECS::World&, EditorHistory&)> m_commitPending;
		const char* m_pendingLabel = nullptr;
	};
} // namespace NeneEngine
