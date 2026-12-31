// EditorAssetActions.cpp

#include "Editor/EditorAssetActions.h"

#include "Core/NeneLogger.h"
#include "Core/PathResolver.h"
#include "Core/ResourceManager.h"
#include "ECS/Components/HierarchyComponent.h"
#include "ECS/Components/MeshRendererComponent.h"
#include "ECS/Components/ScriptComponent.h"
#include "ECS/Components/TagComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/World.h"
#include "Editor/Commands/CreatePrefabCommand.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorHistory.h"
#include "Graphics/Loaders/MeshLoader.h"
#include "Scene/Instantiation/ModelInstanceConfig.h"
#include "Scene/Prefab/PrefabLibrary.h"

#include <EASTL/vector.h>
#include <stdexcept>

namespace NeneEngine
{
	namespace
	{
		struct CreatedEntity
		{
			ECS::Entity entity;
			ECS::TagComponent tag;
			ECS::TransformComponent transform;
			ECS::MeshRendererComponent mesh;
			ECS::HierarchyComponent hierarchy;
			bool hasMesh = true;
		};

		class CreateAssetCommand final : public IEditorCommand
		{
		  public:
			explicit CreateAssetCommand(eastl::shared_ptr<eastl::vector<CreatedEntity>> entities)
			    : m_entities(std::move(entities))
			{
			}
			const char* GetName() const override { return "Create Asset"; }
			void Execute(ECS::World& world) override
			{
				for (const auto& entry : *m_entities)
				{
					if (!world.GetRegistry().valid(entry.entity))
					{
						const auto recreated = world.GetRegistry().create(entry.entity);
						if (recreated != entry.entity)
						{
							world.GetRegistry().destroy(recreated);
							return;
						}
					}
					world.GetRegistry().emplace_or_replace<ECS::TagComponent>(entry.entity, entry.tag);
					world.GetRegistry().emplace_or_replace<ECS::TransformComponent>(entry.entity, entry.transform);
					world.GetRegistry().emplace_or_replace<ECS::HierarchyComponent>(entry.entity, entry.hierarchy);
					if (entry.hasMesh)
						world.GetRegistry().emplace_or_replace<ECS::MeshRendererComponent>(entry.entity, entry.mesh);
				}
			}
			void Undo(ECS::World& world) override
			{
				for (auto it = m_entities->rbegin(); it != m_entities->rend(); ++it)
					if (world.GetRegistry().valid(it->entity)) world.DestroyEntity(it->entity);
			}

		  private:
			eastl::shared_ptr<eastl::vector<CreatedEntity>> m_entities;
		};
	} // namespace

	std::string SetMaterialAsset(EditorContext& context, ECS::Entity entity, const std::string& path, bool texture)
	{
		if (!context.CanEdit() || !context.renderer) return {};
		auto* material = context.world.GetComponent<ECS::MeshRendererComponent>(entity);
		if (material == nullptr) return {};
		if (!path.empty())
		{
			if (texture)
				context.assetResolver.Texture(path, *context.renderer);
			else
				context.assetResolver.Shader(path, *context.renderer);
			const auto state = texture ? context.assetResolver.GetTextureState(path, *context.renderer)
			                           : context.assetResolver.GetShaderState(path, *context.renderer);
			if (state == ResourceLoadState::Failed)
				return texture ? "Could not load texture" : "Could not compile shader";
		}
		const auto before = *material;
		(texture ? material->texturePath : material->shaderPath) = path;
		if (texture && !path.empty() && material->shaderPath.empty())
			material->shaderPath = kTexturedMeshShaderPath;
		const bool usedMeshPrimitive = !before.texturePath.empty() || !before.shaderPath.empty();
		const bool usesMeshPrimitive = !material->texturePath.empty() || !material->shaderPath.empty();
		if (material->meshPath.empty() && usedMeshPrimitive != usesMeshPrimitive)
			context.world.GetRegistry().patch<ECS::MeshRendererComponent>(entity);
		context.history.RecordComponentChange("Edit Material", entity, before, *material);
		return {};
	}

	bool CanCreatePrefabFromEntity(const EditorContext& context, ECS::Entity entity, std::uint64_t sceneGeneration)
	{
		return context.CanEdit() && context.prefabs != nullptr && sceneGeneration == context.sceneGeneration &&
		       context.world.GetRegistry().valid(entity);
	}

	std::string CreatePrefabFromEntity(EditorContext& context, ECS::Entity entity, std::uint64_t sceneGeneration,
	                                   const std::string& name)
	{
		if (!CanCreatePrefabFromEntity(context, entity, sceneGeneration))
			return "The entity is no longer available for prefab creation";

		const auto first = name.find_first_not_of(" \t");
		if (first == std::string::npos) return "Enter a prefab name";

		try
		{
			const auto trimmedName = name.substr(first, name.find_last_not_of(" \t") - first + 1);
			const auto path = context.prefabs->CreateFromEntity(trimmedName, entity);
			context.assets.Refresh();
			context.SetStatus(EditorStatusKind::Success, "Created prefab: " + trimmedName,
			                  GenericPathToUtf8("assets/prefabs" / path));
			return {};
		}
		catch (const std::exception& exception)
		{
			return exception.what();
		}
	}

	void SaveScriptFieldsToPrefab(EditorContext& context, ECS::Entity entity, const std::string& name,
	                              const ScriptFieldSchema& schema)
	{
		if (!context.CanEdit() || !context.prefabs) throw std::runtime_error("Prefab editing is unavailable");

		const auto* script = context.world.GetComponent<ECS::ScriptComponent>(entity);
		if (script == nullptr) throw std::runtime_error("The entity has no script fields to save");

		ECS::ScriptComponent saved{script->scriptPath, {}};
		for (const auto& field : schema)
		{
			const auto override = script->fields.find(field.name);
			const auto& value = override == script->fields.end() ? field.defaultValue : override->second;
			if (!IsValidScriptFieldValue(field, value))
				throw std::runtime_error("Invalid script field: " + field.name);
			saved.fields.emplace(field.name, value);
		}
		context.prefabs->SaveScriptFields(name, saved);
		context.SetStatus(EditorStatusKind::Success, "Script fields saved to " + name);
	}

	bool CreateScenePrefab(EditorContext& context, const std::string& path, const glm::vec3& position)
	{
		if (!context.CanEdit() || !context.prefabs) return false;
		auto root = ECS::NullEntity;
		try
		{
			const auto assetPath = PathFromUtf8(path);
			const auto name = GenericPathToUtf8(assetPath.lexically_relative("assets/prefabs"));
			root = context.prefabs->Instantiate(name, position);
			auto command = eastl::make_unique<CreatePrefabCommand>(context.world, root);
			context.history.Record(std::move(command));
			context.selection.Select(root);
			context.SetStatus(EditorStatusKind::Success, "Created prefab: " + GenericPathToUtf8(assetPath.filename()));
			return true;
		}
		catch (const std::exception& exception)
		{
			if (context.world.GetRegistry().valid(root)) context.world.DestroyEntity(root);
			NENE_LOG_ERROR("Prefab spawn failed: {}", exception.what());
			context.SetStatus(EditorStatusKind::Danger, exception.what());
			return false;
		}
	}

	bool CreateSceneAsset(EditorContext& context, const std::string& path, bool isTexture, const glm::vec3& position)
	{
		if (!context.CanEdit() || !context.renderer || !context.resourceLoads) return false;
		const auto name = GenericPathToUtf8(PathFromUtf8(path).stem());
		const auto root = context.world.CreateEntity(name);
		auto created = eastl::make_shared<eastl::vector<CreatedEntity>>();
		CreatedEntity rootEntry{root, ECS::TagComponent(name), {}, {}, {}, true};
		rootEntry.transform.position = position;
		rootEntry.mesh.meshPath = isTexture ? "@quad" : "@cube";
		if (isTexture)
		{
			rootEntry.mesh.texturePath = path;
			rootEntry.mesh.shaderPath = kTexturedMeshShaderPath;
		}
		created->push_back(rootEntry);
		context.history.Execute(eastl::make_unique<CreateAssetCommand>(created), context.world);
		context.selection.Select(root);
		if (isTexture)
		{
			context.assetResolver.Texture(path, *context.renderer);
			context.SetStatus(EditorStatusKind::Muted, "Texture added");
			return true;
		}

		const auto generation = context.sceneGeneration;
		context.SetStatus(EditorStatusKind::Muted, "Loading model...");
		const auto fail = [&context, generation, root](const std::string& error)
		{
			if (context.sceneGeneration != generation) return;
			if (auto* mesh = context.world.GetComponent<ECS::MeshRendererComponent>(root))
				mesh->tint = {1.0f, 0.2f, 0.2f, 1.0f};
			context.SetStatus(EditorStatusKind::Danger, error);
		};
		const bool accepted = context.resourceLoads->Request(
		    path,
		    [&context, generation, root, created, path]() -> ResourceLoadQueue::Completion
		    {
			    const auto resolved = ResolveAssetPath(path);
			    const auto resource = ResourceManager::GetInstance().Load<ImportedModel>(
			        GenericPathToUtf8(resolved.lexically_normal()));
			    if (!resource) throw std::runtime_error("Could not load model: " + path);
			    const auto config = LoadModelInstanceConfig(resolved.parent_path() / "model.instance.json");
			    return [&context, generation, root, created, path, resolved, resource, config]()
			    {
				    if (context.sceneGeneration != generation) return;
				    auto apply = [&context, generation, root, created, path, resolved, resource, config]()
				    {
					    if (context.sceneGeneration != generation) return;
					    auto rootEntry = created->front();
					    rootEntry.hasMesh = false;
					    eastl::vector<CreatedEntity> entries{rootEntry};
					    const auto& parts = resource->GetData().parts;
					    const bool exists = context.world.GetRegistry().valid(root);
					    if (!exists) CreateAssetCommand(created).Execute(context.world);
					    if (!context.world.GetRegistry().valid(root)) return;
					    for (size_t index = 0; index < parts.size(); ++index)
					    {
						    const auto child = context.world.CreateEntity(parts[index].name);
						    CreatedEntity entry{child, ECS::TagComponent(parts[index].name), {}, {}, {}, true};
						    entry.hierarchy.parent = root;
						    entry.transform.scale = config.scale;
						    entry.mesh.meshPath = path;
						    entry.mesh.meshPart = static_cast<int>(index);
						    entry.mesh.texturePath = PortableAssetPath(parts[index].diffuseTexturePath);
						    entry.mesh.shaderPath = kTexturedMeshShaderPath;
						    if (const auto* part = FindPartOverride(config, parts[index].name))
						    {
							    entry.transform.position = part->positionOffset;
							    entry.transform.scale *= part->scaleMultiplier;
							    entry.transform.rotation = glm::quat(glm::radians(part->rotationOffsetDegrees));
							    entry.mesh.visible = part->visible;
							    if (!part->textureOverride.empty())
								    entry.mesh.texturePath =
								        PortableAssetPath(resolved.parent_path() / part->textureOverride);
						    }
						    entries.front().hierarchy.children.push_back(child);
						    entries.push_back(std::move(entry));
					    }
					    *created = std::move(entries);
					    if (exists)
					    {
						    if (!context.history.IsDirty()) context.history.InvalidateSavedState();
						    const auto transform = *context.world.GetComponent<ECS::TransformComponent>(root);
						    const auto tag = *context.world.GetComponent<ECS::TagComponent>(root);
						    CreateAssetCommand(created).Execute(context.world);
						    context.world.GetRegistry().remove<ECS::MeshRendererComponent>(root);
						    context.world.GetRegistry().patch<ECS::TransformComponent>(
						        root, [&transform](ECS::TransformComponent& current) { current = transform; });
						    *context.world.GetComponent<ECS::TagComponent>(root) = tag;
							    context.SetStatus(EditorStatusKind::Success,
							                      "Created: " + GenericPathToUtf8(resolved.filename()));
					    }
					    else
						    CreateAssetCommand(created).Undo(context.world);
				    };
				    if (context.mode == EditorMode::Edit)
					    apply();
				    else
					    context.pendingAssets.push_back(std::move(apply));
			    };
		    },
		    fail);
		if (!accepted) fail("Resource loader is stopping");
		return accepted;
	}
} // namespace NeneEngine
