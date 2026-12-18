// EditorAssetActions.h

#pragma once

#include "ECS/Entity.h"
#include "Scripting/ScriptFieldSchema.h"

#include <glm/vec3.hpp>
#include <cstdint>
#include <string>

namespace NeneEngine
{
	struct EditorContext;

	inline constexpr char kTexturedMeshShaderPath[] = "assets/engine/shaders/textured_mesh.shader";

	[[nodiscard]] std::string SetMaterialAsset(EditorContext& context, ECS::Entity entity, const std::string& path,
	                                           bool texture);
	bool CreateSceneAsset(EditorContext& context, const std::string& path, bool isTexture, const glm::vec3& position);
	bool CreateScenePrefab(EditorContext& context, const std::string& path, const glm::vec3& position);
	[[nodiscard]] bool CanCreatePrefabFromEntity(const EditorContext& context, ECS::Entity entity,
	                                             std::uint64_t sceneGeneration);
	[[nodiscard]] std::string CreatePrefabFromEntity(EditorContext& context, ECS::Entity entity,
	                                                 std::uint64_t sceneGeneration, const std::string& name);
	void SaveScriptFieldsToPrefab(EditorContext& context, ECS::Entity entity, const std::string& name,
	                              const ScriptFieldSchema& schema);
} // namespace NeneEngine
