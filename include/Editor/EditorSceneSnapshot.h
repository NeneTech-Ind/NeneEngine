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

	template <template <typename...> class Tuple, template <typename> class Store>
	using EditorSceneComponents =
	    Tuple<Store<ECS::TagComponent>, Store<ECS::TransformComponent>, Store<ECS::CameraComponent>,
	          Store<ECS::CameraControllerComponent>, Store<ECS::HierarchyComponent>, Store<ECS::MeshRendererComponent>,
	          Store<ECS::ColliderComponent>, Store<ECS::RigidbodyComponent>, Store<ECS::ContactStateComponent>,
	          Store<ECS::MovementComponent>, Store<ECS::PlayerControllerComponent>, Store<ECS::PrimitiveControlComponent>,
	          Store<ECS::ScriptComponent>, Store<ECS::AnimationSceneClipsComponent>>;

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

		using ComponentStores = EditorSceneComponents<eastl::tuple, ComponentStore>;

		[[nodiscard]] bool WasCaptured(ECS::Entity entity) const;

		eastl::vector<ECS::Entity> m_entities;
		eastl::vector<ECS::Entity> m_windowCameras;
		ComponentStores m_stores;
		std::uint64_t m_sceneGeneration = 0;
		bool m_hasCapture = false;
	};

} // namespace NeneEngine
