// EditorAssetActions.h

#pragma once

#include "ECS/Entity.h"

#include <glm/vec3.hpp>
#include <string>

namespace NeneEngine
{
	struct EditorContext;

	inline constexpr char kTexturedMeshShaderPath[] = "assets/engine/shaders/textured_mesh.shader";

	[[nodiscard]] std::string SetMaterialAsset(EditorContext& context, ECS::Entity entity, const std::string& path,
	                                           bool texture);
	bool CreateSceneAsset(EditorContext& context, const std::string& path, bool isTexture, const glm::vec3& position);
	bool CreateScenePrefab(EditorContext& context, const std::string& path, const glm::vec3& position);
} // namespace NeneEngine
