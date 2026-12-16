// EditorEntityActions.h

#pragma once

#include "ECS/Entity.h"

namespace NeneEngine
{
	struct EditorContext;

	void DeleteSelection(EditorContext& context, ECS::Entity clickedEntity = ECS::NullEntity);
} // namespace NeneEngine
