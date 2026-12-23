#pragma once

#include "ECS/Systems/ISystem.h"

#include <cstddef>

namespace NeneEngine::ECS
{
	class SocketAttachmentSystem final : public ISystem
	{
	  public:
		[[nodiscard]] static bool SetActiveSocket(World& world, Entity item, std::size_t index);
		void Update(World& world, float deltaTime) override;
		void OnPlayStarted(World& world) override;
		void OnPlayStopping(World& world) override;
		void OnSceneRestored(World& world) override;
	};
}
