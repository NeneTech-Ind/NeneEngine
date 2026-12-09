// AnimatedModelLoader.h

#pragma once

#include "Graphics/Loaders/SkeletonLoader.h"
#include "Graphics/Runtime/AnimationClip.h"

namespace NeneEngine
{

	class ImportedAnimatedModel
	{
	  public:
		ImportedAnimatedModel(ImportedSkeleton skeleton, eastl::vector<AnimationClip> clips)
		    : m_skeleton(std::move(skeleton)), m_clips(std::move(clips))
		{
		}

		[[nodiscard]] const ImportedSkeleton& GetSkeleton() const noexcept { return m_skeleton; }
		[[nodiscard]] const eastl::vector<AnimationClip>& GetClips() const noexcept { return m_clips; }
		[[nodiscard]] const AnimationClip* FindClip(std::string_view name) const noexcept;

	  private:
		ImportedSkeleton m_skeleton;
		eastl::vector<AnimationClip> m_clips;
	};

	[[nodiscard]] ImportedAnimatedModel LoadAnimatedModelFromFile(const std::string& path);

} // namespace NeneEngine
