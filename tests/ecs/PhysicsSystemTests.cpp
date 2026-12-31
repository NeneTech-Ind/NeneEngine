// PhysicsSystemTests.cpp

#include "Core/JobSystem.h"
#include "ECS/Components/ColliderComponent.h"
#include "ECS/Components/ContactStateComponent.h"
#include "ECS/Components/HierarchyComponent.h"
#include "ECS/Components/RigidbodyComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/Events/CollisionEvent.h"
#include "ECS/PhysicsSettings.h"
#include "ECS/Systems/PhysicsSystem.h"
#include "ECS/World.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
	using namespace NeneEngine;
	using namespace NeneEngine::ECS;

	constexpr float Step = PhysicsSystem::FixedTimeStep;

	void Require(bool condition, const char* message)
	{
		if (!condition) throw std::runtime_error(message);
	}

	struct Simulation
	{
		JobSystem jobs;
		World world;

		Simulation()
		{
			world.GetRegistry().ctx().emplace<PhysicsSettings>(PhysicsSettings{false});
			world.AddSystem(eastl::make_unique<PhysicsSystem>(jobs));
		}

		Entity AddBall(glm::vec3 position)
		{
			const Entity entity = world.CreateEntity();
			world.AddComponent<TransformComponent>(entity).position = position;
			world.AddComponent<ColliderComponent>(entity).type = ColliderType::Sphere;
			world.AddComponent<RigidbodyComponent>(entity).useGravity = false;
			return entity;
		}
	};

	void CheckFixedStep()
	{
		Simulation simulation;
		auto& world = simulation.world;
		const Entity ball = simulation.AddBall({0, 0, 0});
		auto& body = world.GetRegistry().get<RigidbodyComponent>(ball);
		auto& position = world.GetRegistry().get<TransformComponent>(ball).position;
		body.velocity.x = 6.0f;

		world.Update(-Step);
		world.Update(Step / 2);
		Require(position == glm::vec3(0), "Negative and fractional time must not advance a full step");
		world.Update(Step / 2);
		Require(std::abs(position.x - 6.0f * Step) < 0.001f && position.y == 0,
		        "Two half steps must advance one step without gravity");

		const float start = position.x;
		world.Update(1.0f);
		const float expected = 6.0f * Step * PhysicsSystem::MaxStepsPerFrame;
		Require(std::abs(position.x - start - expected) < 0.01f, "Long frames must respect the step cap");
		const float end = position.x;
		world.Update(0);
		Require(position.x == end, "Excess frame time must not leak into the next update");
	}

	void CheckAccelerationAndHierarchy()
	{
		Simulation simulation;
		auto& world = simulation.world;
		auto& registry = world.GetRegistry();
		const Entity light = simulation.AddBall({0, 0, 0});
		const Entity heavy = simulation.AddBall({0, 5, 0});
		registry.get<RigidbodyComponent>(heavy).mass = 4;
		for (Entity entity : {light, heavy}) registry.get<RigidbodyComponent>(entity).acceleration.x = 12.0f;
		world.Update(Step);
		for (Entity entity : {light, heavy})
			Require(std::abs(registry.get<RigidbodyComponent>(entity).velocity.x - 12.0f * Step) < 0.001f,
			        "Constant acceleration must be independent of mass");

		world.AddComponent<HierarchyComponent>(heavy).parent = light;
		const auto position = registry.get<TransformComponent>(heavy).position;
		world.Update(Step);
		Require(registry.ctx().get<PhysicsStats>().bodyCount == 1 &&
		            !world.HasComponent<ContactStateComponent>(heavy) &&
		            registry.get<TransformComponent>(heavy).position == position,
		        "Parented colliders must leave simulation and retain their local transform");
		world.RemoveComponent<HierarchyComponent>(heavy);
		world.Update(Step);
		Require(registry.ctx().get<PhysicsStats>().bodyCount == 2 &&
		            registry.get<TransformComponent>(heavy).position.x > position.x,
		        "Detached bodies must resume simulation");
	}

	void CheckSceneReplacement()
	{
		Simulation simulation;
		auto& world = simulation.world;
		simulation.AddBall({0, 0, 0});
		world.Update(Step);
		world.Update(Step / 2);

		World replacement;
		replacement.GetRegistry().ctx().emplace<PhysicsSettings>(PhysicsSettings{false});
		const Entity body = replacement.CreateEntity();
		replacement.AddComponent<TransformComponent>(body).position.x = 10;
		replacement.AddComponent<ColliderComponent>(body);
		replacement.AddComponent<RigidbodyComponent>(body).velocity.x = 6;
		replacement.AddComponent<ContactStateComponent>(body) = {1, true};
		world.SwapSceneRegistry(replacement);
		Require(!world.HasComponent<ContactStateComponent>(body), "Scene replacement must discard stale contacts");
		world.Update(Step / 2);
		const auto& position = world.GetRegistry().get<TransformComponent>(body).position;
		Require(position.x == 10, "A new scene must not inherit fractional time from the old scene");
		world.Update(Step / 2);
		Require(position.x > 10 && world.GetRegistry().ctx().get<PhysicsStats>().bodyCount == 1,
		        "Simulation must restart with only the replacement scene's bodies");
	}

	void CheckContacts()
	{
		Simulation simulation;
		auto& world = simulation.world;
		auto& registry = world.GetRegistry();
		const Entity floor = world.CreateEntity();
		world.AddComponent<TransformComponent>(floor).position.y = -0.5f;
		world.AddComponent<ColliderComponent>(floor).halfExtents = {5, 0.5f, 5};
		const Entity ball = simulation.AddBall({0, 2, 0});
		registry.get<RigidbodyComponent>(ball).useGravity = true;
		int collisions = 0;
		world.GetEventBus().Subscribe<CollisionEvent>(
		    [&](const CollisionEvent& event)
		    {
			    const bool ballFirst = event.entityA == ball && event.entityB == floor;
			    const bool floorFirst = event.entityA == floor && event.entityB == ball;
			    Require((ballFirst && event.normal.y < -0.9f) || (floorFirst && event.normal.y > 0.9f),
			            "Collision normal must point from the first entity to the second");
			    ++collisions;
		    });

		for (int i = 0; i < 120; ++i) world.Update(Step);
		Require(collisions == 1, "Resting contact must publish a single collision");
		const auto& state = registry.get<ContactStateComponent>(ball);
		Require(state.contactCount == 1 && state.isGrounded && !registry.get<ContactStateComponent>(floor).isGrounded,
		        "Only the ball must be grounded");
		Require(std::abs(registry.get<TransformComponent>(ball).position.y - 0.5f) < 0.03f,
		        "Sphere must settle one radius above the floor");

		world.DestroyEntity(floor);
		for (int i = 0; i < 10; ++i) world.Update(Step);
		const auto& released = registry.get<ContactStateComponent>(ball);
		Require(!released.isGrounded && released.contactCount == 0 && registry.ctx().get<PhysicsStats>().bodyCount == 1,
		        "Removing the floor must clear contacts and remove its physics body");
	}
} // namespace

int main()
{
	try
	{
		CheckFixedStep();
		CheckAccelerationAndHierarchy();
		CheckSceneReplacement();
		CheckContacts();
		return 0;
	}
	catch (const std::exception& exception)
	{
		std::cerr << exception.what() << '\n';
		return 1;
	}
}
