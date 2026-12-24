// InspectorMaterialEdits.cpp

#include "Editor/InspectorMaterialEdits.h"

#include "ECS/Components/MeshRendererComponent.h"
#include "ECS/World.h"
#include "Editor/EditorHistory.h"

namespace NeneEngine
{
	void InspectorMaterialEdits::UpdateTint(ECS::World& world, EditorHistory& history, ECS::Entity entity,
	                                        const glm::vec4& before, bool changed, bool finished)
	{
		if (changed && m_entity != entity)
		{
			CommitPending(world, history);
			m_tintBefore = before;
			m_entity = entity;
		}

		if (finished && m_entity == entity)
		{
			CommitPending(world, history);
			Clear();
		}
	}

	void InspectorMaterialEdits::CommitPending(ECS::World& world, EditorHistory& history)
	{
		if (!world.GetRegistry().valid(m_entity)) return;
		const auto* material = world.GetComponent<ECS::MeshRendererComponent>(m_entity);
		if (material == nullptr || material->tint == m_tintBefore) return;

		auto before = *material;
		before.tint = m_tintBefore;
		history.RecordComponentChange("Change Tint", m_entity, before, *material);
		m_tintBefore = material->tint;
	}
} // namespace NeneEngine
