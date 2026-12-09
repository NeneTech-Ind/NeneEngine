// SkeletalImport.h

#pragma once

#include "Graphics/Loaders/SkeletonLoader.h"

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <ozz/animation/offline/raw_animation.h>

namespace NeneEngine::SkeletalImport
{
	// The importer owns the returned scene.
	const aiScene& ReadScene(Assimp::Importer& importer, const std::string& path, bool loadAnimations);
	ImportedSkeleton BuildSkeleton(const aiScene& scene, const std::string& path);
	ozz::animation::offline::RawAnimation ReadClip(const aiAnimation& source, const ozz::animation::Skeleton& skeleton,
	                                               const std::string& path);
} // namespace NeneEngine::SkeletalImport
