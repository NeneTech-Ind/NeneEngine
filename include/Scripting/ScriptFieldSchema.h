#pragma once

#include "ECS/Entity.h"

#include <EASTL/algorithm.h>
#include <EASTL/optional.h>
#include <EASTL/variant.h>
#include <EASTL/vector.h>
#include <glm/vec3.hpp>
#include <cmath>
#include <string>

namespace NeneEngine
{

	struct ScriptEntityReference
	{
		ECS::Entity target = ECS::NullEntity;

		bool operator==(const ScriptEntityReference&) const = default;
	};

	using ScriptFieldValue = eastl::variant<bool, int, float, std::string, glm::vec3, ScriptEntityReference>;

	struct ScriptFieldDefinition
	{
		std::string name;
		ScriptFieldValue defaultValue;
		eastl::optional<ScriptFieldValue> minimum;
		eastl::optional<ScriptFieldValue> maximum;
		eastl::vector<std::string> options;
	};

	inline bool IsValidScriptFieldValue(const ScriptFieldDefinition& field, const ScriptFieldValue& value)
	{
		if (value.index() != field.defaultValue.index()) return false;
		if (const auto* number = eastl::get_if<int>(&value))
			return (!field.minimum || *number >= eastl::get<int>(*field.minimum)) &&
			       (!field.maximum || *number <= eastl::get<int>(*field.maximum));
		if (const auto* number = eastl::get_if<float>(&value))
			return std::isfinite(*number) && (!field.minimum || *number >= eastl::get<float>(*field.minimum)) &&
			       (!field.maximum || *number <= eastl::get<float>(*field.maximum));
		if (const auto* text = eastl::get_if<std::string>(&value); text && !field.options.empty())
			return eastl::find(field.options.begin(), field.options.end(), *text) != field.options.end();
		if (const auto* vector = eastl::get_if<glm::vec3>(&value))
			return std::isfinite(vector->x) && std::isfinite(vector->y) && std::isfinite(vector->z);
		return true;
	}

	using ScriptFieldSchema = eastl::vector<ScriptFieldDefinition>;

} // namespace NeneEngine
