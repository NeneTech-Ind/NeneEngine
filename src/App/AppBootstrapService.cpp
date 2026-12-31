// AppBootstrapService.cpp

#include "App/AppBootstrapService.h"
#include "SplashScreen.h"

#include "App/AppRuntimeConfigService.h"
#include "App/AppWindowRuntimeService.h"
#include "App/DemoBootstrapRunner.h"
#include "App/NeneEngineApp.h"
#include "BuildInfo.h"
#include "Core/JobSystem.h"
#include "Core/NeneLogger.h"
#include "Core/ResourceManager.h"
#include "ECS/Components/CameraComponent.h"
#include "ECS/Components/TagComponent.h"
#include "ECS/Events/CollisionEvent.h"
#include "ECS/Systems/AnimationPlaybackSystem.h"
#include "ECS/Systems/MovementSystem.h"
#include "ECS/Systems/PhysicsSystem.h"
#include "ECS/Systems/PlayerControllerSystem.h"
#include "ECS/Systems/PrimitiveControlSystem.h"
#include "ECS/Systems/ScriptSystem.h"
#include "ECS/Systems/SocketAttachmentSystem.h"
#include "GameStates/GameStateMachine.h"
#include "GameStates/PlayState.h"
#include "Graphics/Loaders/ResourceLoaderRegistration.h"
#include "Scene/DemoScene.h"

namespace NeneEngine
{
	namespace
	{
		ECS::Entity FindPrimaryCameraEntity(const ECS::World& world)
		{
			const auto cameraView = world.GetRegistry().view<const ECS::CameraComponent>();
			for (auto entity : cameraView)
			{
				const auto& camera = cameraView.get<ECS::CameraComponent>(entity);
				if (camera.isPrimary) return entity;
			}

			return ECS::NullEntity;
		}

		std::string DescribeEntity(const ECS::World& world, ECS::Entity entity)
		{
			const auto* tag = world.GetRegistry().try_get<ECS::TagComponent>(entity);
			if (tag != nullptr && !tag->name.empty()) return tag->name;
			return "Entity#" + std::to_string(entt::to_integral(entity));
		}

		void SubscribeCollisionLogger(ECS::World& world)
		{
			world.GetEventBus().Subscribe<ECS::CollisionEvent>(
			    [&world](const ECS::CollisionEvent& event)
			    {
				    NENE_LOG_DEBUG(
				        "Collision: '{}' <-> '{}' at ({:.2f}, {:.2f}, {:.2f}), normal ({:.2f}, {:.2f}, {:.2f})",
				        DescribeEntity(world, event.entityA), DescribeEntity(world, event.entityB),
				        event.contactPoint.x, event.contactPoint.y, event.contactPoint.z, event.normal.x,
				        event.normal.y, event.normal.z);
			    });
		}
	} // namespace

	bool AppBootstrapService::Initialize(NeneEngineApp& app, JobSystem& jobSystem, GameStateMachine& gameStateMachine,
	                                     ECS::World& world, AppRuntimeConfigService& runtimeConfigService,
	                                     AppWindowRuntimeService& windowRuntimeService,
	                                     ApplyConfigCallback applyRuntimeConfig, const std::filesystem::path& logFilePath,
	                                     uint32_t width, uint32_t height)
	{
		if (!NeneLogger::GetInstance().Initialize(logFilePath, spdlog::level::info, true)) return false;
		NENE_LOG_INFO("===== NeneEngine v{} starting =====", NENEENGINE_VERSION);
		NENE_LOG_INFO("Build ID: {} (commit {})", BuildInfo::kBuildId, BuildInfo::kGitSha);
		app.GetScriptEngine().Initialize(app.GetInputManager(), world, app.GetPrefabLibrary(), app.GetResourceLoads(),
		                                 [&app](std::string_view path) { return app.RequestLevelLoad(path); });
		jobSystem.Initialize();
		RegisterGraphicsResourceLoaders(ResourceManager::GetInstance());

		runtimeConfigService.LoadStartupConfig();
		const AppConfig& appConfig = runtimeConfigService.GetConfig();

		GameStateContext stateContext{app.GetInputManager(), world, gameStateMachine,
		                              [&app]() { app.RequestExit(); }};
		gameStateMachine.PushState(eastl::make_unique<PlayState>(stateContext));

		world.AddSystem(eastl::make_unique<ECS::MovementSystem>(jobSystem));
		world.AddSystem(eastl::make_unique<ECS::PlayerControllerSystem>(app.GetInputManager()));
		world.AddSystem(eastl::make_unique<ECS::PrimitiveControlSystem>(app.GetInputManager()));
		world.AddSystem(eastl::make_unique<ECS::ScriptSystem>(app.GetScriptEngine(), world));
		world.AddSystem(eastl::make_unique<ECS::AnimationPlaybackSystem>(&jobSystem));
		world.AddSystem(eastl::make_unique<ECS::PhysicsSystem>(jobSystem));
		world.AddSystem(eastl::make_unique<ECS::SocketAttachmentSystem>(&app.GetInputManager()));
		SubscribeCollisionLogger(world);
		SplashScreen::SetStage(SplashScreen::Stage::Scene);
		DemoScene::LoadOrCreate(world, app.GetResourceLoads(), width, height);
		NENE_LOG_INFO("Demo scene loaded from {}", DemoScene::GetDefaultScenePath().string());

		const ECS::Entity primaryCameraEntity = FindPrimaryCameraEntity(world);
		if (primaryCameraEntity == ECS::NullEntity)
		{
			NENE_LOG_ERROR("Init failed: no primary camera found after loading scene");
			return false;
		}

		SplashScreen::SetStage(SplashScreen::Stage::Graphics);
		if (!windowRuntimeService.Initialize(appConfig, world, primaryCameraEntity, width, height)) return false;

		SplashScreen::SetStage(SplashScreen::Stage::Assets);
		RunDemoBootstrap(world, windowRuntimeService.GetRenderers(), app.GetResourceLoads());
		applyRuntimeConfig(appConfig);

		NENE_LOG_INFO("Application initialized successfully ({}x{})", width, height);
		return true;
	}

} // namespace NeneEngine
