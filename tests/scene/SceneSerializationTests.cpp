// SceneSerializationTests.cpp

#include "ECS/Components/CameraComponent.h"
#include "ECS/Components/ColliderComponent.h"
#include "ECS/Components/ContactStateComponent.h"
#include "ECS/Components/HierarchyComponent.h"
#include "ECS/Components/RigidbodyComponent.h"
#include "ECS/Components/ScriptComponent.h"
#include "ECS/Components/TagComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/World.h"
#include "Scene/EntitySerializer.h"
#include "Scene/SceneSerializer.h"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace
{
	using namespace NeneEngine;
	using namespace NeneEngine::ECS;

	void Require(bool condition, const char* message)
	{
		if (!condition) throw std::runtime_error(message);
	}

	void CheckFileRoundTrip()
	{
		World source;
		const Entity camera = source.CreateEntity("Camera");
		source.AddComponent<CameraComponent>(camera).fovDegrees = 75.0f;
		const Entity ball = source.CreateEntity("Ball");
		source.AddComponent<HierarchyComponent>(camera).children.push_back(ball);
		source.AddComponent<HierarchyComponent>(ball).parent = camera;
		source.AddComponent<TransformComponent>(ball).position = {2, 3, 4};
		auto& body = source.AddComponent<RigidbodyComponent>(ball);
		body.mass = 3.5f;
		body.useGravity = false;
		body.freezeRotation = true;
		body.velocity = {1, -2, 3};
		body.acceleration = {0, 4, 0};
		auto& collider = source.AddComponent<ColliderComponent>(ball);
		collider.type = ColliderType::Sphere;
		collider.radius = 1.25f;
		collider.offset = {0, 1, 0};
		source.AddComponent<ContactStateComponent>(ball) = {1, true};
		auto& script = source.AddComponent<ScriptComponent>(ball);
		script.scriptPath = "follow.lua";
		script.fields["target"] = ScriptEntityReference{camera};
		script.fields["speed"] = 2.5f;

		World restored;
		restored.CreateEntity("Discarded");
		restored.CreateEntity("Discarded");
		const Entity existing = restored.CreateEntity("Camera");
		restored.AddComponent<CameraComponent>(existing);
		const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
		const auto path = std::filesystem::temp_directory_path() / ("nene-scene-" + std::to_string(stamp) + ".json");
		SceneSerializer::SaveToFile(source, path);
		SceneSerializer::LoadFromFile(path, restored, true);
		std::filesystem::remove(path);

		const auto& registry = restored.GetRegistry();
		Require(registry.valid(existing) && registry.all_of<CameraComponent, HierarchyComponent>(existing),
		        "Loading must preserve the matching camera handle");
		Require(registry.get<CameraComponent>(existing).fovDegrees == 75.0f, "Saved camera settings must win");
		const auto& children = registry.get<HierarchyComponent>(existing).children;
		Require(children.size() == 1, "Camera must have exactly one child");
		const Entity child = children.front();
		Require(registry.valid(child) && registry.all_of<TagComponent, TransformComponent, HierarchyComponent,
		                                                 ScriptComponent, RigidbodyComponent, ColliderComponent>(child),
		        "Restored child is missing components");
		Require(registry.get<TagComponent>(child).name == "Ball" &&
		            registry.get<HierarchyComponent>(child).parent == existing,
		        "Both directions of the hierarchy must point to restored entities");
		Require(registry.get<TransformComponent>(child).position == glm::vec3(2, 3, 4), "Local position changed");
		const auto& loaded = registry.get<ScriptComponent>(child);
		Require(loaded.scriptPath == script.scriptPath && eastl::get<float>(loaded.fields.at("speed")) == 2.5f &&
		            eastl::get<ScriptEntityReference>(loaded.fields.at("target")).target == existing,
		        "Script fields must reference the preserved camera");
		const auto& rigidbody = registry.get<RigidbodyComponent>(child);
		Require(rigidbody.mass == body.mass && rigidbody.velocity == body.velocity &&
		            rigidbody.acceleration == body.acceleration && !rigidbody.useGravity && rigidbody.freezeRotation,
		        "Rigidbody settings changed");
		const auto& shape = registry.get<ColliderComponent>(child);
		Require(shape.type == ColliderType::Sphere && shape.radius == collider.radius &&
		            shape.offset == collider.offset,
		        "Collider settings changed");
		Require(!registry.any_of<ContactStateComponent>(child), "Contacts must not persist across loads");
	}

	void CheckHierarchyExport()
	{
		World world;
		const Entity outside = world.CreateEntity();
		const Entity root = world.CreateEntity();
		const Entity child = world.CreateEntity();
		world.AddComponent<HierarchyComponent>(root, HierarchyComponent{outside, {child}});
		world.AddComponent<HierarchyComponent>(child).parent = root;
		auto& script = world.AddComponent<ScriptComponent>(root);
		script.scriptPath = "test.lua";
		script.fields["inside"] = ScriptEntityReference{child};
		script.fields["outside"] = ScriptEntityReference{outside};
		const auto hierarchy = SerializeEntityHierarchy(world, root);
		Require(hierarchy.entities.size() == 2, "Hierarchy export must exclude ancestors");
		const auto& components = hierarchy.entities.at(0).at("components");
		Require(components.at("HierarchyComponent").at("parent").is_null(),
		        "Exported root must be detached from its original parent");
		const auto& fields = components.at("ScriptComponent").at("fields");
		Require(fields.at("outside").at("value").is_null(), "External script reference must be cleared");
		const auto id = fields.at("inside").at("value").get<uint32_t>();
		Require(hierarchy.entitiesById.at(id) == child, "Internal reference must use a hierarchy-local ID");
	}

	void CheckRejectedScenes()
	{
		World world;
		const Entity original = world.CreateEntity("Original");
		world.AddComponent<TransformComponent>(original).position.x = 7.0f;
		const auto before = SceneSerializer::Serialize(world);
		auto reject = [&](const nlohmann::json& scene)
		{
			try
			{
				SceneSerializer::Deserialize(scene, world);
			}
			catch (const std::runtime_error&)
			{
				Require(world.GetRegistry().valid(original) && SceneSerializer::Serialize(world) == before,
				        "Failed load modified the active world");
				return;
			}
			throw std::runtime_error("Invalid scene accepted: " + scene.dump());
		};

		auto invalid = before;
		invalid["version"] = SceneSerializer::CurrentVersion + 1;
		reject(invalid);
		invalid = before;
		invalid["entities"].push_back(before.at("entities").at(0));
		reject(invalid);
		invalid = before;
		invalid["entities"][0]["components"]["HierarchyComponent"] = {{"parent", 1234}};
		reject(invalid);
		invalid = before;
		invalid["entities"][0]["components"]["ColliderComponent"] = {{"type", "Unknown"}};
		reject(invalid);
	}
} // namespace

int main()
{
	try
	{
		CheckFileRoundTrip();
		CheckHierarchyExport();
		CheckRejectedScenes();
		return 0;
	}
	catch (const std::exception& exception)
	{
		std::cerr << exception.what() << '\n';
		return 1;
	}
}
