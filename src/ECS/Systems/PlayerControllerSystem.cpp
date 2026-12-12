// PlayerControllerSystem.cpp

#include "ECS/Systems/PlayerControllerSystem.h"

#include "Core/NeneLogger.h"
#include "ECS/Components/AnimationPlaybackComponent.h"
#include "ECS/Components/AnimationSceneClipsComponent.h"
#include "ECS/Components/ContactStateComponent.h"
#include "ECS/Components/PlayerControllerComponent.h"
#include "ECS/Components/RigidbodyComponent.h"
#include "ECS/World.h"
#include "Input/IInputHandler.h"
#include "Input/InputActions.h"

#include <glm/geometric.hpp>

namespace NeneEngine::ECS
{

	void PlayerControllerSystem::Update(World& world, float /*deltaTime*/)
	{
		glm::vec3 direction{0.0f};
		if (m_input.IsActionActive(InputActions::PlayerMoveForward)) direction.z -= 1.0f;
		if (m_input.IsActionActive(InputActions::PlayerMoveBackward)) direction.z += 1.0f;
		if (m_input.IsActionActive(InputActions::PlayerMoveLeft)) direction.x -= 1.0f;
		if (m_input.IsActionActive(InputActions::PlayerMoveRight)) direction.x += 1.0f;
		if (glm::dot(direction, direction) > 0.0f) direction = glm::normalize(direction);

		const bool jumpPressed = m_input.IsActionPressed(InputActions::PlayerJump);
		const bool actionPressed = m_input.IsActionPressed(InputActions::PlayerAction);
		const bool toggleTransition = m_input.IsActionPressed(InputActions::AnimationToggleMovementTransition);
		const bool slowPlayback = m_input.IsActionPressed(InputActions::AnimationSlowPlayback);
		const bool fastPlayback = m_input.IsActionPressed(InputActions::AnimationFastPlayback);

		auto view = world.GetRegistry().view<const PlayerControllerComponent, RigidbodyComponent>();
		for (auto [entity, controller, rigidbody] : view.each())
		{
			// Horizontal velocity is fully player-driven; vertical velocity stays under gravity's control.
			rigidbody.velocity.x = direction.x * controller.moveSpeed;
			rigidbody.velocity.z = direction.z * controller.moveSpeed;

			if (auto* playback = world.GetComponent<AnimationPlaybackComponent>(entity))
			{
				playback->SetMoving(rigidbody.velocity.x != 0.0f || rigidbody.velocity.z != 0.0f);
				if (actionPressed) playback->RequestAction();
				if (const auto* clips = world.GetComponent<AnimationSceneClipsComponent>(entity);
				    clips && clips->liveControls)
				{
					if (toggleTransition)
					{
						const bool enabled = playback->ToggleMovementTransition();
						NENE_LOG_INFO("Animation movement transition: {}", enabled ? "enabled" : "disabled");
					}
					if (slowPlayback || fastPlayback)
					{
						const double speed = fastPlayback ? 2.0 : 0.5;
						if (playback->player.SetSpeed(speed)) NENE_LOG_INFO("Animation playback speed: {}x", speed);
					}
				}
			}

			const auto* contactState = world.GetComponent<ContactStateComponent>(entity);
			if (jumpPressed && contactState != nullptr && contactState->isGrounded)
				rigidbody.velocity.y = controller.jumpSpeed;
		}
	}

} // namespace NeneEngine::ECS
