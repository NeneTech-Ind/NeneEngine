// InspectorScriptSection.cpp

#include "Editor/Panels/InspectorScriptSection.h"

#include "InspectorWidgets.h"

#include "Core/NeneLogger.h"
#include "Core/PathResolver.h"
#include "ECS/Components/ScriptComponent.h"
#include "ECS/World.h"
#include "Editor/EditorAssetActions.h"
#include "Editor/EditorContext.h"
#include "Editor/InspectorScriptEdits.h"
#include "Scripting/ScriptEngine.h"

#include <EASTL/algorithm.h>
#include <charconv>
#include <cmath>
#include <limits>
#include <misc/cpp/imgui_stdlib.h>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace NeneEngine
{
	namespace
	{
		constexpr float kPositionDragSpeed = 0.05f;

		template <typename Number>
		bool InputScriptNumber(const char* id, Number& value)
		{
			char buffer[64];
			const auto formatted = std::to_chars(buffer, buffer + sizeof(buffer), value);
			std::string text(buffer, formatted.ptr);
			const bool submitted = ImGui::InputText(id, &text, ImGuiInputTextFlags_EnterReturnsTrue);
			const bool finished = submitted || ImGui::IsItemDeactivatedAfterEdit();
			if (!finished && !ImGui::IsItemActive()) return false;

			const char* first = text.data();
			const char* end = first + text.size();
			if (first != end && *first == '+' && first + 1 != end && first[1] != '-') ++first;
			Number parsed{};
			const auto result = std::from_chars(first, end, parsed);
			if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(parsed))
			{
				ImGui::SetItemTooltip("Enter a valid number");
				return false;
			}
			if (!finished || parsed == value) return false;
			value = parsed;
			return true;
		}

		template <typename Number>
		bool DrawRangedScriptField(const char* label, Number& value, Number min, Number max, InspectorFieldEdits& edits)
		{
			// ImGui sliders require bounds within half the numeric type's range.
			const bool useSlider = min >= std::numeric_limits<Number>::lowest() / 2 &&
			                       max <= (std::numeric_limits<Number>::max)() / 2;
			return DrawValueField(label, edits, [&](const char* id)
			{
				if (useSlider)
				{
					const float width = ImGui::CalcItemWidth();
					const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
					const float inputWidth = (eastl::max)(1.0f, (width - spacing) * 0.35f);
					ImGui::PushID(id);
					ImGui::SetNextItemWidth((eastl::max)(1.0f, width - spacing - inputWidth));
					bool changed;
					if constexpr (std::is_same_v<Number, int>)
						changed = ImGui::SliderInt("##slider", &value, min, max);
					else
						changed = ImGui::SliderFloat("##slider", &value, min, max, "%.3f");
					TrackItem(edits);
					ImGui::SameLine(0.0f, spacing);
					ImGui::SetNextItemWidth(inputWidth);
					auto typedValue = value;
					const bool typed = InputScriptNumber("##value", typedValue);
					if (typed && !changed) value = typedValue;
					TrackItem(edits);
					ImGui::PopID();
					if (edits.valueFont == nullptr)
					{
						ImGui::SameLine(0.0f, spacing);
						ImGui::TextUnformatted(label);
					}
					return changed || typed;
				}
				return InputScriptNumber(id, value);
			});
		}

		bool DrawScriptEntityReference(const char* label, ScriptEntityReference& value, const entt::registry& registry,
		                               ImGuiTextFilter& filter)
		{
			std::string preview = value.target == ECS::NullEntity ? "None" : "Missing entity";
			if (registry.valid(value.target)) preview = GetEntityLabel(registry, value.target);
			if (!ImGui::BeginCombo(label, preview.c_str(), ImGuiComboFlags_HeightLarge)) return false;

			if (ImGui::IsWindowAppearing())
			{
				filter.Clear();
				ImGui::SetKeyboardFocusHere();
			}
			filter.Draw("Filter");

			auto selected = value.target;
			if (ImGui::Selectable("None", selected == ECS::NullEntity)) selected = ECS::NullEntity;
			for (const auto entity : registry.view<entt::entity>())
			{
				const auto entityLabel = GetEntityLabel(registry, entity);
				if (!filter.PassFilter(entityLabel.c_str())) continue;
				ImGui::PushID(static_cast<int>(entt::to_integral(entity)));
				if (ImGui::Selectable(entityLabel.c_str(), entity == selected)) selected = entity;
				ImGui::PopID();
			}
			ImGui::EndCombo();

			if (selected == value.target) return false;
			value.target = selected;
			return true;
		}

		bool DrawScriptField(const ScriptFieldDefinition& field, ScriptFieldValue& value, InspectorFieldEdits& edits,
		                     const entt::registry& registry, ImGuiTextFilter& entityFilter)
		{
			const char* label = field.name.c_str();
			if (!field.options.empty())
			{
				auto& current = eastl::get<std::string>(value);
				bool changed = false;
				if (ImGui::BeginCombo(label, current.c_str()))
				{
					for (const auto& option : field.options)
						if (ImGui::Selectable(option.c_str(), option == current))
						{
							current = option;
							changed = true;
						}
					ImGui::EndCombo();
				}
				return changed;
			}
			return eastl::visit(
			    [&](auto& current)
			    {
				    using Value = std::decay_t<decltype(current)>;
				    if constexpr (std::is_same_v<Value, bool>)
					    return Checkbox(label, current, edits);
				    else if constexpr (std::is_same_v<Value, int>)
					    return field.minimum ? DrawRangedScriptField(label, current, eastl::get<int>(*field.minimum),
					                                                eastl::get<int>(*field.maximum), edits)
					                         : DrawValueField(label, edits, [&](const char* id)
					                           { return ImGui::DragInt(id, &current); });
				    else if constexpr (std::is_same_v<Value, float>)
					    return field.minimum ? DrawRangedScriptField(label, current, eastl::get<float>(*field.minimum),
					                                                eastl::get<float>(*field.maximum), edits)
					                         : DragFloat(label, current, 0.05f, edits);
				    else if constexpr (std::is_same_v<Value, std::string>)
					    return DrawValueField(label, edits,
					                          [&](const char* id) { return ImGui::InputText(id, &current); });
				    else if constexpr (std::is_same_v<Value, glm::vec3>)
					    return DragVec3(label, current, kPositionDragSpeed, edits);
				    else if constexpr (std::is_same_v<Value, ScriptEntityReference>)
					    return DrawScriptEntityReference(label, current, registry, entityFilter);
			    },
			    value);
		}

		void DrawSaveToPrefab(EditorContext& context, ScriptEngine& engine, InspectorScriptEdits& scriptEdits,
		                      ECS::Entity entity, const ScriptFieldSchema& schema)
		{
			if (!context.prefabs) return;
			constexpr const char* popup = "Choose prefab";
			ImGui::BeginDisabled(!context.CanEdit());
			if (ImGui::Button("Save Script Fields to Prefab...")) ImGui::OpenPopup(popup);
			ImGui::EndDisabled();
			if (!ImGui::BeginPopup(popup)) return;

			bool hasPrefabs = false;
			if (context.CanEdit())
			{
				for (const auto& asset : context.assets.Entries())
				{
					if (asset.kind != AssetKind::Prefab) continue;
					hasPrefabs = true;
					const auto name = GenericPathToUtf8(PathFromUtf8(asset.path).lexically_relative("assets/prefabs"));
					if (!ImGui::MenuItem(name.c_str())) continue;

					try
					{
						scriptEdits.Finish(context, engine);
						if (scriptEdits.HasDraftFor(entity))
							throw std::runtime_error("Correct the invalid script field before saving");
						SaveScriptFieldsToPrefab(context, entity, name, schema);
					}
					catch (const std::exception& exception)
					{
						NENE_LOG_ERROR("Could not save script fields to prefab '{}': {}", name, exception.what());
						context.SetStatus(EditorStatusKind::Danger, exception.what());
					}
					break;
				}
			}
			else
			{
				ImGui::CloseCurrentPopup();
			}
			if (!hasPrefabs) ImGui::TextDisabled("No prefab assets found");
			ImGui::EndPopup();
		}
	}

	bool InspectorScriptSection::Draw(EditorContext& context, ScriptEngine& engine, InspectorScriptEdits& scriptEdits,
	                                  ECS::Entity entity, const ECS::ScriptComponent& script)
	{
		ComponentCardScope card;
		if (script.scriptPath.empty())
		{
			ImGui::TextDisabled("No script assigned");
			return false;
		}

		ImGui::TextWrapped("Path: %s", script.scriptPath.c_str());
		const auto path = PathFromUtf8(script.scriptPath);
		const auto* schema = engine.LoadFieldSchema(path, script.instructionLimit);

		if (schema == nullptr)
		{
			ImGui::TextWrapped("Could not load script. See the Console for details.");
			if (context.CanEdit() && ImGui::Button("Retry##ScriptLoad")) engine.ReloadScript(path);
			return false;
		}

		const auto revision = engine.GetScriptRevision(path);
		scriptEdits.FinishOnRevisionChange(context, engine, script.scriptPath, revision);

		if (schema->empty())
		{
			ImGui::TextDisabled("This script exposes no fields");
			return false;
		}

		const bool canEdit = context.CanEdit();
		bool editActive = false;
		ImGui::PushID("Script");
		ImGui::PushID(static_cast<int>(entt::to_integral(entity)));
		ImGui::PushID(script.scriptPath.c_str());
		ImGui::PushID(std::to_string(revision).c_str());
		ImGui::BeginDisabled(!canEdit);
		for (const auto& field : *schema)
		{
			const auto override = script.fields.find(field.name);
			const auto& saved = override != script.fields.end() ? override->second : field.defaultValue;
			const auto* draft = canEdit ? scriptEdits.GetDraftValue(entity, script.scriptPath, field.name) : nullptr;
			const bool editing = draft != nullptr;
			const auto& currentValue = editing ? *draft : saved;
			auto value = currentValue;
			if (value.index() != field.defaultValue.index()) value = field.defaultValue;
			const bool invalid = !IsValidScriptFieldValue(field, currentValue);
			InspectorFieldEdits edits{};
			edits.valueFont = context.monospaceFont;
			edits.colors = context.themeColors;
			ImGui::PushID(field.name.c_str());
			if (invalid) ImGui::PushStyleColor(ImGuiCol_FrameBg, context.themeColors ? context.themeColors->danger : ImVec4(0.8f, 0.1f, 0.1f, 1.0f));
			const bool changed = DrawScriptField(field, value, edits, context.world.GetRegistry(), m_entityFilter) &&
			                     canEdit;
			if (invalid) ImGui::PopStyleColor();
			if (invalid) ImGui::TextColored(context.themeColors ? context.themeColors->danger : ImVec4(0.8f, 0.1f, 0.1f, 1.0f), "Invalid value");
			ImGui::PopID();

			if (changed)
				scriptEdits.Update(context, engine, entity, script.scriptPath, revision, field.name, saved,
				                     std::move(value));
			if (editing || changed)
			{
				editActive = edits.active;
				if (!editActive) scriptEdits.Finish(context, engine);
			}
		}
		ImGui::EndDisabled();
		ImGui::PopID();
		ImGui::PopID();
		DrawSaveToPrefab(context, engine, scriptEdits, entity, *schema);
		ImGui::PopID();
		ImGui::PopID();
		return editActive;
	}
} // namespace NeneEngine
