// AnimationPlaybackSystem.h

#pragma once

#include "ECS/Systems/ISystem.h"

namespace NeneEngine::ECS
{

	class AnimationPlaybackSystem final : public ISystem
	{
	  public:
		void Update(World& world, float deltaTime) override;
		void OnPlayStarted(World& world) override;
		void OnPlayStopping(World& world) override;
		void OnSceneRestored(World& world) override;

	  private:
		static void ResetPlayback(World& world);
	};

} // namespace NeneEngine::ECS
