// AnimatedModelLoader.h

#pragma once

#include "Graphics/Loaders/SkinnedModelLoader.h"
#include "Graphics/Runtime/AnimationClip.h"

namespace NeneEngine
{

	class ImportedAnimatedModel
	{
	  public:
		ImportedAnimatedModel(ImportedSkinnedModel model, eastl::vector<AnimationClip> clips)
		    : m_model(std::move(model)), m_clips(std::move(clips))
		{
		}

		[[nodiscard]] const ImportedSkeleton& GetSkeleton() const noexcept { return m_model.GetSkeleton(); }
		[[nodiscard]] const ImportedSkinnedModel& GetSkinnedModel() const noexcept { return m_model; }
		[[nodiscard]] const eastl::vector<AnimationClip>& GetClips() const noexcept { return m_clips; }
		[[nodiscard]] const AnimationClip* FindClip(std::string_view name) const noexcept;

	  private:
		ImportedSkinnedModel m_model;
		eastl::vector<AnimationClip> m_clips;
	};

	[[nodiscard]] ImportedAnimatedModel LoadAnimatedModelFromFile(const std::string& path);

} // namespace NeneEngine
