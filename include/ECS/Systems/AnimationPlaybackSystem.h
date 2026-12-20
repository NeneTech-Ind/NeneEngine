// AnimationPlaybackSystem.h

#pragma once

#include "ECS/Systems/ISystem.h"

#include <cstdint>

namespace NeneEngine::ECS
{

	struct AnimationPlaybackStats
	{
		std::uint32_t activeInstanceCount = 0;
		float updateMs = 0.0f;
	};

	class AnimationPlaybackSystem final : public ISystem
	{
	  public:
		// Called on the main thread between world updates, including while Play is paused.
		[[nodiscard]] static bool ReloadStateMachine(World& world, Entity entity);
		void Update(World& world, float deltaTime) override;
		void OnPlayStarted(World& world) override;
		void OnPlayStopping(World& world) override;
		void OnSceneRestored(World& world) override;

	  private:
		static void ResetPlayback(World& world);
	};

} // namespace NeneEngine::ECS
