// InspectorComponentFields.cpp

#include "Editor/Panels/InspectorComponentFields.h"

#include "InspectorWidgets.h"

#include "ECS/Components/MeshRendererComponent.h"
#include "ECS/Components/TagComponent.h"
#include "ECS/Components/TransformComponent.h"

#include <misc/cpp/imgui_stdlib.h>

namespace NeneEngine
{
	namespace
	{
		constexpr float kPositionDragSpeed = 0.05f;
		constexpr float kRotationDragSpeed = 0.5f;
		constexpr float kScaleDragSpeed = 0.01f;
		constexpr float kMinScale = 0.001f;
		constexpr float kMaxScale = 1000.0f;
		constexpr const char* kPrimitiveTypeNames[] = {"Line", "Triangle", "Quad", "Cube"};
	}

	void DrawTagFields(ECS::TagComponent& tag, InspectorFieldEdits& edits)
	{
		ImGui::InputText("Name", &tag.name);
		TrackItem(edits);
	}

	void DrawMeshRendererFields(ECS::MeshRendererComponent& mesh, InspectorFieldEdits& edits)
	{
		EnumCombo("Primitive", mesh.primitiveType, kPrimitiveTypeNames, edits);
		Checkbox("Visible", mesh.visible, edits);
		ImGui::BeginDisabled(!mesh.CanOcclude() && !mesh.occluder);
		Checkbox("Occluder", mesh.occluder, edits);
		ImGui::SetItemTooltip("Use this untextured opaque cube to hide fully covered objects");
		ImGui::EndDisabled();
	}

	void InspectorTransformFields::Draw(ECS::Entity entity, ECS::TransformComponent& transform,
	                                    InspectorFieldEdits& edits)
	{
		DragVec3("Position", transform.position, kPositionDragSpeed, edits);

		if (entity != m_eulerEntity || transform.rotation != m_eulerSource)
		{
			m_eulerEntity = entity;
			m_eulerSource = transform.rotation;
			m_eulerDegrees = glm::degrees(glm::eulerAngles(transform.rotation));
		}
		if (DragVec3("Rotation", m_eulerDegrees, kRotationDragSpeed, edits))
		{
			transform.rotation = glm::quat(glm::radians(m_eulerDegrees));
			m_eulerSource = transform.rotation;
		}

		DragVec3("Scale", transform.scale, kScaleDragSpeed, edits, kMinScale, kMaxScale);
	}
} // namespace NeneEngine
