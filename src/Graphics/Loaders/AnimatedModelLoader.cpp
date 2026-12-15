// AnimatedModelLoader.cpp

#include "Graphics/Loaders/AnimatedModelLoader.h"

#include "Core/Profiler.h"
#include "SkeletalImport.h"

#include <EASTL/string_view.h>
#include <EASTL/unordered_set.h>
#include <ozz/animation/offline/animation_builder.h>
#include <stdexcept>

namespace NeneEngine
{
	const AnimationClip* ImportedAnimatedModel::FindClip(std::string_view name) const noexcept
	{
		for (const auto& clip : m_clips)
		{
			if (clip.GetName() == name) return &clip;
		}
		return nullptr;
	}

	ImportedAnimatedModel LoadAnimatedModelFromFile(const std::string& path)
	{
		NENE_PROFILE_SCOPE("Animated Model Load");
		NENE_PROFILE_ZONE_TEXT(path.data(), path.size());

		Assimp::Importer importer;
		const auto& scene = SkeletalImport::ReadScene(importer, path, SkeletalImport::SceneContent::AnimatedModel);
		if (!scene.HasAnimations()) throw std::runtime_error("No animation clips in '" + path + "'");
		auto model = SkeletalImport::BuildSkinnedModel(scene, path);
		const auto skeleton = model.GetSkeleton().GetSharedSkeleton();

		eastl::unordered_set<eastl::string_view> names;
		eastl::vector<AnimationClip> clips;
		clips.reserve(scene.mNumAnimations);
		for (unsigned index = 0; index < scene.mNumAnimations; ++index)
		{
			const auto& source = *scene.mAnimations[index];
			if (!names.insert(source.mName.C_Str()).second)
				throw std::runtime_error("Duplicate animation '" + std::string(source.mName.C_Str()) + "' in '" + path +
				                         "'");
			const auto raw = SkeletalImport::ReadClip(source, *skeleton, path);
			auto animation = ozz::animation::offline::AnimationBuilder{}(raw);
			if (!animation)
				throw std::runtime_error("Cannot build animation '" + std::string(source.mName.C_Str()) + "' in '" +
				                         path + "'");
			clips.emplace_back(std::move(*animation), skeleton, path);
		}
		return ImportedAnimatedModel(std::move(model), std::move(clips));
	}
} // namespace NeneEngine
