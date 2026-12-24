// EditorEntityActions.h

#pragma once

#include "ECS/Entity.h"

namespace NeneEngine
{
	struct EditorContext;

	void DeleteSelection(EditorContext& context, ECS::Entity clickedEntity = ECS::NullEntity);
	void ReparentEntity(EditorContext& context, ECS::Entity entity, ECS::Entity parent);
} // namespace NeneEngine
