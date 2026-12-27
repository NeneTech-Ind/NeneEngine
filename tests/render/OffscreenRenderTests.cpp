#include "Graphics/Loaders/SkinnedModelLoader.h"

#include <ozz/animation/offline/raw_skeleton.h>
#include <ozz/animation/offline/skeleton_builder.h>

#include "Core/JobSystem.h"
#include "Core/NeneLogger.h"
#include "Core/PathResolver.h"
#include "Core/ResourceLoadQueue.h"
#include "Core/ResourceManager.h"
#include "ECS/Components/CameraComponent.h"
#include "ECS/Components/ColliderComponent.h"
#include "ECS/Components/ContactStateComponent.h"
#include "ECS/Components/HierarchyComponent.h"
#include "ECS/Components/MeshRendererComponent.h"
#include "ECS/Components/RigidbodyComponent.h"
#include "ECS/Components/SkinnedMeshComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/DebugDrawSettings.h"
#include "ECS/OcclusionBuffer.h"
#include "ECS/Systems/RenderSystem.h"
#include "ECS/Systems/Rendering/RenderMaterialResolver.h"
#include "ECS/VisibilityRegistry.h"
#include "ECS/World.h"
#include "Graphics/Backend/DiligentDX12Adapter.h"
#include "Graphics/Backend/DiligentDX12DrawPreparation.h"
#include "Graphics/Backend/DiligentDX12FrameSkinPalettes.h"
#include "Graphics/Backend/DiligentDX12SharedDevice.h"
#include "Graphics/Loaders/ResourceLoaderRegistration.h"
#include "Graphics/Loaders/ShaderLoader.h"
#include "Scene/SceneSerializer.h"
#include "../TestRenderAdapter.h"
#include "../../src/Graphics/Backend/DiligentDX12PipelineFactory.h"

#include <stb_image.h>
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <limits>
#include <memory>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace
{
	using namespace NeneEngine;
	namespace fs = std::filesystem;
	using Json = nlohmann::json;

	void Require(bool condition, const std::string& message)
	{
		if (!condition) throw std::runtime_error(message);
	}

	void CheckOcclusion()
	{
		const auto projection = glm::perspectiveRH_ZO(glm::radians(60.0f), 1.0f, 0.1f, 100.0f);
		const auto occluder = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, -3.0f));
		const ECS::WorldAabb behind{{-0.1f, -0.1f, -6.0f}, {0.1f, 0.1f, -5.0f}};
		const ECS::WorldAabb inFront{{-0.1f, -0.1f, -2.0f}, {0.1f, 0.1f, -1.5f}};
		const ECS::WorldAabb beside{{1.8f, -0.1f, -6.0f}, {2.0f, 0.1f, -5.0f}};
		ECS::OcclusionBuffer buffer;
		buffer.Clear();
		buffer.AddOccluder(projection * occluder);
		Require(buffer.BuildHierarchy(), "Projected cube must cover occlusion tiles");
		Require(buffer.IsOccluded(projection, behind), "Bounds behind the cube must be occluded");
		Require(!buffer.IsOccluded(projection, inFront), "Bounds in front of the cube must remain visible");
		Require(!buffer.IsOccluded(projection, beside), "Bounds beside the cube must remain visible");
	}

	struct Options
	{
		fs::path scene = fs::path(NENE_RENDER_FIXTURE_DIR) / "scene.json";
		fs::path reference = fs::path(NENE_RENDER_FIXTURE_DIR) / "reference.png";
		fs::path output = NENE_RENDER_OUTPUT_DIR;
		bool writeReference = false;
		bool comparatorChecks = false;
		bool hardware = false;
	};

	Options ParseOptions(int argc, char** argv)
	{
		Options options;
		for (int index = 1; index < argc; ++index)
		{
			const std::string argument = argv[index];
			if (argument == "--write-reference")
				options.writeReference = true;
			else if (argument == "--check-comparator")
				options.comparatorChecks = true;
			else if (argument == "--hardware")
				options.hardware = true;
			else
			{
				Require(index + 1 < argc, "Missing value for " + argument);
				const fs::path value = argv[++index];
				if (argument == "--scene")
					options.scene = value;
				else if (argument == "--reference")
					options.reference = value;
				else if (argument == "--output-dir")
					options.output = value;
				else
					throw std::runtime_error("Unknown argument: " + argument);
			}
		}
		return options;
	}

	void WriteJson(const fs::path& path, const Json& value)
	{
		std::ofstream file(path);
		file << value.dump(2) << '\n';
		Require(static_cast<bool>(file), "Could not write " + GenericPathToUtf8(path));
	}

	bool SameFile(const fs::path& lhs, const fs::path& rhs)
	{
		const auto left = fs::absolute(lhs).lexically_normal();
		const auto right = fs::absolute(rhs).lexically_normal();
		// Artifact files need not exist yet; equivalent's error-code overload handles that case.
		std::error_code error;
		return _wcsicmp(left.c_str(), right.c_str()) == 0 || fs::equivalent(left, right, error);
	}

	void WritePng(const fs::path& path, const RenderTargetImage& image)
	{
		Require(stbi_write_png(path.string().c_str(), static_cast<int>(image.width), static_cast<int>(image.height), 4,
		                       image.pixels.data(), static_cast<int>(image.width * 4)) != 0,
		        "Could not write PNG: " + path.string());
	}

	RenderTargetImage ReadPng(const fs::path& path)
	{
		int width = 0, height = 0, channels = 0;
		std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
		    stbi_load(path.string().c_str(), &width, &height, &channels, 4), &stbi_image_free);
		Require(pixels != nullptr, "Could not read reference PNG: " + path.string());
		Require(width > 0 && height > 0, "Reference PNG has invalid dimensions");
		RenderTargetImage image{static_cast<uint32_t>(width), static_cast<uint32_t>(height)};
		image.pixels.assign(pixels.get(), pixels.get() + static_cast<size_t>(width) * height * 4);
		return image;
	}

	struct Comparison
	{
		size_t badPixels = 0;
		unsigned maxDifference = 0;
		double badPixelRatio = 0;
		double meanAbsoluteError = 0;
		bool passed = false;
		RenderTargetImage difference;
	};

	Comparison Compare(const RenderTargetImage& actual, const RenderTargetImage& reference, int channelTolerance,
	                   double allowedBadRatio)
	{
		Require(channelTolerance >= 0 && channelTolerance <= 255 && std::isfinite(allowedBadRatio) &&
		            allowedBadRatio >= 0 && allowedBadRatio <= 1,
		        "Invalid image comparison thresholds");
		Require(actual.width > 0 && actual.height > 0 && actual.width == reference.width &&
		            actual.height == reference.height,
		        "Actual and reference image dimensions differ or are empty");
		const size_t count = static_cast<size_t>(actual.width) * actual.height;
		Require(actual.pixels.size() == count * 4 && reference.pixels.size() == count * 4, "Invalid RGBA8 image data");
		Comparison comparison;
		comparison.difference = RenderTargetImage{actual.width, actual.height};
		comparison.difference.pixels.resize(count * 4);
		uint64_t totalDifference = 0;
		for (size_t pixel = 0; pixel < count; ++pixel)
		{
			unsigned error = 0;
			for (size_t channel = 0; channel < 4; ++channel)
			{
				const size_t index = pixel * 4 + channel;
				const auto difference =
				    static_cast<unsigned>(std::abs(int(actual.pixels[index]) - int(reference.pixels[index])));
				error = (std::max)(error, difference);
				totalDifference += difference;
			}
			if (error > static_cast<unsigned>(channelTolerance)) ++comparison.badPixels;
			comparison.maxDifference = (std::max)(comparison.maxDifference, error);
			comparison.difference.pixels[pixel * 4] = static_cast<uint8_t>((std::min)(255u, error * 8));
			comparison.difference.pixels[pixel * 4 + 1] = 0;
			comparison.difference.pixels[pixel * 4 + 2] = 0;
			comparison.difference.pixels[pixel * 4 + 3] = 255;
		}
		comparison.badPixelRatio = static_cast<double>(comparison.badPixels) / count;
		comparison.meanAbsoluteError = static_cast<double>(totalDifference) / (count * 4);
		comparison.passed = comparison.badPixelRatio <= allowedBadRatio;
		return comparison;
	}

	void CheckComparator()
	{
		RenderTargetImage reference{2, 1};
		reference.pixels.assign(8, 100);
		auto actual = reference;
		Require(Compare(actual, reference, 2, 0).passed, "Identical images must pass");
		actual.pixels[0] = 102;
		Require(Compare(actual, reference, 2, 0).passed, "Channel tolerance is inclusive");
		actual.pixels[0] = 103;
		Require(!Compare(actual, reference, 2, 0.499).passed, "An exceeded bad-pixel ratio must fail");
		Require(Compare(actual, reference, 2, 0.5).passed, "Bad-pixel ratio tolerance is inclusive");
		actual = reference;
		actual.pixels[3] = 103;
		Require(!Compare(actual, reference, 2, 0).passed, "Alpha differences must be checked");
		for (int failure = 0; failure < 3; ++failure)
		{
			bool rejected = false;
			try
			{
				if (failure == 0)
				{
					auto wrong = actual;
					wrong.width = 1;
					(void)Compare(wrong, reference, 2, 0);
				}
				if (failure == 1) (void)Compare(actual, reference, -1, 0);
				if (failure == 2) (void)Compare(actual, reference, 2, std::numeric_limits<double>::quiet_NaN());
			}
			catch (const std::runtime_error&)
			{
				rejected = true;
			}
			Require(rejected, "Invalid comparison inputs must be rejected");
		}
		std::cout << "Image comparator checks passed\n";
	}

	void CheckReadback(DiligentDX12Adapter& renderer)
	{
		const auto original = renderer.GetRenderTarget();
		const auto checkTarget = renderer.CreateRenderTarget(7, 3);
		Require(checkTarget.IsValid(), "Could not create row-pitch check target");
		renderer.SetRenderTarget(checkTarget.id);
		renderer.SetClearColor({0.25f, 0.5f, 0.75f, 1});
		renderer.BeginFrame();
		renderer.EndFrame();
		const auto image = renderer.ReadRenderTarget(checkTarget.id);
		const int expected[] = {64, 128, 191, 255};
		for (size_t index = 0; index < image.pixels.size(); ++index)
			Require(std::abs(int(image.pixels[index]) - expected[index % 4]) <= 1,
			        "RGBA channels or staging row pitch are incorrect");
		renderer.Present(0);
		renderer.SetRenderTarget(original);
		renderer.DestroyRenderTarget(checkTarget.id);
	}

	void WaitForAssets(ECS::World& world, SceneAssetResolver& assets, DiligentDX12Adapter& renderer,
	                   ResourceLoadQueue& loads)
	{
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
		for (;;)
		{
			bool ready = true;
			for (const auto entity : world.GetRegistry().view<const ECS::MeshRendererComponent>())
			{
				const auto& mesh = *world.GetComponent<ECS::MeshRendererComponent>(entity);
				const auto binding = assets.Resolve(mesh.meshPath, mesh.meshPart, mesh.texturePath, mesh.shaderPath,
				                                    mesh.primitiveType, renderer);
				Require(binding.meshState != ResourceLoadState::Failed, "Mesh loading failed");
				ready &= binding.meshState == ResourceLoadState::Ready;
				for (bool texture : {true, false})
				{
					const auto& path = texture ? mesh.texturePath : mesh.shaderPath;
					if (path.empty()) continue;
					const auto state =
					    texture ? assets.GetTextureState(path, renderer) : assets.GetShaderState(path, renderer);
					Require(state != ResourceLoadState::Failed, "Resource loading failed: " + path);
					ready &= state == ResourceLoadState::Ready;
					if (state == ResourceLoadState::Ready && !PathFromUtf8(path).is_absolute())
					{
						const auto absolute = GenericPathToUtf8(ResolveAssetPath(path));
						const auto absoluteState = texture ? assets.GetTextureState(absolute, renderer)
						                                   : assets.GetShaderState(absolute, renderer);
						Require(absoluteState == state, "Relative and absolute paths must share resource state: " + path);
					}
				}
			}
			if (ready && loads.GetPendingCount() == 0) return;
			Require(std::chrono::steady_clock::now() < deadline, "Timed out loading render test resources");
			loads.Pump();
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	}

	void CheckColliderDebugDrawing(JobSystem& jobs)
	{
		using namespace ECS;
		struct Bounds
		{
			glm::vec3 min, max;
			glm::vec4 color;
		};
		struct Recorder : Tests::TestRenderAdapter
		{
			std::vector<Bounds> bounds;
			size_t items = 0;

			void SubmitRenderItem(const RenderItem&) override { ++items; }
			void DrawDebugAABB(const glm::vec3& min, const glm::vec3& max, const glm::vec4& color,
			                   const glm::mat4&) override
			{
				bounds.push_back({min, max, color});
			}
		} recorder;

		World world;
		const auto camera = world.CreateEntity("Camera");
		world.AddComponent<CameraComponent>(camera);
		world.AddComponent<TransformComponent>(camera);
		world.GetRegistry().ctx().emplace<DebugDrawSettings>();
		auto& settings = world.GetRegistry().ctx().emplace<RenderSettings>();
		settings.useJobSystem = false;
		RenderSystem system(&recorder, camera, nullptr, &jobs);

		const auto parent = world.CreateEntity("Rotated parent");
		auto& transform = world.AddComponent<TransformComponent>(parent);
		transform.position = {10, 0, 0};
		transform.rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 0, 1));
		transform.scale = {2, 3, 1};
		const auto box = world.CreateEntity("Box");
		world.AddComponent<HierarchyComponent>(parent).children.push_back(box);
		world.AddComponent<HierarchyComponent>(box).parent = parent;
		world.AddComponent<TransformComponent>(box).position = {1, 0, 0};
		world.AddComponent<MeshRendererComponent>(box);
		auto& collider = world.AddComponent<ColliderComponent>(box);
		collider.offset = {0, 1, 0};
		collider.halfExtents = {0.5f, 1, 2};

		const auto sphere = world.CreateEntity("Sphere");
		world.AddComponent<TransformComponent>(sphere).scale = {1, 4, 2};
		world.AddComponent<RigidbodyComponent>(sphere);
		auto& ball = world.AddComponent<ColliderComponent>(sphere);
		ball.type = ColliderType::Sphere;
		ball.radius = 0.75f;
		ball.offset = {0, 0, 1};
		world.AddComponent<ColliderComponent>(world.CreateEntity("Missing transform"));

		const auto draw = [&](bool enabled, size_t count)
		{
			world.GetRegistry().ctx().get<DebugDrawSettings>().drawColliders = enabled;
			recorder.bounds.clear();
			recorder.items = 0;
			const Entity candidates[] = {box};
			system.Render(world, eastl::span<const Entity>(candidates));
			Require(recorder.bounds.size() == count, "Unexpected number of collider bounds");
			const auto& stats = system.GetStats();
			Require(recorder.items == 1 && stats.itemCount == 1 && stats.selectedObjectCount == 1,
			        "Collider drawing must not change mesh submission or selection statistics");
		};
		const auto contains = [&](glm::vec3 min, glm::vec3 max, glm::vec4 color)
		{
			return std::any_of(recorder.bounds.begin(), recorder.bounds.end(), [&](const Bounds& bounds)
			{
				return glm::distance(bounds.min, min) < 0.0001f && glm::distance(bounds.max, max) < 0.0001f &&
				       bounds.color == color;
			});
		};
		draw(false, 0);
		draw(true, 2);
		Require(contains({4, 1, -2}, {10, 3, 2}, {0.3f, 0.6f, 1, 1}),
		        "Static box bounds must include parent rotation, scale and local offset");
		Require(contains({-3, -3, -1}, {3, 3, 5}, {0.2f, 1, 0.2f, 1}),
		        "Dynamic sphere bounds must use the largest scale axis and transformed offset");
		draw(false, 0);
		world.AddComponent<ContactStateComponent>(sphere).contactCount = 1;
		draw(true, 2);
		Require(contains({-3, -3, -1}, {3, 3, 5}, {1, 0.15f, 0.15f, 1}),
		        "Contact color must override the rigid body color after re-enabling debug drawing");

		// Exceed the minimum range for parallel bounds computation.
		for (int i = 0; i < 256; ++i)
		{
			const auto entity = world.CreateEntity("Extra collider");
			world.AddComponent<TransformComponent>(entity).position.x = static_cast<float>(i);
			world.AddComponent<ColliderComponent>(entity);
		}
		draw(true, 258);
		const auto serial = recorder.bounds;
		settings.useJobSystem = true;
		draw(true, serial.size());
		Require(system.GetStats().usedJobSystem, "Expected collider drawing with the job system enabled");
		for (size_t i = 0; i < serial.size(); ++i)
		{
			const auto& actual = recorder.bounds[i];
			Require(actual.min == serial[i].min && actual.max == serial[i].max && actual.color == serial[i].color,
			        "Parallel collider drawing must preserve bounds, colors and submission order");
		}
	}

	void CheckMaterialBindings(DiligentDX12Adapter& renderer, SceneAssetResolver& assets, ResourceLoadQueue& loads)
	{
		using namespace ECS;
		using Order = RenderMaterialResolver::RequestOrder;
		World world;
		const auto camera = world.CreateEntity("Camera");
		world.AddComponent<CameraComponent>(camera);
		world.AddComponent<TransformComponent>(camera);
		const auto cube = world.CreateEntity("Static");
		const auto animated = world.CreateEntity("Animated");
		MeshRendererComponent mesh;
		mesh.meshPath = "@cube";
		mesh.texturePath = GenericPathToUtf8(fs::path(NENE_RENDER_FIXTURE_DIR) / "checker.png");
		mesh.shaderPath = "assets/engine/shaders/textured_mesh.shader";
		const Entity candidates[] = {cube, animated};
		for (const Entity entity : candidates)
		{
			world.AddComponent<TransformComponent>(entity);
			world.AddComponent<MeshRendererComponent>(entity, mesh);
		}
		auto& skin = world.AddComponent<SkinnedMeshComponent>(animated);
		skin.meshPath = mesh.meshPath;
		skin.geometry = eastl::make_shared<MeshData>();

		RenderMaterialResolver loading(assets, renderer);
		const auto pending = loading.Resolve(mesh, Order::ShaderFirst);
		WaitForAssets(world, assets, renderer, loads);
		const auto cached = loading.Resolve(mesh, Order::TextureFirst);
		Require(cached.textureId == pending.textureId && cached.shaderId == pending.shaderId,
		        "Both request orders must reuse the first binding within a frame");

		// Record submissions using the DX12 adapter's already uploaded resources.
		struct Recorder : Tests::TestRenderAdapter
		{
			uintptr_t domain{};
			eastl::vector<RenderItem> items;
			uintptr_t GetResourceDomainKey() const override { return domain; }
			void SubmitRenderItem(const RenderItem& item) override { items.push_back(item); }
		} recorder;
		recorder.domain = renderer.GetResourceDomainKey();
		RenderSystem system(&recorder, camera, &assets);
		const auto draw = [&]()
		{
			recorder.items.clear();
			system.Render(world, eastl::span<const Entity>(candidates));
			Require(recorder.items.size() == 2 && recorder.items[0].meshId.IsValid() && recorder.items[1].frameMesh,
			        "Expected a static mesh and a CPU pose");
		};
		draw();
		const auto texture = assets.Texture(mesh.texturePath, renderer).textureId;
		const auto shader = assets.Shader(mesh.shaderPath, renderer).shaderId;
		Require(texture.IsValid() && shader.IsValid() && texture != pending.textureId,
		        "The next frame must use the uploaded texture instead of the placeholder");
		for (const auto& item : recorder.items)
			Require(item.textureId == texture && item.shaderId == shader, "Both meshes must use the ready material");

		auto& pose = *world.GetComponent<MeshRendererComponent>(animated);
		pose.shaderPath.clear();
		draw();
		Require(recorder.items[1].textureId == texture && !recorder.items[1].shaderId.IsValid(),
		        "Sharing a texture must not override an empty shader");
		pose.shaderPath = mesh.shaderPath;
		pose.texturePath.clear();
		draw();
		Require(!recorder.items[1].textureId.IsValid() && recorder.items[1].shaderId == shader,
		        "Sharing a shader must not override an empty texture");
		pose.shaderPath.clear();
		draw();
		Require(!recorder.items[1].textureId.IsValid() && !recorder.items[1].shaderId.IsValid(),
		        "Clearing both paths must discard the previous material");
	}

	void CheckShaderOcclusion(DiligentDX12Adapter& renderer, SceneAssetResolver& assets, ResourceLoadQueue& loads)
	{
		ECS::World world;
		const auto camera = world.CreateEntity("Camera");
		world.AddComponent<ECS::CameraComponent>(camera);
		world.AddComponent<ECS::TransformComponent>(camera);
		world.GetRegistry().ctx().emplace<ECS::RenderSettings>().occlusionCullingEnabled = true;
		const auto cube = [&](const char* name, float z)
		{
			const auto entity = world.CreateEntity(name);
			world.AddComponent<ECS::TransformComponent>(entity).position.z = z;
			world.AddComponent<ECS::MeshRendererComponent>(entity).primitiveType = PrimitiveType::Cube;
			return entity;
		};
		const auto front = cube("Occluder", -3.0f);
		world.GetComponent<ECS::MeshRendererComponent>(front)->occluder = true;
		const auto back = cube("Occluded cube", -12.0f);
		ECS::RenderSystem system(&renderer, camera, &assets);
		const auto draw = [&](uint32_t expected)
		{
			IRenderAdapter* adapters[] = {&renderer};
			world.SyncVisibility(&assets, adapters);
			renderer.BeginFrame();
			system.Render(world);
			renderer.EndFrame();
			renderer.Present(0);
			const auto& stats = system.GetStats();
			Require(stats.visibilitySource == ECS::VisibilitySource::Query && stats.candidateCount == 2,
			        "Automatic visibility must include both cubes before occlusion");
			Require(stats.selectedObjectCount == expected && stats.itemCount == expected,
			        "Only the custom shader must bypass occlusion behind the front cube");
		};
		draw(1);
		world.GetComponent<ECS::MeshRendererComponent>(back)->shaderPath = "assets/engine/shaders/textured_mesh.shader";
		WaitForAssets(world, assets, renderer, loads);
		draw(2);
	}

	void CheckSkinPaletteBindings(DiligentDX12Adapter& renderer, DiligentDX12SharedDevice& shared,
	                              const DiligentDX12Resources::UploadedSkinGeometry& geometry)
	{
		using namespace Diligent;
		const auto shaderPath = ResolveAssetPath("assets/engine/shaders/textured_mesh.shader");
		auto program = LoadShaderProgramResourceFromFile(GenericPathToUtf8(shaderPath));
		const auto shader = renderer.CreateShaderProgram(program);
		program.vertexSource += "\n// Custom vertex shader version\n";
		const auto custom = renderer.CreateShaderProgram(program);
		const auto texturePath = ResolveAssetPath("assets/models/chibi_princess/material_palette.png");
		const auto resource = ResourceManager::GetInstance().Load<TextureResource>(GenericPathToUtf8(texturePath));
		Require(shader.IsValid() && custom.IsValid() && resource, "Expected the stock and custom materials");
		const auto texture = renderer.CreateTexture2D(resource->GetData());
		Require(texture.IsValid(), "Expected the character texture");
		Require(renderer.SupportsSkinMaterial(shader.shaderId, texture.textureId) &&
		            renderer.SupportsSkinMaterial(shader.shaderId, {}) &&
		            !renderer.SupportsSkinMaterial(custom.shaderId, texture.textureId),
		        "Skinning preflight must agree with the selected stock, white and custom material pipelines");
		Require(!renderer.ReserveSkinPalettes(size_t{1} << 28) && renderer.ReserveSkinPalettes(geometry.paletteCount),
		        "Invalid palette capacity must fail without preventing a valid reservation");

		const auto original = renderer.GetRenderTarget();
		const auto target = renderer.CreateRenderTarget(128, 80);
		Require(target.IsValid(), "Could not create the skin palette test target");
		renderer.SetRenderTarget(target.id);
		renderer.SetClearColor({0.0f, 0.0f, 0.0f, 1.0f});
		renderer.BeginFrame();

		auto& context = *shared.immediateContext;
		DiligentDX12FrameSkinPalettes palettes;
		DiligentDX12DrawPreparation preparation;
		const eastl::vector<glm::mat4> left(geometry.paletteCount,
		                                   glm::translate(glm::mat4(1.0f), {-1.0f, 0.0f, 0.0f}));
		const eastl::vector<glm::mat4> right(geometry.paletteCount,
		                                    glm::translate(glm::mat4(1.0f), {1.0f, 0.0f, 0.0f}));
		const std::span<const glm::mat4> poses[] = {{left.data(), left.size()}, {}, {right.data(), right.size()}};
		Require(palettes.Upload(*shared.device, context, {poses, 1}), "Expected the first palette buffer");
		const auto* firstView = palettes.GetView();
		RenderItem item;
		item.shaderId = shader.shaderId;
		item.textureId = texture.textureId;
		const auto textured = preparation.PrepareSkinMaterial(shared, item, geometry, palettes, 0);
		Require(textured.pipeline && textured.binding &&
		            std::string_view(textured.pipeline->GetDesc().Name) == "Textured Skin Mesh PSO",
		        "Expected the skin variant of the character's textured pipeline");
		const auto& depth = textured.pipeline->GetGraphicsPipelineDesc().DepthStencilDesc;
		Require(depth.DepthEnable && depth.DepthWriteEnable && depth.DepthFunc == COMPARISON_FUNC_LESS,
		        "The skin pipeline must preserve mesh depth testing");

		Require(palettes.Upload(*shared.device, context, poses) && palettes.GetView() != firstView,
		        "Two palettes must grow the frame buffer and expose a new SRV");
		const auto grownTextured = preparation.PrepareSkinMaterial(shared, item, geometry, palettes, 0);
		Require(grownTextured.binding && grownTextured.binding != textured.binding,
		        "A palette buffer replacement must invalidate the old binding key");
		item.textureId = {0xfffffffeu};
		const auto fallback = preparation.PrepareSkinMaterial(shared, item, geometry, palettes, 0);
		Require(fallback.pipeline && fallback.binding && std::string_view(fallback.pipeline->GetDesc().Name) == "Skin Mesh PSO",
		        "An unavailable texture binding must use the skin variant of the mesh fallback");
		item.textureId = {};
		item.shaderId = custom.shaderId;
		Require(!preparation.PrepareSkinMaterial(shared, item, geometry, palettes, 0).binding,
		        "A custom vertex shader must stay on the ordinary mesh path");
		item.shaderId = shader.shaderId;
		Require(!preparation.PrepareSkinMaterial(shared, item, geometry, palettes, 1).binding,
		        "An absent palette must not produce a draw binding");
		const auto firstBinding = preparation.PrepareSkinMaterial(shared, item, geometry, palettes, 0);
		const auto secondBinding = preparation.PrepareSkinMaterial(shared, item, geometry, palettes, 2);
		Require(firstBinding.binding && firstBinding.binding == secondBinding.binding &&
		            firstBinding.paletteBase != secondBinding.paletteBase,
		        "Instances must share one binding for the current palette buffer");
		Require(!preparation.BeginFrame(), "A binding used in the previous frame must remain cached");
		Require(preparation.PrepareSkinMaterial(shared, item, geometry, palettes, 0).binding == firstBinding.binding,
		        "An unchanged mesh, texture and palette buffer must reuse its binding across frames");
		Require(preparation.BeginFrame(), "Unused variants must be evicted");

		Viewport viewport{};
		viewport.Width = static_cast<float>(target.width);
		viewport.Height = static_cast<float>(target.height);
		viewport.MaxDepth = 1.0f;
		context.SetViewports(1, &viewport, target.width, target.height);
		IBuffer* buffers[] = {geometry.mesh.vertexBuffer};
		const Uint64 offsets[] = {0};
		context.SetVertexBuffers(0, 1, buffers, offsets, RESOURCE_STATE_TRANSITION_MODE_TRANSITION,
		                         SET_VERTEX_BUFFERS_FLAG_RESET);
		context.SetIndexBuffer(geometry.mesh.indexBuffer, 0, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

		// Record direct DX12 draws in the test. The normal submission path does not consume skin materials yet.
		for (const size_t index : {size_t{2}, size_t{0}})
		{
			const auto binding = preparation.PrepareSkinMaterial(shared, item, geometry, palettes, index);
			Require(binding.pipeline && binding.binding &&
			            std::string_view(binding.pipeline->GetDesc().Name) == "Textured Skin Mesh PSO" &&
			            binding.paletteBase == (index == 0 ? 0u : geometry.paletteCount),
			        "The white texture must preserve the textured skin pipeline and the item's palette range");
			DiligentDX12PipelineFactory::SkinDrawConstants constants{};
			constants.draw.modelViewProjectionMatrix = glm::scale(
			    glm::translate(glm::mat4(1.0f), {0.0f, -0.5f, 0.5f}), {0.6f, 0.9f, 0.1f});
			constants.draw.tint = index == 0 ? glm::vec4(1, 0, 0, 1) : glm::vec4(0, 1, 0, 1);
			constants.paletteBase = binding.paletteBase;
			void* data = nullptr;
			context.MapBuffer(shared.skinMeshPipeline.constantBuffer, MAP_WRITE, MAP_FLAG_DISCARD, data);
			Require(data != nullptr, "Could not map skin draw constants");
			std::memcpy(data, &constants, sizeof(constants));
			context.UnmapBuffer(shared.skinMeshPipeline.constantBuffer, MAP_WRITE);
			context.SetPipelineState(binding.pipeline);
			context.CommitShaderResources(binding.binding, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
			context.DrawIndexed(DrawIndexedAttribs{geometry.mesh.indexCount, VT_UINT32, DRAW_FLAG_VERIFY_ALL});
		}
		renderer.EndFrame();
		const auto image = renderer.ReadRenderTarget(target.id);
		renderer.Present(0);
		renderer.SetRenderTarget(original);
		renderer.DestroyRenderTarget(target.id);
		size_t redLeft = 0, greenRight = 0;
		for (size_t y = 0; y < image.height; ++y)
		{
			for (size_t x = 0; x < image.width; ++x)
			{
				const auto* pixel = image.pixels.data() + (y * image.width + x) * 4;
				if (x < image.width / 2 && pixel[0] > 200 && pixel[1] == 0) ++redLeft;
				if (x >= image.width / 2 && pixel[1] > 200 && pixel[0] == 0) ++greenRight;
			}
		}
		Require(redLeft > 20 && greenRight > 20,
		        "One geometry must render in two positions using distinct palettes in the same frame");
	}

	void FinishSkinUploads(ResourceLoadQueue& loads)
	{
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
		while (loads.GetPendingCount() != 0)
		{
			Require(std::chrono::steady_clock::now() < deadline, "Timed out uploading skin geometry");
			loads.Pump();
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	}

	void CheckSkinGeometryUploads(DiligentDX12Adapter& renderer,
	                              const eastl::shared_ptr<DiligentDX12SharedDevice>& shared,
	                              ResourceLoadQueue& loads, Diligent::ADAPTER_TYPE adapterType)
	{
		auto& resources = ResourceManager::GetInstance();
		const auto path = GenericPathToUtf8(ResolveAssetPath("assets/models/chibi_princess/chibi_princess.glb"));
		const auto loadModelVersion = [&]
		{
			const auto model = resources.Load<ImportedSkinnedModel>(path);
			Require(model && model->GetData().GetPackedGeometry(), "Expected an imported skin geometry version");
			return eastl::shared_ptr<const PackedSkinnedGeometry>(model, &*model->GetData().GetPackedGeometry());
		};
		const auto requireReady = [&](DiligentDX12Adapter& adapter,
		                              const eastl::shared_ptr<const PackedSkinnedGeometry>& version)
		{
			const auto binding = adapter.ResolveSkinGeometry(version, loads);
			Require(binding.state == ResourceLoadState::Ready && binding.geometry, "Expected a ready skin geometry handle");
			const auto* uploaded = dynamic_cast<const DiligentDX12Resources::UploadedSkinGeometry*>(binding.geometry.get());
			Require(uploaded != nullptr, "Expected DX12 skin geometry");
			const auto domain = uploaded->domain.lock();
			Require(domain && domain->device.RawPtr() == adapter.GetDevice(),
			        "Skin geometry handle must belong to the requesting DX12 device");
			Require(uploaded->vertexCount == version->GetGeometry().vertices.size() &&
			            uploaded->mesh.indexCount == version->GetGeometry().indices.size() &&
			            uploaded->influenceCount == version->GetInfluences().size(),
			        "Skin geometry buffers must preserve the vertex, index and influence counts");
			const auto& vb = uploaded->mesh.vertexBuffer->GetDesc();
			const auto& ib = uploaded->mesh.indexBuffer->GetDesc();
			const auto& weights = uploaded->influenceBuffer->GetDesc();
			Require(vb.Usage == Diligent::USAGE_IMMUTABLE && vb.BindFlags == Diligent::BIND_VERTEX_BUFFER &&
			            vb.Size == 40ull * uploaded->vertexCount && ib.Usage == Diligent::USAGE_IMMUTABLE &&
			            ib.BindFlags == Diligent::BIND_INDEX_BUFFER && ib.Size == 4ull * uploaded->mesh.indexCount,
			        "Expected immutable VB/IB with the skin vertex and index strides");
			Require(weights.Usage == Diligent::USAGE_IMMUTABLE && weights.BindFlags == Diligent::BIND_SHADER_RESOURCE &&
			            weights.Mode == Diligent::BUFFER_MODE_STRUCTURED && weights.ElementByteStride == 8 &&
			            weights.Size == 8ull * uploaded->influenceCount &&
			            uploaded->influenceBuffer->GetDefaultView(Diligent::BUFFER_VIEW_SHADER_RESOURCE),
			        "Expected immutable structured influences and an SRV");
			return binding.geometry;
		};

		Require(renderer.SupportsSkinGeometry() && renderer.ResolveSkinGeometry({}, loads).state == ResourceLoadState::Failed,
		        "DX12 should support skin geometry and reject a missing model safely");
		auto version = loadModelVersion();
		DiligentDX12Adapter sameDomain(shared);
		Require(sameDomain.InitOffscreen(16, 16, adapterType), "Expected a second renderer in the same DX12 domain");
		for (unsigned instance = 0; instance < 20; ++instance)
		{
			auto& adapter = instance % 2 == 0 ? renderer : sameDomain;
			const auto binding = adapter.ResolveSkinGeometry(version, loads);
			Require(binding.state == ResourceLoadState::Loading && !binding.geometry,
			        "Pending requests must not expose a partial skin geometry handle");
		}
		Require(loads.GetPendingCount() == 1, "Twenty requests in one DX12 domain must queue only one upload");
		FinishSkinUploads(loads);
		auto first = requireReady(renderer, version);
		Require(requireReady(sameDomain, version) == first && loads.GetPendingCount() == 0,
		        "Renderers sharing a device must receive the same immutable buffers");
		CheckSkinPaletteBindings(renderer, *shared,
		                         static_cast<const DiligentDX12Resources::UploadedSkinGeometry&>(*first));

		eastl::shared_ptr<const IGPUSkinGeometry> previousDomain;
		for (unsigned creation = 0; creation < 2; ++creation)
		{
			const auto device = eastl::make_shared<DiligentDX12SharedDevice>();
			DiligentDX12Adapter separate(device);
			Require(separate.InitOffscreen(16, 16, adapterType), "Expected an independent DX12 device");
			separate.SetTransferQueueEnabled(false);
			const auto pending = separate.ResolveSkinGeometry(version, loads);
			Require(pending.state == ResourceLoadState::Loading && !pending.geometry && loads.GetPendingCount() == 1,
			        "Each new DX12 device must queue its own upload");
			FinishSkinUploads(loads);
			const auto independent = requireReady(separate, version);
			Require(independent != first && independent != previousDomain, "A new device must not reuse stale GPU buffers");
			previousDomain = independent;
		}
		const auto* expiredDomain =
		    dynamic_cast<const DiligentDX12Resources::UploadedSkinGeometry*>(previousDomain.get());
		Require(expiredDomain && expiredDomain->domain.expired(), "A retained handle must not own the old resource domain");
		previousDomain.reset();

		resources.Invalidate<ImportedSkinnedModel>(path);
		auto replacement = loadModelVersion();
		Require(replacement != version, "Reloading the same path must produce a new model version");
		version = std::move(replacement);
		const eastl::weak_ptr<const IGPUSkinGeometry> oldHandle(first);
		renderer.BeginFrame();
		renderer.EndFrame();
		renderer.Present(0);
		Require(!oldHandle.expired(), "An outstanding handle must retain its buffers after cache eviction");
		first.reset();
		Require(oldHandle.expired(), "The cache must not keep an evicted handle alive");
		Require(renderer.ResolveSkinGeometry(version, loads).state == ResourceLoadState::Loading &&
		            loads.GetPendingCount() == 1,
		        "The new model version at the same path must request a new upload");
		FinishSkinUploads(loads);
		(void)requireReady(renderer, version);
		resources.Invalidate<ImportedSkinnedModel>(path);
	}

	void CheckSkinSubmission(DiligentDX12Adapter& renderer, ResourceLoadQueue& loads, const fs::path& output)
	{
		SkinnedMeshPart part;
		part.geometry.data.vertices = {
		    {{-0.21f, -0.23f, 0.4f}}, {{0.19f, -0.17f, 0.4f}},
		    {{0.08f, 0.27f, 0.4f}}, {{-0.16f, 0.12f, 0.4f}}};
		part.geometry.data.indices = {0, 1, 2, 0, 2, 3};
		part.influenceOffsets = {0, 1, 3, 4, 4};
		part.influences = {{0, 1.0f}, {0, 0.25f}, {1, 0.75f}, {1, 1.0f}};
		const auto staticMesh = renderer.UploadMesh(part.geometry.data);
		Require(staticMesh.IsValid(), "Expected an uploaded static mesh in the mixed frame");

		ozz::animation::offline::RawSkeleton raw;
		raw.roots.resize(2);
		raw.roots[0].name = "first";
		raw.roots[1].name = "second";
		auto skeleton = ozz::animation::offline::SkeletonBuilder{}(raw);
		Require(static_cast<bool>(skeleton), "Expected a two-joint skeleton");
		const auto model = eastl::make_shared<ImportedSkinnedModel>(
		    ImportedSkeleton(std::move(*skeleton), {{0, {{0}, {1}}}}), eastl::vector<SkinnedMeshPart>{std::move(part)},
		    eastl::vector<SkinnedModelNode>{});
		const auto& packed = model->GetPackedGeometry();
		Require(packed.has_value(), "Expected packed synthetic skin geometry");
		const eastl::shared_ptr<const PackedSkinnedGeometry> version(model, &*packed);
		Require(renderer.ResolveSkinGeometry(version, loads).state == ResourceLoadState::Loading,
		        "Expected an asynchronous skin geometry upload");
		FinishSkinUploads(loads);
		const auto geometry = renderer.ResolveSkinGeometry(version, loads).geometry;
		Require(static_cast<bool>(geometry), "Expected ready synthetic skin geometry");

		const auto shaderPath = ResolveAssetPath("assets/engine/shaders/textured_mesh.shader");
		const auto shader = renderer.CreateShaderProgram(LoadShaderProgramResourceFromFile(GenericPathToUtf8(shaderPath)));
		Require(shader.IsValid(), "Expected the textured skin shader");
		struct PoseItems
		{
			RenderItem cpu;
			RenderItem gpu;
		};
		const auto makeItems = [&](float angle, float x, const glm::vec4& color)
		{
			const std::array transforms{
			    glm::rotate(glm::mat4(1.0f), angle, glm::vec3(0, 0, 1)),
			    glm::translate(glm::mat4(1.0f), {0.02f, angle * 0.13f, 0.0f})};
			std::array<ozz::math::Float4x4, 2> pose;
			for (size_t joint = 0; joint < pose.size(); ++joint)
				for (glm::length_t col = 0; col < 4; ++col)
					pose[joint].cols[col] = ozz::math::simd_float4::LoadPtrU(&transforms[joint][col].x);
			const ozz::span<const ozz::math::Float4x4> matrices{pose.data(), pose.size()};
			auto cpu = eastl::make_shared<MeshData>();
			eastl::vector<glm::mat4> palette;
			Require(DeformSkinnedModel(*model, matrices, *cpu) && packed->BuildPalette(matrices, palette),
			        "Expected matching independent CPU mesh and GPU palette data");

			RenderItem item;
			item.modelMatrix = glm::translate(glm::mat4(1.0f), {x, -0.23f, 0.0f});
			item.modelViewProjectionMatrix = item.modelMatrix;
			item.tint = color;
			item.shaderId = shader.shaderId;
			PoseItems result{item, item};
			result.cpu.frameMesh = std::move(cpu);
			result.gpu.skin = eastl::make_shared<SkinDraw>(
			    SkinDraw{geometry, eastl::make_shared<eastl::vector<glm::mat4>>(std::move(palette))});
			return result;
		};
		const auto left = makeItems(0.52f, -0.47f, {0.95f, 0.2f, 0.3f, 1.0f});
		const auto right = makeItems(-0.74f, 0.49f, {0.3f, 0.95f, 0.2f, 1.0f});
		const auto changed = makeItems(-1.1f, -0.47f, left.gpu.tint);
		RenderItem staticItem;
		staticItem.meshId = staticMesh.meshId;
		staticItem.modelMatrix = glm::translate(glm::mat4(1.0f), {0.0f, 0.57f, 0.0f});
		staticItem.modelViewProjectionMatrix = staticItem.modelMatrix;

		const auto original = renderer.GetRenderTarget();
		const auto target = renderer.CreateRenderTarget(256, 144);
		Require(target.IsValid(), "Expected a skin submission test target");
		renderer.SetRenderTarget(target.id);
		renderer.SetClearColor({0.02f, 0.03f, 0.04f, 1.0f});
		const auto render = [&](eastl::span<const RenderItem> items, bool sorted, uint32_t skinDraws,
		                        uint32_t uploads, uint32_t skipped)
		{
			renderer.SetRenderSortingEnabled(sorted);
			renderer.BeginFrame();
			renderer.SubmitRenderItems(items);
			renderer.EndFrame();
			const auto stats = renderer.GetRenderSubmissionStats();
			Require(stats.completed && stats.drawCalls + skipped == items.size() && stats.skippedObjects == skipped &&
			            stats.gpuSkinDrawCalls == skinDraws && stats.frameMeshUploads == uploads &&
			            stats.debugDrawCalls == 0,
			        "Submission must use the expected skin draws and CPU mesh uploads without primitive fallback");
			Require((stats.frameMeshUploadBytes > 0) == (uploads > 0) &&
			            (stats.skinPaletteUploadBytes > 0) == (skinDraws > 0),
			        "CPU mesh uploads and GPU palette uploads must be counted separately");
			auto image = renderer.ReadRenderTarget(target.id);
			renderer.Present(0);
			return image;
		};

		fs::create_directories(output);
		Json report = Json::array();
		const RenderItem cpuUnsorted[] = {left.cpu, staticItem, right.cpu};
		const RenderItem cpuReordered[] = {right.cpu, staticItem, left.cpu};
		const RenderItem cpuNext[] = {right.cpu, staticItem, changed.cpu};
		const auto expectedUnsorted = render(cpuUnsorted, false, 0, 2, 0);
		const auto expectedReordered = render(cpuReordered, true, 0, 2, 0);
		const auto expectedNext = render(cpuNext, true, 0, 2, 0);
		const auto compare = [&](const char* name, const PoseItems& first, const PoseItems& last, bool sorted,
		                         const RenderTargetImage& expected)
		{
			const RenderItem gpu[] = {first.gpu, staticItem, last.gpu};
			auto actual = render(gpu, sorted, 2, 0, 0);
			const auto result = Compare(actual, expected, 2, 0.001);
			WritePng(output / (std::string(name) + "-cpu.png"), expected);
			WritePng(output / (std::string(name) + "-gpu.png"), actual);
			WritePng(output / (std::string(name) + "-difference.png"), result.difference);
			report.push_back({{"case", name}, {"badPixels", result.badPixels}, {"gpuSkinDrawCalls", 2},
			                  {"gpuFrameMeshUploads", 0}, {"passed", result.passed}});
			Require(result.passed, std::string("GPU skinning differs from the CPU reference: ") + name);
			return actual;
		};
		const auto unsorted = compare("unsorted", left, right, false, expectedUnsorted);
		const auto sorted = compare("reordered", right, left, true, expectedReordered);
		Require(Compare(sorted, unsorted, 0, 0).passed, "Draw ordering must preserve the palette for each instance");
		const auto next = compare("next-pose", right, changed, true, expectedNext);
		Require(!Compare(next, sorted, 2, 0).passed, "The changed palette must produce a visibly different frame");

		RenderItem conflicting = left.gpu;
		conflicting.frameMesh = left.cpu.frameMesh;
		RenderItem missing = right.gpu;
		missing.skin = eastl::make_shared<SkinDraw>(SkinDraw{right.gpu.skin->geometry, {}});
		const RenderItem invalid[] = {conflicting, missing};
		(void)render(invalid, true, 0, 0, 2);
		WriteJson(output / "report.json", report);
		renderer.SetRenderTarget(original);
		renderer.DestroyRenderTarget(target.id);
	}

	void CheckUnicodeTexture(const fs::path& output, SceneAssetResolver& assets, DiligentDX12Adapter& renderer,
	                         ResourceLoadQueue& loads)
	{
		const auto directory = fs::absolute(output) / "unicode-texture" / u8"\u7D20\u6750";
		fs::create_directories(directory);
		const auto texturePath = directory / u8"\u0442\u0435\u043A\u0441\u0442\u0443\u0440\u0430.png";
		const auto source = fs::path(NENE_RENDER_FIXTURE_DIR) / "checker.png";
		fs::copy_file(source, texturePath, fs::copy_options::overwrite_existing);
		auto metadataPath = texturePath;
		metadataPath.replace_extension(".texture.json");
		WriteJson(metadataPath, {{"filter", "nearest"}, {"addressMode", "clamp"}});

		ECS::World scene;
		ECS::MeshRendererComponent mesh;
		mesh.meshPath = "@quad";
		mesh.texturePath = PortableAssetPath(texturePath);
		scene.AddComponent<ECS::MeshRendererComponent>(scene.CreateEntity("Unicode texture"), mesh);
		const auto scenePath = directory.parent_path() / "scene.json";
		SceneSerializer::SaveToFile(scene, scenePath);

		ECS::World reloaded;
		SceneSerializer::LoadFromFile(scenePath, reloaded);
		const auto meshes = reloaded.GetRegistry().view<const ECS::MeshRendererComponent>();
		Require(meshes.size() == 1, "Reloaded scene must contain the textured object");
		const auto& path = meshes.get<const ECS::MeshRendererComponent>(meshes.front()).texturePath;
		Require(path == mesh.texturePath && SameFile(ResolveAssetPath(path), texturePath),
		        "Reloaded scene must resolve the texture's Unicode path");
		WaitForAssets(reloaded, assets, renderer, loads);
		const auto texture = assets.Texture(path, renderer);
		const auto expected = ReadPng(source);
		Require(texture.IsValid() && texture.width == expected.width && texture.height == expected.height,
		        "Unicode texture must be decoded and uploaded at its original size");
		const auto resource = ResourceManager::GetInstance().Load<TextureResource>(GenericPathToUtf8(texturePath));
		Require(resource && resource->GetData().filterMode == TextureFilterMode::Nearest &&
		            resource->GetData().addressMode == TextureAddressMode::Clamp,
		        "Unicode texture must use the sampler settings from its sidecar");
	}

	int Run(const Options& options)
	{
		if (options.comparatorChecks)
		{
			CheckComparator();
			return 0;
		}
		fs::create_directories(options.output);
		Require(!SameFile(options.scene, options.reference), "Scene and reference must be different files");
		for (const char* name : {"actual.png", "difference.png", "report.json", "render.log"})
		{
			const auto artifact = options.output / name;
			Require(!SameFile(options.reference, artifact) && !SameFile(options.scene, artifact),
			        "Input files must not overlap render artifacts");
		}
		for (const char* name : {"actual.png", "difference.png", "report.json"}) fs::remove(options.output / name);
		Require(NeneLogger::GetInstance().Initialize(options.output / "render.log", spdlog::level::info, false),
		        "Could not initialize render test log");
		const auto sceneJson = SceneSerializer::ReadFromFile(options.scene);
		const auto& config = sceneJson.at("renderTest");
		const auto width = config.at("width").get<uint32_t>();
		const auto height = config.at("height").get<uint32_t>();
		Require(width > 0 && height > 0 && width <= 4096 && height <= 4096, "Invalid render test resolution");
		const int tolerance = config.at("channelTolerance").get<int>();
		const double allowedRatio = config.at("maxBadPixelRatio").get<double>();
		Require(tolerance >= 0 && tolerance <= 255 && std::isfinite(allowedRatio) && allowedRatio >= 0 &&
		            allowedRatio <= 1,
		        "Invalid render test thresholds");
		auto shared = eastl::make_shared<DiligentDX12SharedDevice>();
		DiligentDX12Adapter renderer(shared);
		Require(renderer.InitOffscreen(
		            width, height, options.hardware ? Diligent::ADAPTER_TYPE_UNKNOWN : Diligent::ADAPTER_TYPE_SOFTWARE),
		        "Could not initialize windowless DX12 renderer");
		Require(renderer.GetSwapChain() == nullptr, "Offscreen test must not create a swap chain");
		CheckReadback(renderer);
		JobSystem jobs;
		jobs.Initialize(1);
		CheckColliderDebugDrawing(jobs);
		ResourceLoadQueue loads(jobs);
		SceneAssetResolver assets(&loads);
		RegisterGraphicsResourceLoaders(ResourceManager::GetInstance());
		CheckMaterialBindings(renderer, assets, loads);
		CheckShaderOcclusion(renderer, assets, loads);
		CheckSkinGeometryUploads(renderer, shared, loads,
		                         options.hardware ? Diligent::ADAPTER_TYPE_UNKNOWN : Diligent::ADAPTER_TYPE_SOFTWARE);
		CheckSkinSubmission(renderer, loads, options.output / "skin-submission");
		CheckUnicodeTexture(options.output, assets, renderer, loads);
		ECS::World world;
		SceneSerializer::Deserialize(sceneJson, world, false);
		for (const auto entity : world.GetRegistry().view<ECS::MeshRendererComponent>())
		{
			auto& mesh = *world.GetComponent<ECS::MeshRendererComponent>(entity);
			for (auto* path : {&mesh.texturePath, &mesh.shaderPath, &mesh.meshPath})
			{
				if (path->empty() || path->front() == '@') continue;
				const auto assetPath = PathFromUtf8(*path);
				if (assetPath.is_relative())
					*path = GenericPathToUtf8(fs::absolute(options.scene.parent_path() / assetPath).lexically_normal());
			}
		}
		const auto cameras = world.GetRegistry().view<ECS::CameraComponent>();
		Require(cameras.size() == 1, "Render fixture must contain exactly one camera");
		auto& camera = cameras.get<ECS::CameraComponent>(cameras.front());
		Require(std::abs(camera.aspectRatio - float(width) / height) < 0.0001f,
		        "Camera aspect ratio differs from target");
		auto& settings = world.GetRegistry().ctx().emplace<ECS::RenderSettings>();
		settings.useJobSystem = false;
		settings.sortRenderItems = true;
		WaitForAssets(world, assets, renderer, loads);
		IRenderAdapter* renderers[] = {&renderer};
		world.SyncVisibility(&assets, renderers);
		ECS::RenderSystem renderSystem(&renderer, cameras.front(), &assets);
		const auto clear = config.at("clearColor").get<std::vector<float>>();
		Require(clear.size() == 4 && std::all_of(clear.begin(), clear.end(),
		                                         [](float v) { return std::isfinite(v) && v >= 0 && v <= 1; }),
		        "Invalid clear color");
		renderer.SetClearColor({clear[0], clear[1], clear[2], clear[3]});
		RenderTargetImage actual;
		for (unsigned frame = 0; frame < 3; ++frame)
		{
			renderer.BeginFrame();
			renderSystem.Render(world);
			renderer.EndFrame();
			if (frame == 2) actual = renderer.ReadRenderTarget(renderer.GetRenderTarget());
			renderer.Present(0);
		}
		const auto stats = renderer.GetRenderSubmissionStats();
		Require(stats.completed && stats.drawCalls == config.at("expectedDrawCalls").get<uint32_t>() &&
		            stats.drawCalls > 0 && stats.skippedObjects == 0,
		        "Render fixture did not submit the expected geometry");
		WritePng(options.output / "actual.png", actual);
		const auto& adapter = renderer.GetDevice()->GetAdapterInfo();
		Json report = {{"scene", fs::absolute(options.scene).string()},
		               {"reference", fs::absolute(options.reference).string()},
		               {"width", width},
		               {"height", height},
		               {"adapter", adapter.Description},
		               {"softwareAdapter", adapter.Type == Diligent::ADAPTER_TYPE_SOFTWARE},
		               {"channelTolerance", tolerance},
		               {"maxBadPixelRatio", allowedRatio},
		               {"drawCalls", stats.drawCalls},
		               {"submittedObjects", stats.submittedObjects}};
		if (options.writeReference)
		{
			WritePng(options.reference, actual);
			report["status"] = "reference-written";
			WriteJson(options.output / "report.json", report);
			std::cout << "Reference written explicitly: " << options.reference << '\n';
			return 0;
		}
		const auto comparison = Compare(actual, ReadPng(options.reference), tolerance, allowedRatio);
		WritePng(options.output / "difference.png", comparison.difference);
		report["status"] = comparison.passed ? "passed" : "mismatch";
		report["badPixels"] = comparison.badPixels;
		report["badPixelRatio"] = comparison.badPixelRatio;
		report["maxDifference"] = comparison.maxDifference;
		report["meanAbsoluteError"] = comparison.meanAbsoluteError;
		WriteJson(options.output / "report.json", report);
		std::cout << (comparison.passed ? "PASS" : "FAIL") << ": bad pixels " << comparison.badPixels << '/'
		          << static_cast<size_t>(width) * height << ", ratio " << comparison.badPixelRatio << ", allowed "
		          << allowedRatio << ", max channel error " << comparison.maxDifference << '\n';
		return comparison.passed ? 0 : 1;
	}
} // namespace

int main(int argc, char** argv)
{
	Options options;
	try
	{
		options = ParseOptions(argc, argv);
		if (!options.comparatorChecks) CheckOcclusion();
		return Run(options);
	}
	catch (const std::exception& error)
	{
		std::cerr << "Render test error: " << error.what() << '\n';
		try
		{
			fs::create_directories(options.output);
			const auto report = options.output / "report.json";
			if (!SameFile(options.reference, report) && !SameFile(options.scene, report))
				WriteJson(report, {{"status", "error"}, {"message", error.what()}});
		}
		catch (...)
		{
		}
		return 2;
	}
}
