// EditorSceneSnapshot.h

#pragma once

#include "ECS/Components/AnimationSceneClipsComponent.h"
#include "ECS/Components/CameraComponent.h"
#include "ECS/Components/CameraControllerComponent.h"
#include "ECS/Components/ColliderComponent.h"
#include "ECS/Components/ContactStateComponent.h"
#include "ECS/Components/HierarchyComponent.h"
#include "ECS/Components/MeshRendererComponent.h"
#include "ECS/Components/MovementComponent.h"
#include "ECS/Components/PlayerControllerComponent.h"
#include "ECS/Components/PrimitiveControlComponent.h"
#include "ECS/Components/RigidbodyComponent.h"
#include "ECS/Components/ScriptComponent.h"
#include "ECS/Components/TagComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/Entity.h"

#include <EASTL/tuple.h>
#include <EASTL/utility.h>
#include <EASTL/vector.h>
#include <cstddef>
#include <cstdint>

namespace NeneEngine
{
	namespace ECS
	{
		class World;
	}

	class EditorSceneSnapshot final
	{
	  public:
		void Capture(const ECS::World& world, const eastl::vector<ECS::Entity>& windowCameras);
		void Restore(ECS::World& world);
		void Clear();

	  private:
		template <typename Component> struct ComponentStore
		{
			eastl::vector<eastl::pair<ECS::Entity, Component>> values;
		};

		using ComponentStores =
		    eastl::tuple<ComponentStore<ECS::TagComponent>, ComponentStore<ECS::TransformComponent>,
		                 ComponentStore<ECS::CameraComponent>, ComponentStore<ECS::CameraControllerComponent>,
		                 ComponentStore<ECS::HierarchyComponent>, ComponentStore<ECS::MeshRendererComponent>,
		                 ComponentStore<ECS::ColliderComponent>, ComponentStore<ECS::RigidbodyComponent>,
		                 ComponentStore<ECS::ContactStateComponent>, ComponentStore<ECS::MovementComponent>,
		                 ComponentStore<ECS::PlayerControllerComponent>, ComponentStore<ECS::PrimitiveControlComponent>,
		                 ComponentStore<ECS::ScriptComponent>, ComponentStore<ECS::AnimationSceneClipsComponent>>;

		[[nodiscard]] bool WasCaptured(ECS::Entity entity) const;

		eastl::vector<ECS::Entity> m_entities;
		eastl::vector<ECS::Entity> m_windowCameras;
		ComponentStores m_stores;
		std::uint64_t m_sceneGeneration = 0;
		bool m_hasCapture = false;
	};

} // namespace NeneEngine
