#include "Scripting/Bindings/ScriptEntity.h"

#include "ECS/Components/ContactStateComponent.h"
#include "ECS/Components/RigidbodyComponent.h"
#include "ECS/Components/TagComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/World.h"

#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <stdexcept>

namespace NeneEngine
{
	struct ScriptEntityLifetime {};

	namespace
	{
		struct ScriptEntityIdentity
		{
			eastl::shared_ptr<const ScriptEntityLifetime> lifetime = eastl::make_shared<ScriptEntityLifetime>();
		};

		ECS::TransformComponent& RequireTransform(ECS::World& world, ECS::Entity entity)
		{
			auto* transform = world.GetComponent<ECS::TransformComponent>(entity);
			if (!transform) throw std::runtime_error("Entity has no TransformComponent");
			return *transform;
		}

		void ValidateVector(const glm::vec3& value)
		{
			if (!std::isfinite(value.x) || !std::isfinite(value.y) || !std::isfinite(value.z))
				throw std::invalid_argument("Entity vector values must be finite");
		}
	}

	ScriptEntity::ScriptEntity(ECS::World& world, ECS::Entity entity)
	    : m_lifetime(world.GetLifetime()), m_entity(entity)
	{
		if (const auto lifetime = m_lifetime.lock()) m_sceneGeneration = lifetime->sceneGeneration;
		auto& registry = world.GetRegistry();
		if (registry.valid(entity))
			m_entityLifetime = registry.get_or_emplace<ScriptEntityIdentity>(entity).lifetime;
	}

	ECS::World* ScriptEntity::GetLiveWorld() const
	{
		const auto lifetime = m_lifetime.lock();
		if (!lifetime || lifetime->sceneGeneration != m_sceneGeneration || m_entityLifetime.expired()) return nullptr;
		return lifetime->world;
	}

	bool ScriptEntity::IsValid() const
	{
		const auto* world = GetLiveWorld();
		return world && world->GetRegistry().valid(m_entity);
	}

	ECS::World& ScriptEntity::GetWorld() const
	{
		auto* world = GetLiveWorld();
		if (!world || !world->GetRegistry().valid(m_entity)) throw std::runtime_error("Entity is no longer valid");
		return *world;
	}

	ECS::Entity ScriptEntity::GetId() const
	{
		(void)GetWorld();
		return m_entity;
	}

	std::string ScriptEntity::GetName() const
	{
		const auto* tag = GetWorld().GetComponent<ECS::TagComponent>(m_entity);
		return tag ? tag->name : std::string{};
	}

	glm::vec3 ScriptEntity::GetPosition() const
	{
		return RequireTransform(GetWorld(), m_entity).position;
	}

	void ScriptEntity::SetPosition(const glm::vec3& position) const
	{
		auto& world = GetWorld();
		auto& transform = RequireTransform(world, m_entity);
		ValidateVector(position);
		const bool changed = transform.position != position;
		transform.position = position;
		if (changed) world.GetRegistry().patch<ECS::TransformComponent>(m_entity);
	}

	glm::vec3 ScriptEntity::GetRotation() const
	{
		return glm::degrees(glm::eulerAngles(RequireTransform(GetWorld(), m_entity).rotation));
	}

	void ScriptEntity::SetRotation(const glm::vec3& degrees) const
	{
		auto& world = GetWorld();
		auto& transform = RequireTransform(world, m_entity);
		ValidateVector(degrees);
		const glm::quat rotation(glm::radians(degrees));
		const bool changed = transform.rotation != rotation;
		transform.rotation = rotation;
		if (changed) world.GetRegistry().patch<ECS::TransformComponent>(m_entity);
	}

	glm::vec3 ScriptEntity::GetVelocity() const
	{
		const auto* rigidbody = GetWorld().GetComponent<ECS::RigidbodyComponent>(m_entity);
		return rigidbody ? rigidbody->velocity : glm::vec3(0.0f);
	}

	void ScriptEntity::SetVelocity(const glm::vec3& velocity) const
	{
		auto* rigidbody = GetWorld().GetComponent<ECS::RigidbodyComponent>(m_entity);
		if (!rigidbody) throw std::runtime_error("Entity has no RigidbodyComponent");
		ValidateVector(velocity);
		rigidbody->velocity = velocity;
	}

	bool ScriptEntity::IsGrounded() const
	{
		auto& world = GetWorld();
		if (!world.HasComponent<ECS::RigidbodyComponent>(m_entity)) return false;
		const auto* contact = world.GetComponent<ECS::ContactStateComponent>(m_entity);
		return contact && contact->isGrounded;
	}

}
