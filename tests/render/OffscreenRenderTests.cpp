#include "Graphics/Loaders/SkinnedModelLoader.h"

#include "Core/JobSystem.h"
#include "Core/NeneLogger.h"
#include "Core/PathResolver.h"
#include "Core/ResourceLoadQueue.h"
#include "Core/ResourceManager.h"
#include "ECS/Components/CameraComponent.h"
#include "ECS/Components/MeshRendererComponent.h"
#include "ECS/OcclusionBuffer.h"
#include "ECS/Systems/RenderSystem.h"
#include "ECS/VisibilityRegistry.h"
#include "ECS/World.h"
#include "Graphics/Backend/DiligentDX12Adapter.h"
#include "Graphics/Backend/DiligentDX12SharedDevice.h"
#include "Graphics/Loaders/ResourceLoaderRegistration.h"
#include "Scene/SceneSerializer.h"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <chrono>
#include <cmath>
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
		const auto finishUploads = [&]
		{
			const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
			while (loads.GetPendingCount() != 0)
			{
				Require(std::chrono::steady_clock::now() < deadline, "Timed out uploading skin geometry");
				loads.Pump();
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
			}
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
		finishUploads();
		auto first = requireReady(renderer, version);
		Require(requireReady(sameDomain, version) == first && loads.GetPendingCount() == 0,
		        "Renderers sharing a device must receive the same immutable buffers");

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
			finishUploads();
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
		finishUploads();
		(void)requireReady(renderer, version);
		resources.Invalidate<ImportedSkinnedModel>(path);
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
		ResourceLoadQueue loads(jobs);
		SceneAssetResolver assets(&loads);
		RegisterGraphicsResourceLoaders(ResourceManager::GetInstance());
		CheckSkinGeometryUploads(renderer, shared, loads,
		                         options.hardware ? Diligent::ADAPTER_TYPE_UNKNOWN : Diligent::ADAPTER_TYPE_SOFTWARE);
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
