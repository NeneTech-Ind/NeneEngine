// AnimationPlaybackSystem.h

#pragma once

#include "ECS/Systems/ISystem.h"

namespace NeneEngine::ECS
{

	class AnimationPlaybackSystem final : public ISystem
	{
	  public:
		void Update(World& world, float deltaTime) override;
		void OnPlayStopping(World& world) override;
	};

} // namespace NeneEngine::ECS
