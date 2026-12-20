// InspectorComponentFields.h

#pragma once

#include "ECS/Entity.h"

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

namespace NeneEngine
{
	struct InspectorFieldEdits;

	namespace ECS
	{
		struct MeshRendererComponent;
		struct TagComponent;
		struct TransformComponent;
	}

	void DrawTagFields(ECS::TagComponent& tag, InspectorFieldEdits& edits);
	void DrawMeshRendererFields(ECS::MeshRendererComponent& mesh, InspectorFieldEdits& edits);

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
