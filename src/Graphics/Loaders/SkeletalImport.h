// SkeletalImport.h

#pragma once

#include "Graphics/Loaders/SkinnedModelLoader.h"

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <ozz/animation/offline/raw_animation.h>

namespace NeneEngine::SkeletalImport
{
	enum class SceneContent
	{
		Skeleton,
		SkinnedModel,
		AnimatedModel
	};

	// The importer owns the returned scene.
	const aiScene& ReadScene(Assimp::Importer& importer, const std::string& path, SceneContent content);
	glm::mat4 ToGlm(const aiMatrix4x4& matrix);
	ImportedSkeleton BuildSkeleton(const aiScene& scene, const std::string& path);
	ImportedSkinnedModel BuildSkinnedModel(const aiScene& scene, const std::string& path);
	ozz::animation::offline::RawAnimation ReadClip(const aiAnimation& source, const ozz::animation::Skeleton& skeleton,
	                                               const std::string& path);
} // namespace NeneEngine::SkeletalImport
