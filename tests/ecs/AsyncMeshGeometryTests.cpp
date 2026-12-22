#include "Core/PathResolver.h"
#include "Core/ResourceManager.h"
#include "ECS/Components/CameraComponent.h"
#include "ECS/Components/MeshRendererComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/World.h"
#include "Graphics/Backend/IRenderAdapter.h"
#include "Graphics/Runtime/SceneAssetResolver.h"

#include <EASTL/algorithm.h>
#include <EASTL/array.h>
#include <atomic>
#include <chrono>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <thread>

namespace
{
	using namespace NeneEngine;

	class TestRenderer final : public IRenderAdapter
	{
	  public:
		bool rejectUpload = false;
		size_t uploadAttempts = 0;

		bool Init(HWND, uint32_t, uint32_t) override { return true; }
		void Shutdown() override {}
		GPUBuffer CreateVertexBuffer(const void*, uint64_t, uint32_t) override { return {}; }
		GPUBuffer CreateIndexBuffer(const uint32_t*, uint32_t) override { return {}; }
		GPUMesh UploadMesh(const MeshData&) override { return GPUMesh{MeshId{++m_nextId}}; }
		eastl::shared_ptr<IMeshUploadData> PrepareMesh(const MeshData&) const override
		{
			return eastl::make_shared<IMeshUploadData>();
		}
		GPUMesh UploadMesh(const IMeshUploadData&) override
		{
			++uploadAttempts;
			return rejectUpload ? GPUMesh{} : GPUMesh{MeshId{++m_nextId}};
		}
		GPUTexture CreateTexture2D(const TextureResource&) override { return {}; }
		eastl::shared_ptr<ITextureUploadData> PrepareTexture2D(const TextureResource&) const override { return {}; }
		GPUTexture CreateTexture2D(const TextureResource&, const ITextureUploadData&) override { return {}; }
		GPUTexture CreatePlaceholderTexture() override { return {}; }
		GPUShaderProgram CreateShaderProgram(const ShaderProgramResource&) override { return {}; }
		eastl::shared_ptr<IShaderProgramUploadData> PrepareShaderProgram(const ShaderProgramResource&) const override
		{
			return {};
		}
		GPUShaderProgram CreateShaderProgram(const ShaderProgramResource&, const IShaderProgramUploadData&) override
		{
			return {};
		}
		RenderTarget CreateRenderTarget(uint32_t, uint32_t) override { return {}; }
		void DestroyRenderTarget(RenderTargetId) override {}
		void SetRenderTarget(RenderTargetId) override {}
		RenderTargetId GetRenderTarget() const override { return {}; }
		uintptr_t GetRenderTargetTextureHandle(RenderTargetId) const override { return 0; }
		uintptr_t GetTextureHandle(TextureId) const override { return 0; }
		void BeginFrame() override {}
		void SubmitRenderItem(const RenderItem&) override {}
		void EndFrame() override {}
		void Present(uint32_t) override {}
		void Resize(uint32_t, uint32_t) override {}
		void SetClearColor(const glm::vec4&) override {}

	  private:
		uint32_t m_nextId = 0;
	};

	void Check(bool condition, const char* message)
	{
		if (!condition) throw std::runtime_error(message);
	}

	void FinishLoads(ResourceLoadQueue& queue)
	{
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		while (queue.GetPendingCount() != 0)
		{
			Check(std::chrono::steady_clock::now() < deadline, "Mesh loading timed out");
			queue.Pump();
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	}
} // namespace

void TestConcurrentResourceLoads()
{
	using namespace NeneEngine;
	using namespace std::chrono_literals;
	struct TestResource {};
	static std::atomic<unsigned> loadCount{0};
	auto& resources = ResourceManager::GetInstance();
	resources.RegisterLoader<TestResource>([](const std::string&)
	{
		++loadCount;
		std::this_thread::sleep_for(10ms);
		return TestResource{};
	});

	eastl::array<ResourceManager::ResourcePtr<TestResource>, 8> loaded{};
	eastl::array<JobHandle, loaded.size()> jobsToLoad;
	std::atomic<size_t> completed{0};
	size_t completedBeforeVerify = 0;
	JobSystem jobs;
	jobs.Initialize(1);
	const auto verify = jobs.CreateParallelFor("Verify cached resource", 1, 1, [&](uint32_t, uint32_t)
	{
		completedBeforeVerify = completed.load();
	});
	for (size_t index = 0; index < loaded.size(); ++index)
	{
		jobsToLoad[index] = jobs.CreateParallelFor("Load shared resource", 1, 1, [&, index](uint32_t, uint32_t)
		{
			loaded[index] = resources.Load<TestResource>("duplicate-load-fixture");
			++completed;
		});
		Check(jobs.AddDependency(verify, jobsToLoad[index]), "Could not register a resource load dependency");
	}
	for (const auto& job : jobsToLoad)
		Check(jobs.Submit(job), "Could not submit a resource load job");
	for (const auto& job : jobsToLoad)
		jobs.Wait(job);
	jobs.Wait(verify);
	Check(completedBeforeVerify == loaded.size(), "The dependent job must run after every resource request");
	Check(loadCount == 1, "Parallel requests must call the loader once");
	Check(loaded.front() && eastl::all_of(loaded.begin(), loaded.end(),
	                                      [&](const auto& result) { return result == loaded.front(); }),
	      "Parallel requests must receive the same cached resource");
}

void TestAsyncMeshGeometry()
{
	using namespace NeneEngine;
	ResourceManager::GetInstance().RegisterLoader<ImportedModel>(LoadMeshPartsFromFile);
	const std::string path = NENE_TEST_FIXTURE_DIR "/translated-mesh-parts.gltf";
	const std::string relativePath = "tests/fixtures/translated-mesh-parts.gltf";
	TestRenderer renderer;
	TestRenderer otherRenderer;
	JobSystem jobs;
	jobs.Initialize(1);
	ResourceLoadQueue queue(jobs);
	SceneAssetResolver resolver(&queue);
	const auto skin = renderer.ResolveSkinGeometry({}, queue);
	Check(!renderer.SupportsSkinGeometry() && skin.state == ResourceLoadState::Failed && !skin.geometry &&
	          queue.GetPendingCount() == 0,
	      "An adapter without skin support must reject the request without queueing work");

	const auto model = resolver.Model(relativePath);
	Check(model == resolver.Model(path), "Relative and absolute paths must share one model entry");
	Check(resolver.Mesh(relativePath, 0, renderer).IsValid() && queue.GetPendingCount() == 1,
	      "Mesh lookup during import must reuse the pending model job");

	const auto geometry = [&](int part) { return resolver.ResolveGeometry(path, part, PrimitiveType::Cube, renderer); };
	const auto placeholder = geometry(0);
	Check(placeholder.state == ResourceLoadState::Loading && placeholder.mesh.IsValid() &&
	          !placeholder.mesh.localBounds,
	      "CPU loading must use a placeholder with unknown bounds");
	FinishLoads(queue);
	Check(model->state == ResourceLoadState::Ready && model->resource,
	      "The shared model job must publish the imported resource");

	const auto pendingFirst = geometry(0);
	const auto pendingSecond = geometry(1);
	Check(pendingFirst.state == ResourceLoadState::Loading && !pendingFirst.mesh.localBounds &&
	          pendingSecond.state == ResourceLoadState::Loading && !pendingSecond.mesh.localBounds &&
	          pendingFirst.mesh.meshId == placeholder.mesh.meshId && pendingSecond.mesh.meshId == placeholder.mesh.meshId,
	      "Neither part may publish bounds before its GPU upload");
	FinishLoads(queue);

	const auto first = geometry(0);
	const auto second = resolver.Resolve(path, 1, {}, {}, PrimitiveType::Cube, renderer);
	Check(first.state == ResourceLoadState::Ready && first.mesh.localBounds && first.mesh.meshId != placeholder.mesh.meshId &&
	          second.meshState == ResourceLoadState::Ready && second.localBounds && second.meshId != first.mesh.meshId &&
	          first.mesh.localBounds->min.x != second.localBounds->min.x,
	      "Completing both uploads must publish each part's own mesh and bounds");

	Check(resolver.Mesh(relativePath, 0, renderer).meshId == first.mesh.meshId && queue.GetPendingCount() == 0,
	      "Relative and absolute mesh paths must reuse the same upload in one GPU domain");
	resolver.Mesh(relativePath, 0, otherRenderer);
	Check(queue.GetPendingCount() == 1, "The same mesh part must upload separately in another GPU domain");
	FinishLoads(queue);
	const auto other = resolver.ResolveGeometry(path, 0, PrimitiveType::Cube, otherRenderer);
	Check(other.state == ResourceLoadState::Ready && other.mesh.localBounds && otherRenderer.uploadAttempts == 1 &&
	          renderer.uploadAttempts == 2 && queue.GetPendingCount() == 0,
	      "Each GPU domain must reuse its own uploads for both spellings of the path");

	renderer.rejectUpload = true;
	Check(geometry(-1).state == ResourceLoadState::Loading && geometry(99).state == ResourceLoadState::Loading,
	      "Both mesh requests must start loading");
	FinishLoads(queue);
	const auto failedUpload = geometry(-1);
	const auto invalidPart = geometry(99);
	Check(failedUpload.state == ResourceLoadState::Failed && !failedUpload.mesh.IsValid() && !failedUpload.mesh.localBounds &&
	          invalidPart.state == ResourceLoadState::Failed && !invalidPart.mesh.localBounds,
	      "A failed upload or invalid part must have unknown bounds");
	resolver.RetryFailed();
	renderer.rejectUpload = false;
	const auto retry = geometry(-1);
	Check(retry.state == ResourceLoadState::Loading && !retry.mesh.localBounds,
	      "Retry must return to loading with unknown bounds");
	FinishLoads(queue);
	const auto merged = geometry(-1);
	Check(merged.state == ResourceLoadState::Ready && merged.mesh.localBounds &&
	          merged.mesh.localBounds->min == glm::vec3(11, 3, 4) && merged.mesh.localBounds->max == glm::vec3(28, 9, 9),
	      "A successful retry must publish the merged model bounds");

	const auto missing = [&]()
	{
		return resolver.ResolveGeometry(path + ".missing", -1, PrimitiveType::Cube, renderer);
	};
	Check(missing().state == ResourceLoadState::Loading, "Import must start asynchronously");
	FinishLoads(queue);
	const auto failedImport = missing();
	Check(failedImport.state == ResourceLoadState::Failed && !failedImport.mesh.IsValid() && !failedImport.mesh.localBounds,
	      "An import failure must have unknown bounds");
}

void TestAsyncVisibilityBounds()
{
	using namespace NeneEngine;
	using namespace NeneEngine::ECS;
	ResourceManager::GetInstance().RegisterLoader<ImportedModel>(LoadMeshPartsFromFile);
	const std::string path = NENE_TEST_FIXTURE_DIR "/translated-mesh-parts.gltf";
	TestRenderer firstRenderer;
	TestRenderer secondRenderer;
	IRenderAdapter* renderers[] = {&firstRenderer, &secondRenderer};
	JobSystem jobs;
	jobs.Initialize(1);
	ResourceLoadQueue queue(jobs);
	SceneAssetResolver resolver(&queue);
	World world;
	const auto sync = [&] { world.SyncVisibility(&resolver, renderers); };
	const auto& visibility = world.GetVisibilityRegistry();
	const auto hasUnknownBounds = [&](Entity entity)
	{
		const auto* bounds = visibility.FindBounds(entity);
		return bounds != nullptr && !*bounds;
	};
	const auto hasBounds = [&](Entity entity, const glm::vec3& expectedMin)
	{
		const auto* bounds = visibility.FindBounds(entity);
		return bounds != nullptr && *bounds && (*bounds)->min == expectedMin;
	};
	const auto create = [&]
	{
		const Entity entity = world.CreateEntity();
		world.AddComponent<TransformComponent>(entity);
		auto& mesh = world.AddComponent<MeshRendererComponent>(entity);
		mesh.meshPath = path;
		mesh.meshPart = 0;
		return entity;
	};
	const auto selectPart = [&](Entity entity, int part)
	{
		world.GetRegistry().patch<MeshRendererComponent>(entity, [part](auto& mesh) { mesh.meshPart = part; });
	};
	const Entity first = create();
	const Entity second = create();
	sync();
	Check(hasUnknownBounds(first) && hasUnknownBounds(second), "Pending imports must have unknown bounds");
	FinishLoads(queue);
	sync();

	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (firstRenderer.uploadAttempts + secondRenderer.uploadAttempts == 0)
	{
		Check(std::chrono::steady_clock::now() < deadline, "First adapter upload timed out");
		queue.Pump(1);
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	sync();
	Check(firstRenderer.uploadAttempts + secondRenderer.uploadAttempts == 1 && hasUnknownBounds(first),
	      "One adapter completing early must not publish bounds while another shows a placeholder");
	CameraComponent camera;
	const glm::vec3 origin{0.0f};
	const VisibilityCamera query(camera.GetProjectionMatrix() * camera.GetViewMatrix(origin), origin,
	                             camera.forward, camera.farPlane);
	eastl::vector<Entity> visible;
	visibility.QueryVisible(query, visible);
	Check(visible.size() == 2, "The shared visibility set must still include both placeholder candidates");

	FinishLoads(queue);
	sync();
	const glm::vec3 firstPartMin{11.0f, 3.0f, 4.0f};
	Check(hasBounds(first, firstPartMin) && hasBounds(second, firstPartMin) && firstRenderer.uploadAttempts == 1 &&
	          secondRenderer.uploadAttempts == 1,
	      "Both adapters must share one mesh request per part and publish the bounds to all matching entities");
	visibility.QueryVisible(query, visible);
	Check(visible.empty(), "Known imported bounds must allow the camera to cull the mesh");

	secondRenderer.rejectUpload = true;
	selectPart(first, 1);
	sync();
	Check(hasUnknownBounds(first) && hasBounds(second, firstPartMin),
	      "A geometry change must discard only the switched entity's old bounds");
	FinishLoads(queue);
	sync();
	Check(hasUnknownBounds(first), "Failed geometry must remain a candidate with unknown bounds");

	secondRenderer.rejectUpload = false;
	resolver.RetryFailed();
	sync();
	Check(hasUnknownBounds(first), "Retry must keep bounds unknown while the replacement uploads");
	FinishLoads(queue);
	sync();
	Check(hasBounds(first, {26.0f, 6.0f, 9.0f}) && hasBounds(second, firstPartMin) &&
	          firstRenderer.uploadAttempts == 2 && secondRenderer.uploadAttempts == 3,
	      "Retry must recover the failed part without reuploading successful meshes");

	selectPart(first, -1);
	selectPart(second, -1);
	sync();
	world.DestroyEntity(first);
	sync();
	Check(visibility.FindBounds(first) == nullptr && hasUnknownBounds(second),
	      "An entity deleted while its mesh is loading must leave no visibility entry");
	World prepared;
	const Entity replacement = prepared.GetRegistry().create(second);
	Check(replacement == second, "The new scene must reuse the old scene's handle for this regression");
	prepared.AddComponent<TransformComponent>(replacement).position.z = -5.0f;
	prepared.AddComponent<MeshRendererComponent>(replacement);
	world.SwapSceneRegistry(prepared);
	FinishLoads(queue);
	sync();
	Check(visibility.Size() == 1 && hasBounds(replacement, {-0.5f, -0.5f, -5.0f}),
	      "An old scene's completed load must not overwrite the current scene's bounds");

	namespace fs = std::filesystem;
	const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
	const auto root = fs::temp_directory_path() /
	                  ("nene-visibility-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(stamp));
	struct TemporaryWorkingDirectory
	{
		fs::path original;
		fs::path root;
		~TemporaryWorkingDirectory()
		{
			std::error_code error;
			fs::current_path(original, error);
			fs::remove_all(root, error);
		}
	};
	const auto original = fs::current_path();
	Check(fs::create_directory(root), "Could not create an isolated asset root");
	const TemporaryWorkingDirectory workingDirectory{original, root};
	const auto nearer = root / "nearer";
	fs::create_directory(nearer);
	const std::string relativePath = root.filename().string() + ".gltf";
	const auto originalAsset = root / relativePath;
	const auto preferredAsset = nearer / relativePath;
	fs::copy_file(PathFromUtf8(path), originalAsset);
	fs::current_path(nearer);

	world.GetRegistry().patch<TransformComponent>(replacement, [](auto& transform) { transform.position = {}; });
	world.GetRegistry().patch<MeshRendererComponent>(replacement, [&](auto& mesh)
	{
		mesh.meshPath = relativePath;
		mesh.meshPart = 0;
	});
	const auto finishGeometry = [&]
	{
		FinishLoads(queue);
		sync();
		FinishLoads(queue);
		sync();
	};
	sync();
	finishGeometry();
	const auto originalMesh = resolver.Mesh(relativePath, 0, firstRenderer);
	Check(originalMesh.IsValid() && hasBounds(replacement, firstPartMin),
	      "The parent asset must supply the initial mesh and visibility bounds");

	const auto originalModel = resolver.Model(relativePath);
	const auto initialPathRevision = resolver.GetPathRevision();
	for (unsigned key = 0; key < 4096; ++key)
	{
		std::string alias;
		for (unsigned bit = 0; bit < 12; ++bit) alias += (key & (1u << bit)) ? ".//" : "./";
		Check(resolver.Model(alias + relativePath) == originalModel, "Aliases must reuse the resolved model");
	}
	const std::string overflowPath = "./" + relativePath;
	Check(resolver.Model(overflowPath) == originalModel && !resolver.IsMeshPathStable(overflowPath) &&
	          resolver.GetPathRevision() == initialPathRevision,
	      "New keys beyond the cache limit must stay uncached without invalidating existing bindings");
	const Entity overflow = create();
	world.GetRegistry().patch<MeshRendererComponent>(overflow, [&](auto& mesh) { mesh.meshPath = overflowPath; });
	sync();
	Check(resolver.Mesh(overflowPath, 0, firstRenderer).meshId == originalMesh.meshId &&
	          hasUnknownBounds(overflow),
	      "An uncached path must keep conservative bounds even when its mesh is ready");

	std::ifstream fixture(originalAsset);
	std::string contents{std::istreambuf_iterator<char>(fixture), std::istreambuf_iterator<char>()};
	const auto translation = contents.find("[10, 2, 3]");
	Check(translation != std::string::npos, "The fixture must contain the first part's translation");
	contents.replace(translation, std::string_view("[10, 2, 3]").size(), "[40, 2, 3]");
	std::ofstream output(preferredAsset);
	output << contents;
	output.close();
	Check(output.good(), "Could not write the higher-priority fixture");

	auto editorResolver = resolver;
	SceneAssetResolver independent(&queue);
	Check(editorResolver.Model(relativePath) == originalModel &&
	          independent.Model(relativePath) != originalModel &&
	          !resolver.IsMeshPathStable(overflowPath),
	      "Copies retain the same positive entry while independent resolvers select the new file");
	sync();
	Check(hasBounds(replacement, firstPartMin) && hasUnknownBounds(overflow) &&
	          resolver.Model(overflowPath) == resolver.Model(GenericPathToUtf8(preferredAsset)),
	      "A changed source beyond the limit must resolve without stale bounds or eviction");
	world.DestroyEntity(overflow);
	const auto pathRevision = resolver.GetPathRevision();
	const auto retryRevision = resolver.GetRetryRevision();
	editorResolver.RetryFailed();
	Check(resolver.GetPathRevision() == pathRevision + 1 && resolver.GetRetryRevision() == retryRevision + 1,
	      "Refresh through the editor copy must advance both shared revisions exactly once");
	sync();
	Check(hasUnknownBounds(replacement), "Refresh must discard old bounds before the new geometry is ready");
	finishGeometry();
	const auto preferredMesh = resolver.Mesh(relativePath, 0, firstRenderer);
	Check(preferredMesh.IsValid() && preferredMesh.meshId != originalMesh.meshId &&
	          preferredMesh.meshId == resolver.Mesh(GenericPathToUtf8(preferredAsset), 0, firstRenderer).meshId &&
	          hasBounds(replacement, {41.0f, 3.0f, 4.0f}),
	      "The higher-priority file must supply both the selected mesh and its new visibility bounds");

	const auto firstUploads = firstRenderer.uploadAttempts;
	const auto secondUploads = secondRenderer.uploadAttempts;
	editorResolver.RetryFailed();
	sync();
	sync();
	Check(queue.GetPendingCount() == 0 && firstRenderer.uploadAttempts == firstUploads &&
	          secondRenderer.uploadAttempts == secondUploads && hasBounds(replacement, {41.0f, 3.0f, 4.0f}),
	      "Refreshing the same source must reuse ready meshes and restore their bounds");

	fs::current_path(root);
	editorResolver.UpdatePathContext();
	sync();
	Check(resolver.Mesh(relativePath, 0, firstRenderer).meshId == originalMesh.meshId &&
	          hasBounds(replacement, firstPartMin),
	      "A working-directory change must update the chosen mesh and its bounds in the same synchronization");
	fs::current_path(nearer);
	resolver.UpdatePathContext();
	sync();
	Check(hasBounds(replacement, {41.0f, 3.0f, 4.0f}), "Returning to the nearer root must restore its bounds");
	fs::remove(preferredAsset);
	editorResolver.RetryFailed();
	sync();
	Check(resolver.Mesh(relativePath, 0, firstRenderer).meshId == originalMesh.meshId &&
	          hasBounds(replacement, firstPartMin),
	      "Refresh after deleting the preferred file must restore the original mesh and bounds");

	const auto latePath = root.filename().string() + "/late.gltf";
	fs::create_directory((nearer / latePath).parent_path());
	const auto missingModel = resolver.Model(latePath);
	FinishLoads(queue);
	Check(missingModel->state == ResourceLoadState::Failed && !resolver.IsMeshPathStable(latePath),
	      "A missing model must not create a positive path entry");
	fs::copy_file(originalAsset, nearer / latePath);
	Check(!resolver.IsMeshPathStable(latePath) && resolver.Model(latePath) == missingModel &&
	          resolver.IsMeshPathStable(latePath),
	      "The path search must see a file that appears after a miss even before retrying its failed import");
	resolver.RetryFailed();
	const auto nearModel = resolver.Model(latePath);
	Check(nearModel != missingModel && nearModel->state == ResourceLoadState::Loading &&
	          nearModel == resolver.Model(GenericPathToUtf8(nearer / latePath)) && queue.GetPendingCount() == 1,
	      "Retry must enqueue one job for the newly available file");
	fs::create_directory((root / latePath).parent_path());
	fs::copy_file(originalAsset, root / latePath);
	fs::current_path(root);
	editorResolver.UpdatePathContext();
	const auto farModel = resolver.Model(latePath);
	Check(farModel != nearModel && queue.GetPendingCount() == 2,
	      "Invalidating during loading must enqueue the new source without canceling the old job");
	FinishLoads(queue);
	Check(nearModel->state == ResourceLoadState::Ready && farModel->state == ResourceLoadState::Ready &&
	          resolver.Model(latePath) == farModel && queue.GetPendingCount() == 0,
	      "A stale completion must not replace the model selected after invalidation");
}
