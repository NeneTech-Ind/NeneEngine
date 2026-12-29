#pragma once

#include "ECS/Entity.h"

#include <EASTL/variant.h>
#include <glm/vec3.hpp>
#include <string>

namespace NeneEngine
{

	struct ScriptEntityReference
	{
		ECS::Entity target = ECS::NullEntity;

		bool operator==(const ScriptEntityReference&) const = default;
	};

	using ScriptFieldValue = eastl::variant<bool, int, float, std::string, glm::vec3, ScriptEntityReference>;

} // namespace NeneEngine
