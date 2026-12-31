// NeneEngineApp.cpp

#include "App/NeneEngineApp.h"
#include "SplashScreen.h"
#include "RunApplication.h"
#include "App/AppConfig.h"
#include "App/AppInputBindings.h"
#include "Core/NeneLogger.h"
#include "Core/PathResolver.h"
#include "Core/Profiler.h"

#include <chrono>
#include <filesystem>
#include <stdexcept>
#include <thread>

namespace NeneEngine
{
	bool RunApplication(bool smokeTestMode)
	{
		SplashScreen splash(!smokeTestMode);
		NeneEngineApp app;
		if (!app.Init()) return false;
		if (!smokeTestMode) app.Run();
		return true;
	}

	NeneEngineApp::NeneEngineApp() = default;

	NeneEngineApp::~NeneEngineApp()
	{
		if (m_running) RequestShutdown();
		m_runtimeLevelLoader.EndPlay();
		m_resourceLoads.Shutdown();
		m_editorLayer.Shutdown();
		m_jobSystem.Shutdown();
		m_gameStateMachine.Clear();
		m_scriptEngine.Shutdown();
		NeneLogger::GetInstance().Shutdown();
	}

	bool NeneEngineApp::Init(uint32_t width, uint32_t height)
	{
		NENE_PROFILE_THREAD_NAME("Main");
		NENE_PROFILE_SCOPE("App Init");

		try
		{
			m_windowRuntimeService.SetAssetResolver(m_sceneAssets, m_resourceLoads);
			m_windowRuntimeService.SetJobSystem(m_jobSystem);
			if (!m_bootstrapService.Initialize(
			        *this, m_jobSystem, m_gameStateMachine, m_world, m_runtimeConfigService, m_windowRuntimeService,
			        [this](const AppConfig& config) { ApplyRuntimeAppConfig(config); }, GetEditorLogPath(),
			        width, height))
				return false;

			SplashScreen::SetStage(SplashScreen::Stage::Shaders);
			if (auto* renderer = m_windowRuntimeService.GetMainRenderer())
			{
				NENE_PROFILE_SCOPE("Default Shader Warmup");
				const std::string shaderPath = "assets/engine/shaders/textured_mesh.shader";
				m_sceneAssets.Shader(shaderPath, *renderer, JobPriority::High);
				while (m_sceneAssets.GetShaderState(shaderPath, *renderer) == ResourceLoadState::Loading)
				{
					m_resourceLoads.Pump(1);
					std::this_thread::sleep_for(std::chrono::milliseconds{1});
				}
			}

			SplashScreen::SetStage(SplashScreen::Stage::Editor);
			m_editorLayer.Initialize(
			    m_world, m_scriptEngine, m_runtimeLevelLoader, m_gameStateMachine,
			    m_windowRuntimeService.GetMainImGuiBackend(),
			    m_windowRuntimeService.GetMainWindowInput(),
			    m_windowRuntimeService.GetMainCameraEntity(), [this]() { RequestShutdown(); },
			    [this](EditorMode mode) { OnEditorModeChanged(mode); });
			if (m_editorLayer.IsGameplayRunning()) m_runtimeLevelLoader.BeginPlay();
			m_editorLayer.SetRenderer(m_windowRuntimeService.GetMainRenderer());
			m_editorLayer.SetWindowCameras(m_windowRuntimeService.GetWindowCameraEntities());
			m_editorLayer.SetWindow(m_windowRuntimeService.GetMainWindow());
			m_editorLayer.SetResourceLoading(m_resourceLoads, m_sceneAssets);
			m_editorLayer.SetPrefabLibrary(m_prefabLibrary);
			m_windowRuntimeService.SetMainWindowCloseRequestHandler(
			    [this]() { return m_editorLayer.HandleWindowCloseRequest(); });
			SplashScreen::SetStage(SplashScreen::Stage::FirstFrame);
			return true;
		}
		catch (const std::exception& e)
		{
			NENE_LOG_ERROR("Init failed: {}", e.what());

			return false;
		}
	}

	void NeneEngineApp::ApplyRuntimeAppConfig(const AppConfig& config)
	{
		ApplyInputBindings(m_inputManager, config.input, "app input manager");
		m_windowRuntimeService.ApplyRuntimeConfig(config);
	}

	void NeneEngineApp::Run()
	{
		try
		{
			m_frameLoopService.Run(
			    m_running, m_timer, m_gameStateMachine, m_inputManager, m_runtimeConfigService, m_windowRuntimeService,
			    m_resourceLoads, m_editorLayer, [this](const AppConfig& config) { ApplyRuntimeAppConfig(config); },
			    [this]() { return m_windowRuntimeService.GetFocusedInput(); });
		}
		catch (const std::exception& e)
		{
			NENE_LOG_ERROR("Frame loop terminated by an exception: {}", e.what());
			throw;
		}
		catch (...)
		{
			NENE_LOG_ERROR("Frame loop terminated by an unknown exception");
			throw;
		}
	}

	void NeneEngineApp::OnEditorModeChanged(EditorMode mode)
	{
		if (mode == EditorMode::Edit) m_gameStateMachine.PopToBaseState();
	}

	void NeneEngineApp::RequestShutdown()
	{
		m_running = false;
	}

	void NeneEngineApp::RequestExit()
	{
		m_editorLayer.RequestExit();
	}

	bool NeneEngineApp::RequestLevelLoad(std::string_view path)
	{
		const auto cameras = m_windowRuntimeService.GetWindowCameraEntities();
		return m_runtimeLevelLoader.Request(path, cameras);
	}

} // namespace NeneEngine
