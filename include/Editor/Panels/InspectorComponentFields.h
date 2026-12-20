// InspectorComponentFields.h

#pragma once

#include "ECS/Entity.h"

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

struct ImFont;

namespace NeneEngine
{
	struct InspectorFieldEdits;

	namespace ECS
	{
		struct CameraComponent;
		struct CameraControllerComponent;
		struct ColliderComponent;
		struct ContactStateComponent;
		struct MeshRendererComponent;
		struct MovementComponent;
		struct PlayerControllerComponent;
		struct PrimitiveControlComponent;
		struct RigidbodyComponent;
		struct TagComponent;
		struct TransformComponent;
	}

	void DrawTagFields(ECS::TagComponent& tag, InspectorFieldEdits& edits);
	void DrawMeshRendererFields(ECS::MeshRendererComponent& mesh, InspectorFieldEdits& edits);
	void DrawColliderFields(ECS::ColliderComponent& collider, InspectorFieldEdits& edits);
	void DrawRigidbodyFields(ECS::RigidbodyComponent& rigidbody, InspectorFieldEdits& edits);
	void DrawContactStateFields(const ECS::ContactStateComponent& contact, ImFont* valueFont);
	void DrawMovementFields(ECS::MovementComponent& movement, InspectorFieldEdits& edits);
	void DrawPlayerControllerFields(ECS::PlayerControllerComponent& controller, InspectorFieldEdits& edits);
	void DrawPrimitiveControlFields(ECS::PrimitiveControlComponent& control, InspectorFieldEdits& edits);
	void DrawCameraFields(ECS::CameraComponent& camera, InspectorFieldEdits& edits);
	void DrawCameraControllerFields(ECS::CameraControllerComponent& controller, InspectorFieldEdits& edits);

	class InspectorTransformFields final
	{
	  public:
		void Draw(ECS::Entity entity, ECS::TransformComponent& transform, InspectorFieldEdits& edits);
		void Clear() { m_eulerEntity = ECS::NullEntity; }

	  private:
		ECS::Entity m_eulerEntity = ECS::NullEntity;
		glm::quat m_eulerSource = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
		glm::vec3 m_eulerDegrees = {0.0f, 0.0f, 0.0f};
	};
} // namespace NeneEngine
