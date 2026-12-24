// ViewportTransformEdit.cpp

#include "Editor/ViewportTransformEdit.h"

#include "ECS/World.h"
#include "Editor/EditorHistory.h"
#include "Editor/EditorSelection.h"

#include <cmath>

namespace NeneEngine
{
	namespace
	{
		constexpr float kMinAxisScale = 1e-6f;

		void DecomposeTransform(const glm::mat4& matrix, glm::vec3& position, glm::quat& rotation, glm::vec3& scale)
		{
			position = glm::vec3(matrix[3]);

			glm::vec3 axes[3] = {glm::vec3(matrix[0]), glm::vec3(matrix[1]), glm::vec3(matrix[2])};
			scale = {glm::length(axes[0]), glm::length(axes[1]), glm::length(axes[2])};
			if (glm::determinant(glm::mat3(matrix)) < 0.0f) scale.x = -scale.x;

			for (int axis = 0; axis < 3; ++axis)
			{
				if (std::abs(scale[axis]) < kMinAxisScale) scale[axis] = kMinAxisScale;
				axes[axis] /= scale[axis];
			}

			rotation = glm::normalize(glm::quat_cast(glm::mat3(axes[0], axes[1], axes[2])));
		}
	} // namespace

	bool ViewportTransformEdit::IsGroupTranslation(const EditorSelection& selection) const
	{
		return m_active ? !m_group.IsEmpty() : selection.GetCount() > 1;
	}

	eastl::optional<ViewportTransformEdit::Frame> ViewportTransformEdit::PrepareFrame(
	    const ECS::World& world, const EditorSelection& selection, ECS::Entity camera)
	{
		const auto& registry = world.GetRegistry();
		const ECS::Entity entity = m_active ? m_entity : selection.GetActiveEntity();
		if (!registry.valid(entity) || entity == camera) return eastl::nullopt;
		const auto* transform = registry.try_get<ECS::TransformComponent>(entity);
		if (transform == nullptr) return eastl::nullopt;

		if (!m_active)
		{
			m_group.Clear();
			if (IsGroupTranslation(selection) && !m_group.Begin(world, selection, camera)) return eastl::nullopt;
		}

		const glm::mat4 parentWorld = GroupTranslation::ComputeParentWorldMatrix(world, entity);
		const glm::mat4 worldMatrix = parentWorld * transform->GetModelMatrix();
		if (!m_active)
		{
			m_entity = entity;
			m_before = *transform;
			m_groupOrigin = glm::vec3(worldMatrix[3]);
		}
		return Frame{parentWorld, worldMatrix};
	}

	void ViewportTransformEdit::Apply(ECS::World& world, const Frame& frame, GizmoOperation operation) const
	{
		if (!m_group.IsEmpty())
		{
			m_group.Apply(world, glm::vec3(frame.worldMatrix[3]) - m_groupOrigin);
			return;
		}

		glm::vec3 position;
		glm::quat rotation;
		glm::vec3 scale;
		DecomposeTransform(glm::inverse(frame.parentWorld) * frame.worldMatrix, position, rotation, scale);
		world.GetRegistry().patch<ECS::TransformComponent>(m_entity, [&](ECS::TransformComponent& transform)
		{
			switch (operation)
			{
			case GizmoOperation::Translate:
				transform.position = position;
				break;
			case GizmoOperation::Rotate:
				transform.rotation = rotation;
				break;
			case GizmoOperation::Scale:
				transform.scale = scale;
				break;
			}
		});
	}

	void ViewportTransformEdit::UpdateUsage(const ECS::World& world, EditorHistory& history, bool isUsing,
	                                        bool recordHistory)
	{
		if (!isUsing && m_active)
		{
			if (recordHistory)
			{
				if (!m_group.IsEmpty())
					m_group.Record(world, history);
				else if (world.GetRegistry().valid(m_entity))
				{
					if (const auto* transform = world.GetRegistry().try_get<ECS::TransformComponent>(m_entity))
						history.RecordComponentChange("Gizmo Transform", m_entity, m_before, *transform);
				}
			}
			Clear();
		}
		m_active = isUsing;
	}

	void ViewportTransformEdit::Clear()
	{
		m_active = false;
		m_entity = ECS::NullEntity;
		m_group.Clear();
	}
} // namespace NeneEngine
