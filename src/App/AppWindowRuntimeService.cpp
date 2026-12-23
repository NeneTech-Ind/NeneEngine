// AppWindowRuntimeService.cpp

#include "App/AppWindowRuntimeService.h"

#include "App/AppInputBindings.h"
#include "Core/NeneLogger.h"
#include "Core/Profiler.h"
#include "ECS/Components/CameraComponent.h"
#include "ECS/Components/SkinnedMeshComponent.h"
#include "ECS/Components/TagComponent.h"
#include "ECS/RenderSettings.h"
#include "ECS/Systems/CameraControllerSystem.h"
#include "ECS/Systems/AnimationPlaybackSystem.h"
#include "ECS/Systems/DebugDrawControlSystem.h"
#include "ECS/World.h"
#include "Graphics/Backend/ScopedRenderDebugGroup.h"

#include <chrono>
#include <cstdlib>
#include <format>
#include <string_view>

namespace NeneEngine
{
	namespace
	{
		bool CanRender(const AppWindowContext& context)
		{
			return context.window && !context.window->ShouldClose() && !context.window->IsMinimized() &&
			       context.renderer && context.renderSystem;
		}
	}

	AppWindowRuntimeService::~AppWindowRuntimeService()
	{
		Shutdown();
	}

	bool AppWindowRuntimeService::Initialize(const AppConfig& config, ECS::World& world,
	                                         ECS::Entity primaryCameraEntity, uint32_t width, uint32_t height)
	{
		Shutdown();
		m_world = &world;
		const char* forceCpu = std::getenv("NENE_FORCE_CPU_SKINNING");
		m_forceCpuSkinning = forceCpu && std::string_view(forceCpu) == "1";

		if (config.windows.empty())
		{
			NENE_LOG_ERROR("Init failed: app config does not contain any windows");
			return false;
		}

		size_t mainWindowCount = 0;
		for (const auto& windowConfig : config.windows)
		{
			if (windowConfig.isMain) ++mainWindowCount;
		}

		if (mainWindowCount == 0)
		{
			NENE_LOG_ERROR("Init failed: no main window defined in config");
			return false;
		}

		if (mainWindowCount > 1)
			NENE_LOG_WARN("App config: multiple windows marked as main, only the first one will control the primary "
			              "camera");

		const size_t secondaryWindowCount = config.windows.size() - 1;
		m_windows.reserve(config.windows.size());

		const auto secondaryCameraEntities = m_secondaryCameraFactory.CreateAdditionalWindowCameras(
		    world, primaryCameraEntity, secondaryWindowCount, width, height);

		const auto rollbackInitialization = [&]()
		{
			for (const ECS::Entity entity : secondaryCameraEntities)
			{
				world.DestroyEntity(entity);
			}
			Shutdown();
		};

		size_t secondaryCameraIndex = 0;
		bool mainWindowCreated = false;

		for (const auto& windowConfig : config.windows)
		{
			ECS::Entity cameraEntity = primaryCameraEntity;
			bool isMainWindow = false;
			if (windowConfig.isMain && !mainWindowCreated)
			{
				mainWindowCreated = true;
				isMainWindow = true;
			}
			else
			{
				if (secondaryCameraIndex >= secondaryCameraEntities.size())
				{
					NENE_LOG_ERROR("Init failed: not enough secondary cameras for configured windows");
					rollbackInitialization();
					return false;
				}

				cameraEntity = secondaryCameraEntities[secondaryCameraIndex++];
			}

			if (!CreateWindowContext(windowConfig.width, windowConfig.height, windowConfig.title, cameraEntity,
			                         isMainWindow))
			{
				rollbackInitialization();
				return false;
			}
		}

		return true;
	}

	void AppWindowRuntimeService::Shutdown()
	{
		for (auto& windowContext : m_windows)
		{
			if (!windowContext.window) continue;

			windowContext.window->SetMessageHook(nullptr);
			windowContext.window->SetSizeMoveHandler(nullptr);

			if (windowContext.resizeHandle.IsValid())
			{
				windowContext.window->OnResized().Remove(windowContext.resizeHandle);
				windowContext.resizeHandle.Reset();
			}
		}

		m_appSystems.clear();
		m_visibilityRenderers.clear();
		m_windows.clear();
		m_world = nullptr;
	}

	bool AppWindowRuntimeService::CreateWindowContext(uint32_t width, uint32_t height, const std::string& title,
	                                                  ECS::Entity cameraEntity, bool isMain)
	{
		auto windowContext = m_windowContextFactory.Create(width, height, title, cameraEntity, isMain);
		if (!windowContext.has_value()) return false;

		const size_t windowIndex = m_windows.size();
		windowContext->resizeHandle =
		    windowContext->window->OnResized().AddLambda([this, windowIndex](uint32_t newWidth, uint32_t newHeight)
		                                                 { HandleWindowResize(windowIndex, newWidth, newHeight); });
		windowContext->window->SetSizeMoveHandler(
		    [this](SizeMoveEvent event)
		    {
			    if (m_sizeMoveHandler != nullptr) (*m_sizeMoveHandler)(event);
		    });

		m_windows.push_back(std::move(*windowContext));
		auto& storedWindowContext = m_windows.back();
		AddAppSystem(eastl::make_unique<ECS::CameraControllerSystem>(storedWindowContext.inputManager, cameraEntity));
		AddAppSystem(eastl::make_unique<ECS::DebugDrawControlSystem>(storedWindowContext.inputManager));

		const IWindow& window = *storedWindowContext.window;
		HandleWindowResize(windowIndex, window.GetWidth(), window.GetHeight());
		return true;
	}

	void AppWindowRuntimeService::AddAppSystem(eastl::unique_ptr<ECS::ISystem> system)
	{
		m_appSystems.push_back(std::move(system));
	}

	bool AppWindowRuntimeService::IsMainWindowClosed() const
	{
		for (const auto& windowContext : m_windows)
		{
			if (windowContext.isMain) return !windowContext.window || windowContext.window->ShouldClose();
		}

		return true;
	}

	bool AppWindowRuntimeService::AreAllWindowsMinimized() const
	{
		bool hasOpenWindow = false;
		for (const auto& windowContext : m_windows)
		{
			if (!windowContext.window || windowContext.window->ShouldClose()) continue;
			if (!windowContext.window->IsMinimized()) return false;
			hasOpenWindow = true;
		}

		return hasOpenWindow;
	}

	void AppWindowRuntimeService::ApplyRuntimeConfig(const AppConfig& config)
	{
		m_vsync = config.window.vsync;
		for (size_t index = 0; index < m_windows.size(); ++index)
		{
			auto& windowContext = m_windows[index];
			const std::string managerName = "window input manager[" + std::to_string(index) + "]";
			ApplyInputBindings(windowContext.inputManager, config.input, managerName);
			if (windowContext.renderer) windowContext.renderer->SetClearColor(config.window.backgroundColor);
		}
	}

	void AppWindowRuntimeService::HandleWindowResize(size_t windowIndex, uint32_t width, uint32_t height)
	{
		if (windowIndex >= m_windows.size()) return;

		if (width == 0 || height == 0)
		{
			NENE_LOG_WARN("Application resize ignored for window {} with invalid size {}x{}", windowIndex, width,
			              height);
			return;
		}

		auto& windowContext = m_windows[windowIndex];
		if (windowContext.renderer) windowContext.renderer->Resize(width, height);

		if (m_world != nullptr && !(windowContext.isMain && windowContext.imguiBackend))
		{
			if (auto* camera = m_world->GetComponent<ECS::CameraComponent>(windowContext.cameraEntity))
				camera->aspectRatio = static_cast<float>(width) / static_cast<float>(height);
		}

		NENE_LOG_INFO("Window '{}' resized to {}x{}", windowContext.title, width, height);
	}

	void AppWindowRuntimeService::PumpWindowMessages(const IWindow::SizeMoveHandler& sizeMoveHandler)
	{
		struct ClearHandlerOnExit
		{
			const IWindow::SizeMoveHandler*& handler;
			~ClearHandlerOnExit() { handler = nullptr; }
		};
		m_sizeMoveHandler = &sizeMoveHandler;
		const ClearHandlerOnExit clearHandler{m_sizeMoveHandler};

		for (auto& windowContext : m_windows)
		{
			if (windowContext.window && !windowContext.window->ShouldClose()) windowContext.window->PumpMessages();
		}
	}

	void AppWindowRuntimeService::WaitForWindowMessages(uint32_t timeoutMs)
	{
		for (auto& windowContext : m_windows)
		{
			if (!windowContext.window || windowContext.window->ShouldClose()) continue;

			windowContext.window->WaitForMessages(timeoutMs);
			return;
		}
	}

	void AppWindowRuntimeService::UpdateInputManagers()
	{
		for (auto& windowContext : m_windows)
		{
			if (windowContext.window) windowContext.inputManager.UpdateState();
		}
	}

	void AppWindowRuntimeService::UpdateWindowSystems(float deltaTime)
	{
		if (m_world == nullptr) return;
		for (auto& system : m_appSystems) system->Update(*m_world, deltaTime);
		PrepareSkinning(false);
	}

	void AppWindowRuntimeService::PrepareSkinning(bool finalize)
	{
		auto& context = m_world->GetRegistry().ctx();
		auto* settings = context.find<ECS::SkinningSettings>();
		if (!settings && !m_forceCpuSkinning)
			settings = &context.emplace<ECS::SkinningSettings>(ECS::SkinningSettings{ECS::SkinningMode::Auto});
		if (!settings || (settings->mode == ECS::SkinningMode::ForceCPU && !settings->hasGpuSelection)) return;
		m_skinRenderers.clear();
		for (const auto& context : m_windows)
			if (CanRender(context)) m_skinRenderers.push_back(context.renderer.get());
		ECS::AnimationPlaybackSystem::PrepareSkinning(
		    *m_world, m_assets, m_loads, {m_skinRenderers.data(), m_skinRenderers.size()}, finalize);
	}

	void AppWindowRuntimeService::UpdateAssetPathContext()
	{
		if (m_assets) m_assets->UpdatePathContext();
	}

	void AppWindowRuntimeService::SyncSceneVisibility()
	{
		if (m_world == nullptr) return;
		// Window configuration and material readiness may have changed after the world update.
		PrepareSkinning(true);

		m_visibilityRenderers.clear();
		for (const auto& window : m_windows)
			if (window.renderer && window.window && !window.window->ShouldClose())
				m_visibilityRenderers.push_back(window.renderer.get());
		m_world->SyncVisibility(m_assets, m_visibilityRenderers);
	}

	void AppWindowRuntimeService::Render(bool allowVsync)
	{
		if (m_world == nullptr) return;

		size_t lastRenderedIndex = m_windows.size();
		for (size_t index = 0; index < m_windows.size(); ++index)
		{
			if (CanRender(m_windows[index])) lastRenderedIndex = index;
		}

		auto& diagnostics = m_world->GetRegistry().ctx().emplace<ECS::RenderFrameStats>();
		++diagnostics.frameNumber;
		diagnostics.views.clear();
		diagnostics.views.reserve(m_windows.size());

		for (size_t index = 0; index < m_windows.size(); ++index)
		{
			auto& windowContext = m_windows[index];
			auto& view = diagnostics.views.emplace_back();
			view.cameraEntity = windowContext.cameraEntity;
			view.windowTitle = windowContext.title;
			view.isMain = windowContext.isMain;
			if (const auto* tag = m_world->GetComponent<ECS::TagComponent>(windowContext.cameraEntity))
				view.cameraName = tag->name;
			if (!windowContext.window || windowContext.window->ShouldClose())
			{
				view.state = ECS::RenderViewState::Closed;
				continue;
			}
			if (windowContext.window->IsMinimized())
			{
				view.state = ECS::RenderViewState::Minimized;
				continue;
			}
			if (!CanRender(windowContext)) continue;

			NENE_PROFILE_SCOPE("Render Camera");
			const std::string markerName = std::format(
			    "Render: {} camera | {} | {}", view.isMain ? "Main" : "Secondary", view.cameraName, view.windowTitle);
			NENE_PROFILE_ZONE_TEXT(markerName.data(), markerName.size());
			{
				ScopedRenderDebugGroup cameraGroup(*windowContext.renderer, markerName.c_str());
				const auto renderStarted = std::chrono::steady_clock::now();
				windowContext.renderer->BeginFrame();
				windowContext.renderSystem->Render(*m_world);
				windowContext.renderer->EndFrame();
				view.renderCpuMs =
				    std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - renderStarted).count();
				view.preparation = windowContext.renderSystem->GetStats();
				view.submission = windowContext.renderer->GetRenderSubmissionStats();
				view.state = !view.preparation.hasCamera ? ECS::RenderViewState::MissingCamera
				             : view.submission.completed ? ECS::RenderViewState::Rendered
				                                         : ECS::RenderViewState::Unavailable;
				if (windowContext.imguiBackend) windowContext.imguiBackend->Render();
			}
			{
				NENE_PROFILE_SCOPE("Present");
				windowContext.renderer->Present(allowVsync && m_vsync && index == lastRenderedIndex ? 1u : 0u);
			}
		}
	}

	void AppWindowRuntimeService::EndFrameInputs()
	{
		for (auto& windowContext : m_windows)
		{
			if (windowContext.window) windowContext.window->GetInput().EndFrame();
		}
	}

	void AppWindowRuntimeService::UpdateFrameStatsText(const std::string& statsText)
	{
		for (auto& windowContext : m_windows)
		{
			if (windowContext.window && !windowContext.window->ShouldClose())
				windowContext.window->SetTitleSuffix(statsText);
		}
	}

	InputDevice* AppWindowRuntimeService::GetFocusedInput()
	{
		for (auto& windowContext : m_windows)
		{
			if (!windowContext.window || windowContext.window->ShouldClose()) continue;

			InputDevice& input = windowContext.window->GetInput();
			if (input.IsFocused()) return &input;
		}

		return nullptr;
	}

	const InputDevice* AppWindowRuntimeService::GetFocusedInput() const
	{
		for (const auto& windowContext : m_windows)
		{
			if (!windowContext.window || windowContext.window->ShouldClose()) continue;

			const InputDevice& input = windowContext.window->GetInput();
			if (input.IsFocused()) return &input;
		}

		return nullptr;
	}

	IImGuiBackend* AppWindowRuntimeService::GetMainImGuiBackend()
	{
		AppWindowContext* mainWindow = FindMainWindow();
		return mainWindow != nullptr ? mainWindow->imguiBackend.get() : nullptr;
	}

	IWindow* AppWindowRuntimeService::GetMainWindow()
	{
		AppWindowContext* mainWindow = FindMainWindow();
		return mainWindow != nullptr ? mainWindow->window.get() : nullptr;
	}

	IRenderAdapter* AppWindowRuntimeService::GetMainRenderer()
	{
		AppWindowContext* mainWindow = FindMainWindow();
		return mainWindow != nullptr ? mainWindow->renderer.get() : nullptr;
	}

	InputDevice* AppWindowRuntimeService::GetMainWindowInput()
	{
		AppWindowContext* mainWindow = FindMainWindow();
		return mainWindow != nullptr && mainWindow->window ? &mainWindow->window->GetInput() : nullptr;
	}

	void AppWindowRuntimeService::SetMainWindowCloseRequestHandler(IWindow::CloseRequestHandler handler)
	{
		AppWindowContext* mainWindow = FindMainWindow();
		if (mainWindow != nullptr && mainWindow->window) mainWindow->window->SetCloseRequestHandler(std::move(handler));
	}

	ECS::Entity AppWindowRuntimeService::GetMainCameraEntity()
	{
		AppWindowContext* mainWindow = FindMainWindow();
		return mainWindow != nullptr ? mainWindow->cameraEntity : ECS::NullEntity;
	}

	eastl::vector<ECS::Entity> AppWindowRuntimeService::GetWindowCameraEntities() const
	{
		eastl::vector<ECS::Entity> cameras;
		cameras.reserve(m_windows.size());
		for (const auto& window : m_windows)
			if (window.cameraEntity != ECS::NullEntity) cameras.push_back(window.cameraEntity);
		return cameras;
	}

	AppWindowContext* AppWindowRuntimeService::FindMainWindow()
	{
		for (auto& windowContext : m_windows)
		{
			if (windowContext.isMain) return &windowContext;
		}

		return nullptr;
	}

	eastl::vector<IRenderAdapter*> AppWindowRuntimeService::GetRenderers() const
	{
		eastl::vector<IRenderAdapter*> renderers;
		renderers.reserve(m_windows.size());
		for (const auto& windowContext : m_windows)
		{
			if (windowContext.renderer) renderers.push_back(windowContext.renderer.get());
		}

		return renderers;
	}

} // namespace NeneEngine
