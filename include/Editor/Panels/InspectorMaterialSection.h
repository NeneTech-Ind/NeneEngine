// InspectorMaterialSection.h

#pragma once

#include "ECS/Entity.h"

#include <string>

namespace NeneEngine
{
	struct EditorContext;
	class InspectorMaterialEdits;

	namespace ECS
	{
		struct MeshRendererComponent;
	}

	class InspectorMaterialSection final
	{
	  public:
		void Draw(EditorContext& context, InspectorMaterialEdits& edits, ECS::Entity entity,
		          ECS::MeshRendererComponent& material);
		static void DrawMeshChildHint(const EditorContext& context, ECS::Entity entity);
		void Clear() { m_error.clear(); }

	  private:
		void DrawAsset(EditorContext& context, ECS::Entity entity, const ECS::MeshRendererComponent& material,
		               bool texture);

		std::string m_error;
	};
} // namespace NeneEngine
