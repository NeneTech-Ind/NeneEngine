// InspectorComponentFields.cpp

#include "Editor/Panels/InspectorComponentFields.h"

#include "InspectorWidgets.h"

#include "ECS/Components/CameraComponent.h"
#include "ECS/Components/CameraControllerComponent.h"
#include "ECS/Components/ColliderComponent.h"
#include "ECS/Components/ContactStateComponent.h"
#include "ECS/Components/MeshRendererComponent.h"
#include "ECS/Components/MovementComponent.h"
#include "ECS/Components/PlayerControllerComponent.h"
#include "ECS/Components/PrimitiveControlComponent.h"
#include "ECS/Components/RigidbodyComponent.h"
#include "ECS/Components/TagComponent.h"
#include "ECS/Components/TransformComponent.h"

#include <glm/gtc/type_ptr.hpp>
#include <misc/cpp/imgui_stdlib.h>
#include <string>

namespace NeneEngine
{
	namespace
	{
		constexpr float kPositionDragSpeed = 0.05f;
		constexpr float kRotationDragSpeed = 0.5f;
		constexpr float kScaleDragSpeed = 0.01f;
		constexpr float kMinScale = 0.001f;
		constexpr float kMaxScale = 1000.0f;
		constexpr float kMinMass = 0.001f;
		constexpr float kMinColliderSize = 0.001f;
		constexpr float kMaxColliderSize = 1000.0f;
		constexpr const char* kPrimitiveTypeNames[] = {"Line", "Triangle", "Quad", "Cube"};
		constexpr const char* kColliderTypeNames[] = {"Box", "Sphere"};

		void ReadOnlyVec3(const char* label, const glm::vec3& value, InspectorFieldEdits& edits)
		{
			glm::vec3 copy = value;
			ImGui::BeginDisabled();
			if (edits.colors != nullptr)
				DrawAxisField(label, glm::value_ptr(copy), 1.0f, 0.0f, 0.0f, ImGuiSliderFlags_None, edits);
			else
				DrawValueField(label, edits,
				               [&](const char* widgetId) { return ImGui::DragFloat3(widgetId, glm::value_ptr(copy)); });
			ImGui::EndDisabled();
		}

		void DrawReadOnlyValue(ImFont* font, const char* label, const char* value)
		{
			if (font != nullptr) ImGui::PushFont(font, 0.0f);
			ImGui::TextUnformatted(value);
			if (font != nullptr) ImGui::PopFont();
			ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
			ImGui::TextUnformatted(label);
		}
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

	void DrawColliderFields(ECS::ColliderComponent& collider, InspectorFieldEdits& edits)
	{
		EnumCombo("Type", collider.type, kColliderTypeNames, edits);
		if (collider.type == ECS::ColliderType::Box)
			DragVec3("Half Extents", collider.halfExtents, 0.01f, edits, kMinColliderSize, kMaxColliderSize);
		else
			DragFloat("Radius", collider.radius, 0.01f, edits, kMinColliderSize, kMaxColliderSize);
		DragVec3("Offset", collider.offset, 0.01f, edits);
	}

	void DrawRigidbodyFields(ECS::RigidbodyComponent& rigidbody, InspectorFieldEdits& edits)
	{
		DragFloat("Mass", rigidbody.mass, 0.01f, edits, kMinMass, 10000.0f);
		Checkbox("Use Gravity", rigidbody.useGravity, edits);
		Checkbox("Freeze Rotation", rigidbody.freezeRotation, edits);
		DragVec3("Acceleration", rigidbody.acceleration, 0.05f, edits);
		ReadOnlyVec3("Velocity", rigidbody.velocity, edits);
	}

	void DrawContactStateFields(const ECS::ContactStateComponent& contact, ImFont* valueFont)
	{
		const std::string contactCount = std::to_string(contact.contactCount);
		DrawReadOnlyValue(valueFont, "Contacts", contactCount.c_str());
		DrawReadOnlyValue(valueFont, "Grounded", contact.isGrounded ? "yes" : "no");
	}

	void DrawMovementFields(ECS::MovementComponent& movement, InspectorFieldEdits& edits)
	{
		DragVec3("Velocity", movement.velocity, 0.05f, edits);
		Checkbox("Oscillate", movement.useOscillation, edits);
		if (!movement.useOscillation) return;
		DragVec3("Origin", movement.origin, 0.05f, edits);
		DragVec3("Axis", movement.oscillationAxis, 0.01f, edits);
		DragFloat("Amplitude", movement.oscillationAmplitude, 0.01f, edits);
		DragFloat("Speed", movement.oscillationSpeed, 0.01f, edits);
	}

	void DrawPlayerControllerFields(ECS::PlayerControllerComponent& controller, InspectorFieldEdits& edits)
	{
		DragFloat("Move Speed", controller.moveSpeed, 0.05f, edits, 0.0f, 100.0f);
		DragFloat("Jump Speed", controller.jumpSpeed, 0.05f, edits, 0.0f, 100.0f);
	}

	void DrawPrimitiveControlFields(ECS::PrimitiveControlComponent& control, InspectorFieldEdits& edits)
	{
		DragFloat("Move Speed", control.moveSpeed, 0.05f, edits, 0.0f, 100.0f);
		DragFloat("Scale Smoothing", control.scaleSmoothing, 0.1f, edits, 0.0f, 100.0f);
		DragFloat("Rotation Smoothing", control.rotationSmoothing, 0.1f, edits, 0.0f, 100.0f);
	}

	void DrawCameraFields(ECS::CameraComponent& camera, InspectorFieldEdits& edits)
	{
		DragFloat("FOV", camera.fovDegrees, 0.1f, edits, 1.0f, 179.0f);
		DragFloat("Near", camera.nearPlane, 0.01f, edits, 0.001f, camera.farPlane);
		DragFloat("Far", camera.farPlane, 1.0f, edits, camera.nearPlane, 100000.0f);
		DrawReadOnlyValue(edits.valueFont, "Primary", camera.isPrimary ? "yes" : "no");
	}

	void DrawCameraControllerFields(ECS::CameraControllerComponent& controller, InspectorFieldEdits& edits)
	{
		DragFloat("Move Speed", controller.moveSpeed, 0.05f, edits, 0.0f, 100.0f);
		DragFloat("Sprint Multiplier", controller.sprintMultiplier, 0.05f, edits, 1.0f, 20.0f);
		DragFloat("Look Sensitivity", controller.lookSensitivity, 0.0001f, edits, 0.0001f, 0.1f);
	}
} // namespace NeneEngine
