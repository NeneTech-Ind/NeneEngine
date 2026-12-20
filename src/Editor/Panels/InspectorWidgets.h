// InspectorWidgets.h

#pragma once

#include "ECS/Components/TagComponent.h"
#include "ECS/Entity.h"
#include "Editor/InspectorComponentEdits.h"
#include "Editor/Theme/EditorThemeConfig.h"
#include "Editor/Theme/EditorWidgets.h"

#include <EASTL/string.h>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>

#include <cstddef>
#include <string>

namespace NeneEngine
{
	struct InspectorFieldEdits
	{
		InspectorComponentEdits::FrameEvents component;
		bool active = false;
		ImFont* valueFont = nullptr;
		const EditorThemeColorsConfig* colors = nullptr;
	};

	inline void TrackItem(InspectorFieldEdits& edits)
	{
		edits.component.activated |= ImGui::IsItemActivated();
		edits.active |= ImGui::IsItemActive();
		edits.component.changed |= ImGui::IsItemEdited();
		edits.component.deactivatedAfterEdit |= ImGui::IsItemDeactivatedAfterEdit();
	}

	template <typename DrawWidget>
	inline bool DrawValueField(const char* label, InspectorFieldEdits& edits, DrawWidget&& drawWidget)
	{
		if (edits.valueFont == nullptr)
		{
			const bool changed = drawWidget(label);
			TrackItem(edits);
			return changed;
		}

		const eastl::string widgetId = eastl::string("##") + label;
		ImGui::PushFont(edits.valueFont, 0.0f);
		const bool changed = drawWidget(widgetId.c_str());
		ImGui::PopFont();
		TrackItem(edits);

		ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
		ImGui::TextUnformatted(label);
		return changed;
	}

	inline bool DrawAxisField(const char* label, float* values, float speed, float min, float max, ImGuiSliderFlags flags,
	                          InspectorFieldEdits& edits)
	{
		const ImVec4 axisColors[3] = {edits.colors->axisX, edits.colors->axisY, edits.colors->axisZ};
		const AxisDragResult result = DragFloat3Axes(label, values, speed, min, max, flags, axisColors, edits.valueFont);
		edits.component.activated |= result.activated;
		edits.active |= result.active;
		edits.component.changed |= result.changed;
		edits.component.deactivatedAfterEdit |= result.deactivatedAfterEdit;
		return result.changed;
	}

	inline bool DragVec3(const char* label, glm::vec3& value, float speed, InspectorFieldEdits& edits, float min = 0.0f,
	                     float max = 0.0f)
	{
		const ImGuiSliderFlags flags = min < max ? ImGuiSliderFlags_AlwaysClamp : ImGuiSliderFlags_None;
		if (edits.colors != nullptr)
			return DrawAxisField(label, glm::value_ptr(value), speed, min, max, flags, edits);

		return DrawValueField(
		    label, edits, [&](const char* widgetId)
		    { return ImGui::DragFloat3(widgetId, glm::value_ptr(value), speed, min, max, "%.3f", flags); });
	}

	inline bool DragFloat(const char* label, float& value, float speed, InspectorFieldEdits& edits, float min = 0.0f,
	                      float max = 0.0f)
	{
		return DrawValueField(label, edits,
		                      [&](const char* widgetId)
		                      {
			                      return ImGui::DragFloat(widgetId, &value, speed, min, max, "%.3f",
			                                              min < max ? ImGuiSliderFlags_AlwaysClamp
			                                                        : ImGuiSliderFlags_None);
		                      });
	}

	inline bool Checkbox(const char* label, bool& value, InspectorFieldEdits& edits)
	{
		const bool changed = ImGui::Checkbox(label, &value);
		TrackItem(edits);
		return changed;
	}

	template <typename Enum, std::size_t Count>
	bool EnumCombo(const char* label, Enum& value, const char* const (&names)[Count], InspectorFieldEdits& edits)
	{
		int index = static_cast<int>(value);
		if (!ImGui::Combo(label, &index, names, static_cast<int>(Count))) return false;

		value = static_cast<Enum>(index);
		edits.component.changedInstantly = true;
		return true;
	}

	inline const char* GetEntityName(const entt::registry& registry, ECS::Entity entity)
	{
		const auto* tag = registry.try_get<ECS::TagComponent>(entity);
		return tag != nullptr && !tag->name.empty() ? tag->name.c_str() : "Entity";
	}

	inline std::string GetEntityLabel(const entt::registry& registry, ECS::Entity entity)
	{
		const std::string name = GetEntityName(registry, entity);
		return name + " (" + std::to_string(entt::to_integral(entity)) + ")";
	}
} // namespace NeneEngine
