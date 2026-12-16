// EditorLayer.cpp

#include "Editor/EditorLayer.h"

#include "Core/NeneLogger.h"
#include "Core/PathResolver.h"
#include "ECS/Events/SceneRestoredEvent.h"
#include "ECS/World.h"
#include "Editor/Commands/DuplicateEntitiesCommand.h"
#include "Editor/EditorEntityActions.h"
#include "Editor/Panels/AssetBrowserPanel.h"
#include "Editor/Panels/ConsolePanel.h"
#include "Editor/Panels/HierarchyPanel.h"
#include "Editor/Panels/InspectorPanel.h"
#include "Editor/Panels/StatisticsPanel.h"
#include "Editor/Panels/ViewportPanel.h"
#include "Editor/Theme/EditorIcons.h"
#include "Editor/Theme/EditorThemeLoader.h"
#include "Editor/Theme/EditorWidgets.h"
#include "GameStates/GameStateMachine.h"
#include "Graphics/Backend/IImGuiBackend.h"
#include "Input/InputDevice.h"
#include "Scene/RuntimeLevelLoader.h"
#include "Scene/SceneSerializer.h"
#include "Scripting/ScriptEngine.h"
#include <EASTL/algorithm.h>
#include <Windows.h>
#include <commdlg.h>

#include <EASTL/string.h>
#include <ImGuizmo.h>
#include <exception>
#include <imgui.h>
#include <imgui_internal.h>
#include <iterator>

namespace NeneEngine
{
	namespace
	{
		constexpr const char* kDockSpaceName = "EditorMainDockSpace";
		constexpr const char* kDockHostName = "##EditorDockHost";
		constexpr const char* kFocusedViewportName = "##FocusedPlayViewport";
		constexpr const char* kFocusedConsoleName = NENE_ICON_FILE_CODE " Console###FocusedPlayConsole";
		constexpr ImGuiWindowFlags kFocusedPanelFlags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
		                                                ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking |
		                                                ImGuiWindowFlags_NoSavedSettings;
		constexpr ImGuiWindowFlags kDockHostFlags =
		    ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
		    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBringToFrontOnFocus |
		    ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings;
		constexpr float kLeftDockRatio = 0.2f;
		constexpr float kRightDockRatio = 0.25f;
		constexpr float kMaxSideDockRatio = 0.35f;
		constexpr float kMinSideDockWidth = 234.0f;
		constexpr float kBottomDockRatio = 0.25f;
		constexpr float kFocusedConsoleHeightRatio = 0.35f;
		constexpr const char* kPlayLabel = NENE_ICON_PLAY " Play###PlayStop";
		constexpr const char* kStopLabel = NENE_ICON_STOP " Stop###PlayStop";
		constexpr const char* kCancelPlayLabel = NENE_ICON_STOP " Cancel Play###PlayStop";
		constexpr const char* kPauseLabel = "Pause###PauseResume";
		constexpr const char* kResumeLabel = "Resume###PauseResume";
		constexpr float kStopButtonHoveredTint = 0.25f;
		constexpr float kWindowButtonAspect = 1.4f;
		constexpr float kWindowButtonGlyphScale = 0.3f;
		constexpr float kWindowButtonRestoreOffset = 0.4f;
		constexpr ImVec4 kWindowCloseGlyphHovered{1.0f, 1.0f, 1.0f, 1.0f};
		constexpr auto kScriptReloadInterval = std::chrono::milliseconds{500};

		enum class WindowButton
		{
			Minimize,
			Maximize,
			Close,
			Count
		};
		constexpr const char* kMascotFiles[] = {"mascot_sleep_256.png", "mascot_search_256.png", "mascot_happy_256.png",
		                                        "mascot_scared_256.png"};
		static_assert(std::size(kMascotFiles) == static_cast<size_t>(EditorMascotPose::Count));

		constexpr const char* kStatusBarName = "##EditorStatusBar";
		constexpr ImGuiWindowFlags kStatusBarFlags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
		                                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNavFocus;
		constexpr double kStatusHoldSeconds = 5.0;
		constexpr float kStatusBarBorderSize = 1.0f;
		constexpr const char* kSaveChangesDialog = "Save changes?";
		constexpr float kSaveChangesTextWidth = 320.0f;

		constexpr int kCornerMaskSegments = 8;

		void FillCornerMask(ImDrawList* drawList, const ImVec2& corner, float directionX, float directionY,
		                    float radius, ImU32 color)
		{
			const ImVec2 center(corner.x + directionX * radius, corner.y + directionY * radius);
			drawList->PathLineTo(corner);
			for (int segment = 0; segment <= kCornerMaskSegments; ++segment)
			{
				const float angle = IM_PI * 0.5f * static_cast<float>(segment) / kCornerMaskSegments;
				drawList->PathLineTo(ImVec2(center.x - directionX * radius * ImCos(angle),
				                            center.y - directionY * radius * ImSin(angle)));
			}
			drawList->PathFillConcave(color);
		}

		ImVec4 Mix(const ImVec4& from, const ImVec4& to, float amount)
		{
			return ImVec4(from.x + (to.x - from.x) * amount, from.y + (to.y - from.y) * amount,
			              from.z + (to.z - from.z) * amount, from.w + (to.w - from.w) * amount);
		}

		std::string ToUtf8(const std::filesystem::path& path)
		{
			const std::u8string utf8Path = path.u8string();
			return std::string(utf8Path.begin(), utf8Path.end());
		}

		ImVec2 ComputeDockSpaceSize()
		{
			const ImVec2 workSize = ImGui::GetMainViewport()->WorkSize;
			const float margin = ImGui::GetStyle().DockingSeparatorSize;
			return ImVec2((eastl::max)(1.0f, workSize.x - margin * 2.0f), (eastl::max)(1.0f, workSize.y - margin * 2.0f));
		}

		std::filesystem::path ChooseSceneFile(bool save, const std::filesystem::path& current)
		{
			wchar_t buffer[32768]{};
			const auto initial = current.empty() ? std::wstring(L"scene.json") : current.wstring();
			wcsncpy_s(buffer, initial.c_str(), _TRUNCATE);
			const auto directory = ResolveFromExecutionRoots("assets/scenes").wstring();
			OPENFILENAMEW dialog{};
			dialog.lStructSize = sizeof(dialog);
			dialog.hwndOwner = GetActiveWindow();
			dialog.lpstrFile = buffer;
			dialog.nMaxFile = static_cast<DWORD>(std::size(buffer));
			dialog.lpstrFilter = L"Scene JSON (*.json)\0*.json\0All files (*.*)\0*.*\0";
			dialog.lpstrDefExt = L"json";
			dialog.lpstrInitialDir = directory.c_str();
			dialog.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
			return (save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog)) ? std::filesystem::path(buffer)
			                                                                      : std::filesystem::path{};
		}
	} // namespace

	EditorLayer::EditorLayer() = default;

	void EditorLayer::SetResourceLoading(ResourceLoadQueue& loads, const SceneAssetResolver& assets)
	{
		m_resourceLoads = &loads;
		if (m_context)
		{
			m_context->resourceLoads = &loads;
			m_context->assetResolver = assets;
		}
	}

	void EditorLayer::SetRenderer(IRenderAdapter* renderer)
	{
		if (m_context) m_context->renderer = renderer;
	}

	void EditorLayer::SetPrefabLibrary(PrefabLibrary& prefabs)
	{
		if (m_context) m_context->prefabs = &prefabs;
	}

	void EditorLayer::SetWindowCameras(eastl::vector<ECS::Entity> cameras)
	{
		if (m_context) m_context->windowCameras = std::move(cameras);
	}

	EditorLayer::~EditorLayer()
	{
		Shutdown();
	}

	void EditorLayer::Initialize(ECS::World& world, ScriptEngine& scriptEngine, RuntimeLevelLoader& runtimeLevelLoader,
	                             GameStateMachine& gameStateMachine, IImGuiBackend* imguiBackend, InputDevice* uiInput,
	                             ECS::Entity cameraEntity,
	                             RequestShutdownCallback requestShutdown, ModeChangedCallback onModeChanged)
	{
		Shutdown();

		if (imguiBackend == nullptr)
		{
			NENE_LOG_WARN("Editor disabled: the main window has no ImGui backend");
			return;
		}

		m_imguiBackend = imguiBackend;
		m_uiInput = uiInput;
		m_scriptEngine = &scriptEngine;
		m_runtimeLevelLoader = &runtimeLevelLoader;
		m_gameStateMachine = &gameStateMachine;
		m_requestShutdown = std::move(requestShutdown);
		m_onModeChanged = std::move(onModeChanged);
		m_context = eastl::make_unique<EditorContext>(EditorContext{world, m_history});
		m_sceneRestoredSubscription = world.GetEventBus().Subscribe<ECS::SceneRestoredEvent>(
		    [this](const ECS::SceneRestoredEvent& event)
		    {
			    if (event.registryReplaced && m_context->mode == EditorMode::Play)
				    m_context->selection.Clear();
		    });
		m_context->cameraEntity = cameraEntity;
		m_context->assets.Refresh();

		ImGuiIO& io = ImGui::GetIO();
		io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
		m_themeService.Apply(GetDefaultEditorThemeConfig(LoadEditorThemeVariant(GetDefaultEditorThemeConfigPath())));
		m_themeService.SetDpiScale(m_imguiBackend->GetDpiScale());
		m_themeService.LoadFonts();
		m_context->monospaceFont = m_themeService.GetMonospaceFont();
		m_context->themeColors = &m_themeService.GetColors();
		LoadMascots();
		m_aboutWindow.Initialize(*m_imguiBackend);

		m_panels.push_back({eastl::make_unique<HierarchyPanel>()});
		m_panels.push_back({eastl::make_unique<InspectorPanel>(scriptEngine)});
		m_panels.push_back({eastl::make_unique<AssetBrowserPanel>()});
		m_panels.push_back({eastl::make_unique<ConsolePanel>(scriptEngine), false});
		m_panels.push_back({eastl::make_unique<StatisticsPanel>(), false});
		m_panels.push_back({eastl::make_unique<ViewportPanel>()});

		for (auto& entry : m_panels)
			entry.windowTitle =
			    eastl::string(entry.panel->GetIcon()) + " " + entry.panel->GetTitle() + "###" + entry.panel->GetName();

		NENE_LOG_INFO("Editor initialized with {} panels", m_panels.size());
	}

	void EditorLayer::Shutdown()
	{
		if (m_runtimeLevelLoader != nullptr) m_runtimeLevelLoader->EndPlay();
		m_runtimeLevelLoader = nullptr;
		if (m_context != nullptr) m_context->world.GetEventBus().Unsubscribe(m_sceneRestoredSubscription);
		m_sceneRestoredSubscription.Reset();
		if (m_context != nullptr && m_context->mode == EditorMode::Play)
		{
			m_context->mode = EditorMode::Edit;
			try
			{
				m_context->world.NotifyPlayStopping();
			}
			catch (const std::exception& exception)
			{
				NENE_LOG_ERROR("PlayStopping failed during editor shutdown: {}", exception.what());
			}
			catch (...)
			{
				NENE_LOG_ERROR("PlayStopping failed during editor shutdown with an unknown exception");
			}
		}

		++m_sceneLoadGeneration;
		m_resourceLoads = nullptr;
		if (m_uiInput != nullptr)
		{
			m_uiInput->SetMouseCaptured(false);
			m_uiInput->SetKeyboardCaptured(false);
		}

		SetWindow(nullptr);
		ReleaseMascots();
		if (m_imguiBackend != nullptr) m_aboutWindow.Shutdown(*m_imguiBackend);
		m_panels.clear();
		m_scenePath.clear();
		m_layoutInitialized = false;
		m_showLeftDock = true;
		m_showRightDock = true;
		m_focusPlayViewport = false;
		m_showPlayConsole = false;
		m_exitRequested = false;
		m_pendingSceneAction = SceneAction::None;
		m_saveChangesError.clear();
		m_history.Clear();
		m_sceneSnapshot.Clear();
		m_context.reset();
		m_scriptEngine = nullptr;
		m_nextScriptReloadCheck = {};
		m_manualScriptReloadGeneration.reset();
		m_scriptReloadStatus = {};
		m_playStartPending = false;
		m_requestShutdown = nullptr;
		m_onModeChanged = nullptr;
		m_gameStateMachine = nullptr;
		m_uiInput = nullptr;
		m_imguiBackend = nullptr;
	}

	void EditorLayer::LoadMascots()
	{
		for (size_t pose = 0; pose < std::size(kMascotFiles); ++pose)
		{
			const std::filesystem::path relativePath =
			    std::filesystem::path{"assets"} / "engine" / "editor" / "mascot" / kMascotFiles[pose];
			const std::filesystem::path path = ResolveFromExecutionRoots(relativePath);
			if (path.empty())
			{
				NENE_LOG_WARN("Editor mascot not found: {}", kMascotFiles[pose]);
				continue;
			}

			m_context->mascots[pose] = m_imguiBackend->RegisterTexture(path);
		}
	}

	void EditorLayer::ReleaseMascots()
	{
		if (m_context == nullptr || m_imguiBackend == nullptr) return;

		for (ImGuiTexture& mascot : m_context->mascots)
		{
			if (mascot.IsValid()) m_imguiBackend->ReleaseTexture(mascot);
			mascot = {};
		}
	}

	void EditorLayer::Update()
	{
		// Lua requests are handled after the world update, once script callbacks have returned.
		if (m_context && m_context->world.ConsumePlayStopRequest() && m_context->mode == EditorMode::Play)
			SetMode(EditorMode::Edit);

		if (m_exitRequested)
		{
			m_exitRequested = false;
			RequestSceneAction(SceneAction::Exit);
		}

		if (m_imguiBackend == nullptr) return;
		if (m_context->mode == EditorMode::Edit && !m_context->pendingAssets.empty())
		{
			auto complete = std::move(m_context->pendingAssets.front());
			m_context->pendingAssets.erase(m_context->pendingAssets.begin());
			try
			{
				complete();
			}
			catch (const std::exception& exception)
			{
				m_context->SetStatus(EditorStatusKind::Danger, exception.what());
				NENE_LOG_ERROR("Deferred asset finalization failed: {}", exception.what());
			}
		}

		if (m_playStartPending && !m_scriptEngine->IsReloadPending())
		{
			m_playStartPending = false;
			if (m_context->CanEdit() && m_pendingSceneAction == SceneAction::None) SetMode(EditorMode::Play);
		}

		if (m_context->CanEdit() && !m_playStartPending && !m_manualScriptReloadGeneration)
		{
			const auto now = std::chrono::steady_clock::now();
			if (now >= m_nextScriptReloadCheck)
			{
				m_scriptEngine->PollScriptChanges();
				m_nextScriptReloadCheck = now + kScriptReloadInterval;
			}
		}
		DrawFrame(true);
	}

	void EditorLayer::DrawFrame(bool handleShortcuts)
	{
		if (m_imguiBackend == nullptr) return;
		if (const float dpiScale = m_imguiBackend->GetDpiScale(); dpiScale != m_themeService.GetDpiScale())
			m_themeService.SetDpiScale(dpiScale);

		m_imguiBackend->BeginFrame();
		ImGuizmo::BeginFrame();

		m_context->isViewportHovered = false;
		m_context->isViewportFocused = false;

		if (handleShortcuts && m_pendingSceneAction == SceneAction::None) HandleShortcuts();
		DrawMainMenuBar();
		DrawStatusBar();
		DrawDockSpace();
		DrawPanels();
		m_aboutWindow.Draw(*m_context);
		DrawSaveChangesDialog();

		ApplyInputCapture();
	}

	void EditorLayer::DrawMainMenuBar()
	{
		const EditorThemeColorsConfig& colors = m_themeService.GetColors();
		if (!ImGui::BeginMainMenuBar()) return;

		m_titleBar.min = ImGui::GetWindowPos();
		m_titleBar.max = ImVec2(m_titleBar.min.x + ImGui::GetWindowWidth(), m_titleBar.min.y + ImGui::GetWindowHeight());
		m_titleBarInteractiveRects.clear();
		if (m_window != nullptr && !m_window->IsWindowMaximized())
		{
			const float borderThickness = (eastl::max)(1.0f, ImFloor(m_themeService.GetDpiScale()));
			ImGui::GetForegroundDrawList()->AddRectFilled(
			    m_titleBar.min, ImVec2(m_titleBar.max.x, m_titleBar.min.y + borderThickness),
			    ImGui::GetColorU32(colors.border));
		}

		const ImVec4& logoColor =
		    m_context->mode == EditorMode::Play ? colors.accentPlay : ImGui::GetStyleColorVec4(ImGuiCol_Button);
		ImGui::PushStyleColor(ImGuiCol_Text, logoColor);
		ImGui::TextUnformatted(NENE_ICON_LOGO);
		ImGui::PopStyleColor();
		ImGui::TextUnformatted(kProductName);

		const float menusStartX = ImGui::GetCursorScreenPos().x;
		if (ImGui::BeginMenu("File"))
		{
			const bool canEdit = m_context->CanEdit();
			if (ImGui::MenuItem(NENE_ICON_SAVE " Save Scene", "Ctrl+S", false, canEdit)) SaveScene(false);
			if (ImGui::MenuItem(NENE_ICON_SAVE " Save Scene As...", "Ctrl+Shift+S", false, canEdit)) SaveScene(true);
			if (ImGui::MenuItem(NENE_ICON_FOLDER_OPEN " Load Scene...", "Ctrl+O", false, canEdit))
				RequestSceneAction(SceneAction::Load);
			ImGui::Separator();
			if (ImGui::MenuItem(NENE_ICON_EXIT " Exit")) RequestSceneAction(SceneAction::Exit);
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Edit"))
		{
			DrawHistoryMenuItems();
			ImGui::Separator();
			if (ImGui::MenuItem(NENE_ICON_REFRESH " Reload Scripts", nullptr, false, !m_context->isSceneLoading))
				ReloadScripts();
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("View"))
		{
			if (m_context->mode == EditorMode::Play)
			{
				ImGui::MenuItem("Focus Viewport", nullptr, &m_focusPlayViewport);
				ImGui::Separator();
			}
			if (m_focusPlayViewport)
			{
				if (ImGui::MenuItem(NENE_ICON_FILE_CODE " Console", nullptr, m_showPlayConsole))
				{
					if (m_showPlayConsole)
					{
						m_showPlayConsole = false;
						ImGui::SetWindowFocus(kFocusedViewportName);
					}
					else OpenConsole();
				}
			}
			else DrawWorkspacePanelMenu();
			ImGui::Separator();
			DrawThemeMenu();
			if (!m_focusPlayViewport && ImGui::MenuItem(NENE_ICON_LAYOUT " Reset Layout"))
			{
				m_showLeftDock = true;
				m_showRightDock = true;
				for (auto& entry : m_panels)
				{
					entry.isOpen = entry.isOpenByDefault;
					entry.focusRequested = false;
				}
				const auto dockSpaceId = ImHashStr(kDockSpaceName);
				ImGui::DockBuilderRemoveNode(dockSpaceId);
				BuildDefaultLayout(dockSpaceId, ComputeDockSpaceSize());
			}
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Help"))
		{
			if (ImGui::MenuItem(NENE_ICON_LOGO " About NeneEngine")) m_aboutWindow.Open();
			ImGui::EndMenu();
		}
		AddTitleBarInteractiveRect(ImVec2(menusStartX, m_titleBar.min.y),
		                           ImVec2(ImGui::GetCursorScreenPos().x, m_titleBar.max.y));

		DrawPlayControls();
		DrawWindowButtons();
		ImGui::EndMainMenuBar();
	}

	void EditorLayer::DrawWorkspacePanelMenu()
	{
		if (ImGui::MenuItem("Left Sidebar", nullptr, &m_showLeftDock) && !m_showLeftDock)
		{
			for (auto& entry : m_panels)
			{
				if (!entry.isOpen || entry.panel->GetDefaultDockSlot() != EditorDockSlot::Left) continue;
				const ImGuiWindow* window = ImGui::FindWindowByName(entry.windowTitle.c_str());
				entry.focusRequested = window && window->DockNode && window->DockNode->VisibleWindow == window;
			}
		}
		if (ImGui::MenuItem("Right Sidebar", nullptr, &m_showRightDock) && !m_showRightDock) CommitPendingEdits();
		ImGui::Separator();
		for (auto& entry : m_panels)
		{
			const auto slot = entry.panel->GetDefaultDockSlot();
			bool* sideVisible = GetSideDockVisibility(slot);
			const bool visible = entry.isOpen && (sideVisible == nullptr || *sideVisible);
			if (!ImGui::MenuItem(entry.windowTitle.c_str(), nullptr, visible)) continue;

			entry.isOpen = !visible;
			if (!entry.isOpen) continue;
			if (sideVisible != nullptr && !*sideVisible)
			{
				*sideVisible = true;
				for (auto& peer : m_panels)
					if (peer.panel->GetDefaultDockSlot() == slot) peer.focusRequested = false;
			}
			entry.focusRequested = true;
		}
	}

	void EditorLayer::DrawThemeMenu()
	{
		if (!ImGui::BeginMenu("Theme")) return;

		const EditorThemeVariant current = m_themeService.GetVariant();
		if (ImGui::MenuItem(NENE_ICON_MOON " Evening", nullptr, current == EditorThemeVariant::Evening))
			SetTheme(EditorThemeVariant::Evening);
		if (ImGui::MenuItem(NENE_ICON_SUN " Day", nullptr, current == EditorThemeVariant::Day))
			SetTheme(EditorThemeVariant::Day);
		ImGui::EndMenu();
	}

	void EditorLayer::SetTheme(EditorThemeVariant variant)
	{
		if (m_themeService.GetVariant() == variant) return;

		m_themeService.Apply(GetDefaultEditorThemeConfig(variant));
		SaveEditorThemeVariant(GetDefaultEditorThemeConfigPath(), variant);
	}

	bool EditorLayer::SaveScene(bool saveAs, std::string* errorMessage)
	{
		CommitPendingEdits();
		try
		{
			const auto path = saveAs || m_scenePath.empty() ? ChooseSceneFile(true, m_scenePath) : m_scenePath;
			if (path.empty()) return false;
			SceneSerializer::SaveToFile(m_context->world, path);
			m_scenePath = path;
			m_history.MarkSaved();
			m_context->SetStatus(EditorStatusKind::Success, "Saved: " + ToUtf8(path.filename()));
			NENE_LOG_INFO("Saved: {}", ToUtf8(path));
			return true;
		}
		catch (const std::exception& e)
		{
			if (errorMessage != nullptr) *errorMessage = e.what();
			m_context->SetStatus(EditorStatusKind::Danger, e.what());
			NENE_LOG_ERROR("Save scene: {}", e.what());
			return false;
		}
	}

	bool EditorLayer::HandleWindowCloseRequest()
	{
		if (m_context == nullptr) return true;
		CommitPendingEdits();
		if (m_pendingSceneAction == SceneAction::None && !m_history.IsDirty()) return true;
		if (m_window != nullptr && m_window->IsMinimized()) ShowWindow(m_window->GetHWND(), SW_RESTORE);
		RequestExit();
		return false;
	}

	void EditorLayer::RequestSceneAction(SceneAction action)
	{
		m_playStartPending = false;
		if (m_context == nullptr || m_pendingSceneAction != SceneAction::None) return;
		if (action == SceneAction::Load && m_resourceLoads == nullptr) return;
		CommitPendingEdits();
		if (m_history.IsDirty())
			m_pendingSceneAction = action;
		else
			RunSceneAction(action);
	}

	void EditorLayer::RunSceneAction(SceneAction action)
	{
		if (action == SceneAction::Load)
			LoadScene();
		else if (action == SceneAction::Exit && m_requestShutdown)
			m_requestShutdown();
	}

	void EditorLayer::DrawSaveChangesDialog()
	{
		if (m_pendingSceneAction == SceneAction::None) return;
		if (!ImGui::IsPopupOpen(kSaveChangesDialog)) ImGui::OpenPopup(kSaveChangesDialog);

		const ImGuiViewport* viewport = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
		constexpr ImGuiWindowFlags flags =
		    ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove;
		if (!ImGui::BeginPopupModal(kSaveChangesDialog, nullptr, flags)) return;

		const std::string sceneName = m_scenePath.empty() ? "Untitled" : ToUtf8(m_scenePath.filename());
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ScaledSize(kSaveChangesTextWidth));
		ImGui::Text("Save changes to %s?", sceneName.c_str());
		if (!m_saveChangesError.empty())
		{
			ImGui::PushStyleColor(ImGuiCol_Text, m_themeService.GetColors().danger);
			ImGui::TextUnformatted(m_saveChangesError.c_str());
			ImGui::PopStyleColor();
		}
		ImGui::PopTextWrapPos();
		ImGui::Spacing();

		const bool save = ImGui::Button("Save");
		ImGui::SameLine();
		const bool discard = ImGui::Button("Don't Save");
		ImGui::SameLine();
		const bool cancel = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false);
		ImGui::SetItemDefaultFocus();

		bool saved = false;
		if (save && !cancel)
		{
			SetMode(EditorMode::Edit);
			m_saveChangesError.clear();
			saved = SaveScene(false, &m_saveChangesError);
		}

		if (saved || discard || cancel) ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
		if (!saved && !discard && !cancel) return;

		const SceneAction action = m_pendingSceneAction;
		m_pendingSceneAction = SceneAction::None;
		m_saveChangesError.clear();
		m_exitRequested = false;
		if (!cancel) RunSceneAction(action);
	}

	void EditorLayer::LoadScene()
	{
		if (!m_resourceLoads) return;
		const auto path = ChooseSceneFile(false, m_scenePath);
		if (path.empty()) return;
		const auto generation = ++m_sceneLoadGeneration;
		m_context->SetStatus(EditorStatusKind::Muted, "Loading scene...");
		m_context->isSceneLoading = true;
		const auto cameras = SceneSerializer::CaptureCameras(m_context->world);
		const auto fail = [this, generation](const std::string& error)
		{
			if (generation != m_sceneLoadGeneration || !m_context) return;
			m_context->isSceneLoading = false;
			m_context->SetStatus(EditorStatusKind::Danger, error);
			NENE_LOG_ERROR("Load scene: {}", error);
		};
		if (!m_resourceLoads->Request(
		        path.generic_string(),
		        [this, generation, path, cameras]() -> ResourceLoadQueue::Completion
		        {
			        auto scene = SceneSerializer::Prepare(SceneSerializer::ReadFromFile(path), cameras);
			        return [this, generation, path, scene = std::move(scene)]()
			        {
				        if (generation != m_sceneLoadGeneration || !m_context) return;
				        auto apply = [this, generation, path, scene]()
				        {
					        if (generation != m_sceneLoadGeneration || !m_context) return;
					        m_context->isSceneLoading = false;
					        SceneSerializer::Apply(scene, m_context->world);
					        ++m_context->sceneGeneration;
					        m_context->pendingAssets.clear();
					        m_history.Clear();
					        m_sceneSnapshot.Clear();
					        m_context->selection.Clear();
					        for (auto& entry : m_panels) entry.panel->OnSceneLoaded();
					        m_scenePath = path;
					        m_context->SetStatus(EditorStatusKind::Success, "Loaded: " + ToUtf8(path.filename()));
					        NENE_LOG_INFO("Loaded: {}", ToUtf8(path));
				        };
				        if (m_context->mode == EditorMode::Edit)
					        apply();
				        else
					        m_context->pendingAssets.push_back(std::move(apply));
			        };
		        },
		        fail, JobPriority::High))
			fail("Resource loader is stopping");
	}

	void EditorLayer::ReloadScripts()
	{
		const bool isPlaying = m_context->mode == EditorMode::Play;
		if (!isPlaying) CommitPendingEdits();
		m_manualScriptReloadGeneration = m_scriptEngine->GetScriptCacheGeneration();
		if (isPlaying)
			m_scriptEngine->ReloadChangedScripts();
		else
			m_scriptEngine->ReloadAll();
	}

	void EditorLayer::DrawStatusBar()
	{
		const EditorThemeColorsConfig& colors = m_themeService.GetColors();
		const double now = ImGui::GetTime();
		EditorStatus& editorStatus = m_context->status;
		if (editorStatus.kind == EditorStatusKind::Success && now - editorStatus.time > kStatusHoldSeconds)
			editorStatus = {};

		const auto* failedScript = m_scriptEngine->FindFailedScript();
		const bool hasScriptErrors = failedScript != nullptr;
		if (m_manualScriptReloadGeneration && !m_scriptEngine->IsReloadPending())
		{
			if (!hasScriptErrors && m_scriptEngine->GetScriptCacheGeneration() != *m_manualScriptReloadGeneration)
				m_scriptReloadStatus = {EditorStatusKind::Success, "Lua scripts reloaded", now};
			m_manualScriptReloadGeneration.reset();
		}
		if (hasScriptErrors)
		{
			std::string message = "Lua script load failed: " + GenericPathToUtf8(*failedScript);
			if (m_scriptReloadStatus.message != message)
				m_scriptReloadStatus = {EditorStatusKind::Danger, std::move(message), now};
		}
		else if (m_scriptReloadStatus.kind == EditorStatusKind::Danger)
			m_scriptReloadStatus = {EditorStatusKind::Success, "Lua scripts reloaded", now};

		const bool scriptStatusVisible =
		    hasScriptErrors || (m_scriptReloadStatus.kind == EditorStatusKind::Success &&
		                        now - m_scriptReloadStatus.time <= kStatusHoldSeconds);
		const bool editorStatusHasPriority = editorStatus.kind == EditorStatusKind::Danger ||
		                                     (!editorStatus.message.empty() && editorStatus.time > m_scriptReloadStatus.time);
		const EditorStatus& status = scriptStatusVisible && !editorStatusHasPriority ? m_scriptReloadStatus : editorStatus;

		std::string label = status.message.empty() ? "Ready" : status.message;
		if (status.kind == EditorStatusKind::Danger) label = std::string(NENE_ICON_ERROR) + " " + label;
		if (status.kind == EditorStatusKind::Success) label = std::string(NENE_ICON_SUCCESS) + " " + label;

		const bool isPlaying = m_context->mode == EditorMode::Play;
		const ImVec4& messageColor = isPlaying ? colors.background : GetStatusColor(colors, status.kind);
		const ImVec4& detailColor = isPlaying ? colors.background : colors.textMuted;

		const ImGuiStyle& style = ImGui::GetStyle();
		ImGui::PushStyleColor(ImGuiCol_WindowBg, isPlaying ? colors.accentPlay : colors.backgroundSunken);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(style.FramePadding.x, 0.0f));
		const bool isVisible = ImGui::BeginViewportSideBar(kStatusBarName, ImGui::GetMainViewport(), ImGuiDir_Down,
		                                                   ImGui::GetFrameHeight(), kStatusBarFlags);
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor();
		if (isVisible)
		{
			const ImVec2 windowMin = ImGui::GetWindowPos();
			const ImVec2 windowMax(windowMin.x + ImGui::GetWindowWidth(), windowMin.y + ImGui::GetWindowHeight());
			const float borderSize = (eastl::max)(1.0f, ImTrunc(ScaledSize(kStatusBarBorderSize)));
			ImDrawList* drawList = ImGui::GetWindowDrawList();
			drawList->PushClipRect(windowMin, windowMax, false);
			drawList->AddRectFilled(windowMin, ImVec2(windowMax.x, windowMin.y + borderSize),
			                        ImGui::GetColorU32(colors.border));
			drawList->PopClipRect();

			const std::string sceneName = m_scenePath.empty() ? "Untitled" : ToUtf8(m_scenePath.filename());
			const std::string sceneLabel =
			    std::string(NENE_ICON_FILE) + " " + sceneName + (m_history.IsDirty() ? " *" : "");
			const char* modeLabel = isPlaying ? "Play" : "Edit";
			const char* reloadLabel = hasScriptErrors ? NENE_ICON_ERROR " Reload scripts###ReloadScripts"
			                                          : NENE_ICON_REFRESH " Reload scripts###ReloadScripts";
			constexpr const char* consoleLabel = "Open Console";
			constexpr const char* revealLabel = "Show in Assets";
			const bool canRevealAsset = !status.assetToReveal.empty();
			const float segmentSpacing = style.ItemSpacing.x * 2.0f;
			const float rightWidth =
			    ImGui::CalcTextSize(reloadLabel, nullptr, true).x + style.FramePadding.x * 2.0f + segmentSpacing * 2.0f +
			    ImGui::CalcTextSize(sceneLabel.c_str()).x + ImGui::CalcTextSize(modeLabel).x;
			const float startX = ImGui::GetCursorPosX();
			const float buttonPadding = style.FramePadding.x * 2.0f + style.ItemSpacing.x;
			const float consoleSpace = hasScriptErrors ? ImGui::CalcTextSize(consoleLabel).x + buttonPadding : 0.0f;
			const float revealSpace = canRevealAsset ? ImGui::CalcTextSize(revealLabel).x + buttonPadding : 0.0f;
			const float actionSpace = consoleSpace + revealSpace;
			const float rightX = (eastl::max)(startX + actionSpace, startX + ImGui::GetContentRegionAvail().x - rightWidth);
			const float messageWidth = (eastl::max)(0.0f, rightX - startX - style.ItemSpacing.x - actionSpace);
			const float labelWidth = ImGui::CalcTextSize(label.c_str()).x;
			const ImVec2 start = ImGui::GetCursorScreenPos();

			ImGui::AlignTextToFramePadding();
			ImGui::PushClipRect(start, ImVec2(start.x + messageWidth, start.y + ImGui::GetFrameHeight()), true);
			ImGui::TextColored(messageColor, "%s", label.c_str());
			ImGui::PopClipRect();
			if (labelWidth > messageWidth) ImGui::SetItemTooltip("%s", label.c_str());

			const float textSpace =
			    messageWidth > 0.0f ? (eastl::min)(labelWidth, messageWidth) + style.ItemSpacing.x : 0.0f;
			const float actionX = startX + textSpace;
			if (hasScriptErrors)
			{
				ImGui::SameLine(actionX);
				if (ImGui::Button(consoleLabel)) OpenConsole();
			}
			if (canRevealAsset)
			{
				ImGui::SameLine(actionX + consoleSpace);
				if (ImGui::Button(revealLabel)) ShowAssetInBrowser(status.assetToReveal);
			}

			ImGui::SameLine(rightX);
			ImGui::BeginDisabled(m_context->isSceneLoading);
			ImGui::PushStyleColor(ImGuiCol_Text, hasScriptErrors ? colors.danger : colors.text);
			const bool reloadRequested = ImGui::Button(reloadLabel);
			ImGui::PopStyleColor();
			ImGui::EndDisabled();
			const char* reloadHint = isPlaying ? "Reload changed Lua scripts without leaving Play mode."
			                                   : "Reload all tracked Lua scripts.";
			if (reloadRequested)
				ReloadScripts();
			else if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			{
				if (hasScriptErrors)
					ImGui::SetTooltip("%s\nSee the Console for details.", m_scriptReloadStatus.message.c_str());
				else
					ImGui::SetTooltip("%s", reloadHint);
			}

			ImGui::SameLine(0.0f, segmentSpacing);
			ImGui::TextColored(detailColor, "%s", sceneLabel.c_str());
			if (!m_scenePath.empty()) ImGui::SetItemTooltip("%s", ToUtf8(m_scenePath).c_str());
			ImGui::SameLine(0.0f, segmentSpacing);
			ImGui::TextColored(detailColor, "%s", modeLabel);
		}
		ImGui::End();
	}

	void EditorLayer::OpenConsole()
	{
		if (m_focusPlayViewport)
		{
			m_showPlayConsole = true;
			ImGui::SetWindowFocus(kFocusedConsoleName);
			return;
		}

		const auto console = eastl::find_if(m_panels.begin(), m_panels.end(), [](const PanelEntry& entry)
		                                  { return dynamic_cast<const ConsolePanel*>(entry.panel.get()) != nullptr; });
		if (console == m_panels.end()) return;

		console->isOpen = true;
		console->focusRequested = true;
	}

	void EditorLayer::ShowAssetInBrowser(const std::string& path)
	{
		const auto& entries = m_context->assets.Entries();
		if (eastl::none_of(entries.begin(), entries.end(), [&path](const AssetEntry& entry) { return entry.path == path; }))
		{
			m_context->SetStatus(EditorStatusKind::Danger, "Asset not found: " + path);
			return;
		}

		for (auto& entry : m_panels)
		{
			if (auto* browser = dynamic_cast<AssetBrowserPanel*>(entry.panel.get()))
			{
				browser->RevealAsset(path);
				entry.isOpen = true;
				m_showLeftDock = true;
				entry.focusRequested = true;
				return;
			}
		}
	}

	void EditorLayer::DrawHistoryMenuItems()
	{
		const bool isEditMode = m_context->CanEdit();

		const char* undoName = m_history.GetUndoName();
		const eastl::string undoLabel =
		    undoName != nullptr ? eastl::string(NENE_ICON_UNDO " Undo ") + undoName : NENE_ICON_UNDO " Undo";
		if (ImGui::MenuItem(undoLabel.c_str(), "Ctrl+Z", false, isEditMode && m_history.CanUndo()))
			m_history.Undo(m_context->world);

		const char* redoName = m_history.GetRedoName();
		const eastl::string redoLabel =
		    redoName != nullptr ? eastl::string(NENE_ICON_REDO " Redo ") + redoName : NENE_ICON_REDO " Redo";
		if (ImGui::MenuItem(redoLabel.c_str(), "Ctrl+Y", false, isEditMode && m_history.CanRedo()))
			m_history.Redo(m_context->world);
	}

	void EditorLayer::DrawPlayControls()
	{
		const bool isPlaying = m_context->mode == EditorMode::Play;
		const ImGuiStyle& style = ImGui::GetStyle();
		const float buttonWidth = (eastl::max)({ImGui::CalcTextSize(kPlayLabel, nullptr, true).x,
		                                      ImGui::CalcTextSize(kStopLabel, nullptr, true).x,
		                                      ImGui::CalcTextSize(kCancelPlayLabel, nullptr, true).x}) +
		                          style.FramePadding.x * 2.0f + ImGui::GetFrameHeight();
		const float centeredButtonX = (ImGui::GetWindowWidth() - buttonWidth) * 0.5f;

		if (isPlaying)
		{
			const char* focusLabel = m_focusPlayViewport ? "Restore Layout###PlayViewportFocus"
			                                            : "Focus Viewport###PlayViewportFocus";
			const float focusWidth = ImGui::CalcTextSize(focusLabel, nullptr, true).x + style.FramePadding.x * 2.0f;
			const float focusX = centeredButtonX - focusWidth - style.ItemSpacing.x;
			if (focusX >= ImGui::GetCursorPosX())
			{
				ImGui::SetCursorPosX(focusX);
				if (PillButton(focusLabel)) m_focusPlayViewport = !m_focusPlayViewport;
				AddTitleBarInteractiveRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
				ImGui::SameLine();
			}

			const EditorThemeColorsConfig& colors = m_themeService.GetColors();
			ImGui::PushStyleColor(ImGuiCol_Button, colors.accentPlay);
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Mix(colors.accentPlay, colors.text, kStopButtonHoveredTint));
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, colors.accentPlay);
			ImGui::PushStyleColor(ImGuiCol_Text, colors.background);
		}

		ImGui::SetCursorPosX(centeredButtonX);
		const char* label = isPlaying ? kStopLabel : m_playStartPending ? kCancelPlayLabel : kPlayLabel;
		if (PillButton(label, ImVec2(buttonWidth, 0.0f))) TogglePlayMode();
		if (isPlaying) ImGui::PopStyleColor(4);

		AddTitleBarInteractiveRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
		ImGui::SetItemTooltip(isPlaying ? "Stop and restore the scene (Ctrl+P)"
		                                : m_playStartPending ? "Cancel Play while scripts are being prepared (Ctrl+P)"
		                                                     : "Start the game (Ctrl+P)");

		if (m_context->mode != EditorMode::Play) return;

		const bool isPaused = m_gameStateMachine->IsPaused();
		const float pauseWidth = (eastl::max)(ImGui::CalcTextSize(kPauseLabel, nullptr, true).x,
		                                     ImGui::CalcTextSize(kResumeLabel, nullptr, true).x) +
		                         style.FramePadding.x * 2.0f;
		ImGui::SameLine();
		if (PillButton(isPaused ? kResumeLabel : kPauseLabel, ImVec2(pauseWidth, 0.0f)))
			m_gameStateMachine->TogglePause();
		AddTitleBarInteractiveRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
		ImGui::SetItemTooltip(isPaused ? "Resume the game (Esc)" : "Pause the game (Esc)");

		ImGui::SameLine();
		ImGui::BeginDisabled(!m_gameStateMachine->IsPaused());
		if (PillButton("Step")) m_gameStateMachine->RequestStep();
		ImGui::EndDisabled();
		AddTitleBarInteractiveRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
		ImGui::SetItemTooltip("Advance the paused game by one frame");
	}

	void EditorLayer::SetWindow(IWindow* window)
	{
		if (m_window != nullptr) m_window->SetCustomTitleBar(nullptr);

		m_window = m_context != nullptr ? window : nullptr;
		if (m_window != nullptr)
			m_window->SetCustomTitleBar([this](int32_t x, int32_t y) { return HitTestTitleBar(x, y); });
	}

	void EditorLayer::DrawWindowButtons()
	{
		if (m_window == nullptr) return;

		const EditorThemeColorsConfig& colors = m_themeService.GetColors();
		const float height = m_titleBar.max.y - m_titleBar.min.y;
		const float width = ImFloor(height * kWindowButtonAspect);
		const float halfGlyph = ImFloor(height * kWindowButtonGlyphScale * 0.5f);
		const float thickness = (eastl::max)(1.0f, ImFloor(m_themeService.GetDpiScale()));
		const bool isMaximized = m_window->IsWindowMaximized();
		ImDrawList* drawList = ImGui::GetWindowDrawList();

		constexpr int buttonCount = static_cast<int>(WindowButton::Count);
		const ImVec2 buttonsMin(m_titleBar.max.x - width * buttonCount, m_titleBar.min.y);
		AddTitleBarInteractiveRect(buttonsMin, m_titleBar.max);

		for (int index = 0; index < buttonCount; ++index)
		{
			const auto button = static_cast<WindowButton>(index);
			const ImVec2 min(buttonsMin.x + width * index, buttonsMin.y);
			const ImVec2 max(min.x + width, m_titleBar.max.y);

			ImGui::SetCursorScreenPos(min);
			ImGui::PushID(index);
			const bool isClicked = ImGui::InvisibleButton("##WindowButton", ImVec2(width, height));
			ImGui::PopID();
			const bool isMaximizeButton = button == WindowButton::Maximize;
			if (isMaximizeButton) m_maximizeButtonRect = {min, max};
			const bool isHovered = ImGui::IsItemHovered() || (isMaximizeButton && m_window->IsMaximizeButtonHovered());
			const bool isHeld = ImGui::IsItemActive() || (isMaximizeButton && m_window->IsMaximizeButtonPressed());

			const bool isHighlighted = isHovered || isHeld;
			const bool isCloseHighlighted = button == WindowButton::Close && isHighlighted;
			if (isCloseHighlighted)
				drawList->AddRectFilled(min, max, ImGui::GetColorU32(colors.danger));
			else if (isHighlighted)
				drawList->AddRectFilled(min, max,
				                        ImGui::GetColorU32(isHeld ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered));

			const ImU32 glyphColor = ImGui::GetColorU32(isCloseHighlighted ? kWindowCloseGlyphHovered : colors.text);
			const ImVec2 center(ImFloor((min.x + max.x) * 0.5f) + 0.5f, ImFloor((min.y + max.y) * 0.5f) + 0.5f);
			const ImVec2 glyphMin(center.x - halfGlyph, center.y - halfGlyph);
			const ImVec2 glyphMax(center.x + halfGlyph, center.y + halfGlyph);

			switch (button)
			{
			case WindowButton::Minimize:
				drawList->AddLine(ImVec2(glyphMin.x, center.y), ImVec2(glyphMax.x, center.y), glyphColor, thickness);
				if (isClicked) m_window->Minimize();
				break;

			case WindowButton::Maximize:
				if (isMaximized)
				{
					const float offset = ImFloor(halfGlyph * kWindowButtonRestoreOffset);
					drawList->AddRect(ImVec2(glyphMin.x, glyphMin.y + offset), ImVec2(glyphMax.x - offset, glyphMax.y),
					                  glyphColor, 0.0f, 0, thickness);
					drawList->PathLineTo(ImVec2(glyphMin.x + offset, glyphMin.y + offset));
					drawList->PathLineTo(ImVec2(glyphMin.x + offset, glyphMin.y));
					drawList->PathLineTo(ImVec2(glyphMax.x, glyphMin.y));
					drawList->PathLineTo(ImVec2(glyphMax.x, glyphMax.y - offset));
					drawList->PathLineTo(ImVec2(glyphMax.x - offset, glyphMax.y - offset));
					drawList->PathStroke(glyphColor, 0, thickness);
				}
				else
				{
					drawList->AddRect(glyphMin, glyphMax, glyphColor, 0.0f, 0, thickness);
				}
				if (isClicked) m_window->ToggleMaximize();
				break;

			case WindowButton::Close:
				drawList->AddLine(glyphMin, glyphMax, glyphColor, thickness);
				drawList->AddLine(ImVec2(glyphMin.x, glyphMax.y), ImVec2(glyphMax.x, glyphMin.y), glyphColor, thickness);
				if (isClicked) m_window->RequestClose();
				break;

			default:
				break;
			}
		}
	}

	void EditorLayer::AddTitleBarInteractiveRect(const ImVec2& min, const ImVec2& max)
	{
		m_titleBarInteractiveRects.push_back({min, max});
	}

	WindowHitArea EditorLayer::HitTestTitleBar(int32_t x, int32_t y) const
	{
		const ImVec2 point(static_cast<float>(x), static_cast<float>(y));
		const auto contains = [&point](const TitleBarRect& rect)
		{ return point.x >= rect.min.x && point.x < rect.max.x && point.y >= rect.min.y && point.y < rect.max.y; };

		if (!contains(m_titleBar)) return WindowHitArea::Client;
		if (contains(m_maximizeButtonRect)) return WindowHitArea::MaximizeButton;
		for (const TitleBarRect& rect : m_titleBarInteractiveRects)
		{
			if (contains(rect)) return WindowHitArea::Client;
		}

		return WindowHitArea::Caption;
	}

	void EditorLayer::TogglePlayMode()
	{
		if (m_context->mode == EditorMode::Play || m_playStartPending)
		{
			SetMode(EditorMode::Edit);
		}
		else if (m_context->CanEdit())
		{
			CommitPendingEdits();
			m_scriptEngine->ReloadChangedScripts();
			if (m_scriptEngine->IsReloadPending())
				m_playStartPending = true;
			else
				SetMode(EditorMode::Play);
		}
	}

	void EditorLayer::SetMode(EditorMode mode)
	{
		m_playStartPending = false;
		if (m_context->mode == mode) return;
		CommitPendingEdits();

		ECS::World& world = m_context->world;
		if (mode == EditorMode::Play)
		{
			m_sceneSnapshot.Capture(world, m_context->windowCameras);
			m_runtimeLevelLoader->BeginPlay();
			world.NotifyPlayStarted();
		}
		else
		{
			m_runtimeLevelLoader->EndPlay();
			world.NotifyPlayStopping();
			m_sceneSnapshot.Restore(world);
			m_context->selection.RemoveInvalid(world.GetRegistry());
			m_focusPlayViewport = false;
			m_showPlayConsole = false;
		}

		m_context->mode = mode;
		NENE_LOG_INFO("Editor switched to {} mode", mode == EditorMode::Play ? "Play" : "Edit");

		if (m_onModeChanged) m_onModeChanged(mode);
	}

	void EditorLayer::CommitPendingEdits()
	{
		for (auto& entry : m_panels) entry.panel->CommitPendingEdits(*m_context);
	}

	void EditorLayer::HandleShortcuts()
	{
		if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_P, ImGuiInputFlags_RouteGlobal))
			TogglePlayMode();

		if (!m_context->CanEdit()) return;
		if (!ImGui::GetIO().WantTextInput && !ImGui::IsAnyItemActive() && !ImGuizmo::IsUsing())
		{
			if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_D, ImGuiInputFlags_RouteGlobal))
			{
				CommitPendingEdits();
				DuplicateSelection(*m_context);
			}
			else if (ImGui::Shortcut(ImGuiKey_Delete, ImGuiInputFlags_RouteGlobal))
			{
				CommitPendingEdits();
				DeleteSelection(*m_context);
			}
		}
		if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_R, ImGuiInputFlags_RouteGlobal))
			ReloadScripts();
		if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S, ImGuiInputFlags_RouteGlobal))
			SaveScene(true);
		else if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, ImGuiInputFlags_RouteGlobal))
			SaveScene(false);
		if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O, ImGuiInputFlags_RouteGlobal))
			RequestSceneAction(SceneAction::Load);

		if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, ImGuiInputFlags_RouteGlobal)) m_history.Undo(m_context->world);
		if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y, ImGuiInputFlags_RouteGlobal) ||
		    ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, ImGuiInputFlags_RouteGlobal))
			m_history.Redo(m_context->world);
	}

	void EditorLayer::DrawDockSpace()
	{
		const ImGuiID dockSpaceId = ImHashStr(kDockSpaceName);
		ImGuiViewport* viewport = ImGui::GetMainViewport();
		const float margin = ImGui::GetStyle().DockingSeparatorSize;

		if (!m_layoutInitialized &&
		    eastl::none_of(m_panels.begin(), m_panels.end(), [](const PanelEntry& entry)
		                 { return ImGui::FindWindowSettingsByID(ImHashStr(entry.windowTitle.c_str())) != nullptr; }))
			ImGui::DockBuilderRemoveNode(dockSpaceId);

		if (ImGui::DockBuilderGetNode(dockSpaceId) == nullptr)
			BuildDefaultLayout(dockSpaceId, ComputeDockSpaceSize());
		else if (!m_layoutInitialized)
		{
			for (const auto& entry : m_panels)
			{
				if (ImGui::FindWindowSettingsByID(ImHashStr(entry.windowTitle.c_str())) != nullptr) continue;
				const auto* centralNode = ImGui::DockBuilderGetCentralNode(dockSpaceId);
				ImGuiID nodeId = centralNode != nullptr ? centralNode->ID : dockSpaceId;
				for (const auto& other : m_panels)
				{
					if (other.panel->GetDefaultDockSlot() != entry.panel->GetDefaultDockSlot()) continue;
					if (const auto* settings = ImGui::FindWindowSettingsByID(ImHashStr(other.windowTitle.c_str()));
					    settings && settings->DockId)
					{
						nodeId = settings->DockId;
						break;
					}
				}
				ImGui::DockBuilderDockWindow(entry.windowTitle.c_str(), nodeId);
			}
			ImGui::DockBuilderFinish(dockSpaceId);
		}
		m_layoutInitialized = true;

		const ImVec2 workMax(viewport->WorkPos.x + viewport->WorkSize.x, viewport->WorkPos.y + viewport->WorkSize.y);
		ImGui::GetBackgroundDrawList(viewport)->AddRectFilled(
		    viewport->WorkPos, workMax, ImGui::GetColorU32(m_themeService.GetColors().backgroundSunken));

		if (m_focusPlayViewport)
		{
			ImGui::DockSpace(dockSpaceId, ImVec2(), ImGuiDockNodeFlags_KeepAliveOnly);
			return;
		}

		ImGui::SetNextWindowPos(viewport->WorkPos);
		ImGui::SetNextWindowSize(viewport->WorkSize);
		ImGui::SetNextWindowViewport(viewport->ID);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(margin, margin));
		ImGui::Begin(kDockHostName, nullptr, kDockHostFlags);
		ImGui::PopStyleVar(3);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0, 0, 0, 0));
		ImGui::DockSpace(dockSpaceId, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_PassthruCentralNode);
		ImGui::PopStyleColor(2);
		ImGui::End();
	}

	void EditorLayer::BuildDefaultLayout(ImGuiID dockSpaceId, const ImVec2& size)
	{
		ImGui::DockBuilderAddNode(dockSpaceId, ImGuiDockNodeFlags_DockSpace);
		ImGui::DockBuilderSetNodeSize(dockSpaceId, size);

		ImGuiID centerId = dockSpaceId;
		const float sideDockWidth = ScaledSize(kMinSideDockWidth);
		const float leftRatio = eastl::clamp(sideDockWidth / size.x, kLeftDockRatio, kMaxSideDockRatio);
		const ImGuiID leftId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Left, leftRatio, nullptr, &centerId);
		const float remainingWidth = size.x * (1.0f - leftRatio);
		const float rightRatio = eastl::clamp(sideDockWidth / remainingWidth, kRightDockRatio, kMaxSideDockRatio);
		const ImGuiID rightId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Right, rightRatio, nullptr, &centerId);
		const ImGuiID bottomId =
		    ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Down, kBottomDockRatio, nullptr, &centerId);

		for (const auto& entry : m_panels)
		{
			ImGuiID nodeId = centerId;
			switch (entry.panel->GetDefaultDockSlot())
			{
			case EditorDockSlot::Left:
				nodeId = leftId;
				break;
			case EditorDockSlot::Right:
				nodeId = rightId;
				break;
			case EditorDockSlot::Bottom:
				nodeId = bottomId;
				break;
			case EditorDockSlot::Center:
				break;
			}

			ImGui::DockBuilderDockWindow(entry.windowTitle.c_str(), nodeId);
		}

		ImGui::DockBuilderFinish(dockSpaceId);

		const auto firstLeftPanel =
		    eastl::find_if(m_panels.begin(), m_panels.end(), [](const PanelEntry& entry)
		                 { return entry.isOpen && entry.panel->GetDefaultDockSlot() == EditorDockSlot::Left; });
		if (ImGuiDockNode* leftNode = ImGui::DockBuilderGetNode(leftId);
		    leftNode != nullptr && firstLeftPanel != m_panels.end())
			leftNode->SelectedTabId = ImHashStr("#TAB", 0, ImHashStr(firstLeftPanel->windowTitle.c_str()));
	}

	bool* EditorLayer::GetSideDockVisibility(EditorDockSlot slot)
	{
		if (slot == EditorDockSlot::Left) return &m_showLeftDock;
		if (slot == EditorDockSlot::Right) return &m_showRightDock;
		return nullptr;
	}

	void EditorLayer::DrawPanels()
	{
		m_context->selection.RemoveInvalid(m_context->world.GetRegistry());
		for (auto& entry : m_panels) entry.panel->Update(*m_context);
		if (m_focusPlayViewport)
		{
			DrawFocusedPlayPanels();
			return;
		}

		const char* requestedFocus = nullptr;
		for (auto& entry : m_panels)
		{
			const bool* sideVisible = GetSideDockVisibility(entry.panel->GetDefaultDockSlot());
			if (!entry.isOpen || (sideVisible != nullptr && !*sideVisible)) continue;
			if (entry.focusRequested)
			{
				ImGui::SetNextWindowCollapsed(false);
				ImGui::SetNextWindowFocus();
				requestedFocus = entry.windowTitle.c_str();
				entry.focusRequested = false;
			}

			if (ImGui::Begin(entry.windowTitle.c_str(), &entry.isOpen, entry.panel->GetWindowFlags()))
			{
				entry.panel->Draw(*m_context);
				DrawDockedPanelCorners();
			}
			ImGui::End();
		}

		// A later tab can take focus as it reappears. Apply the explicit request after all panels are submitted.
		if (requestedFocus != nullptr) ImGui::SetWindowFocus(requestedFocus);
	}

	void EditorLayer::DrawFocusedPlayPanels()
	{
		const ImGuiViewport* viewport = ImGui::GetMainViewport();
		const float gap = ImGui::GetStyle().DockingSeparatorSize;
		const ImVec2 size = ComputeDockSpaceSize();
		const ImVec2 pos(viewport->WorkPos.x + gap, viewport->WorkPos.y + gap);
		const float consoleHeight = m_showPlayConsole ? size.y * kFocusedConsoleHeightRatio : 0.0f;
		const float viewportHeight = (eastl::max)(1.0f, size.y - consoleHeight - (m_showPlayConsole ? gap : 0.0f));

		for (auto& entry : m_panels)
		{
			if (auto* scene = dynamic_cast<ViewportPanel*>(entry.panel.get()))
			{
				ImGui::SetNextWindowViewport(viewport->ID);
				ImGui::SetNextWindowPos(pos);
				ImGui::SetNextWindowSize(ImVec2(size.x, viewportHeight));
				const ImGuiWindowFlags flags = kFocusedPanelFlags | ImGuiWindowFlags_NoTitleBar | scene->GetWindowFlags();
				if (ImGui::Begin(kFocusedViewportName, nullptr, flags)) scene->DrawPlayPreview(*m_context);
				ImGui::End();
			}
			else if (auto* console = dynamic_cast<ConsolePanel*>(entry.panel.get()); console && m_showPlayConsole)
			{
				ImGui::SetNextWindowViewport(viewport->ID);
				ImGui::SetNextWindowPos(ImVec2(pos.x, pos.y + viewportHeight + gap));
				ImGui::SetNextWindowSize(ImVec2(size.x, consoleHeight));
				if (ImGui::Begin(kFocusedConsoleName, &m_showPlayConsole, kFocusedPanelFlags)) console->Draw(*m_context);
				ImGui::End();
				if (!m_showPlayConsole) ImGui::SetWindowFocus(kFocusedViewportName);
			}
		}
	}

	void EditorLayer::DrawDockedPanelCorners() const
	{
		const ImGuiWindow* window = ImGui::GetCurrentWindow();
		const float radius = ImGui::GetStyle().WindowRounding;
		if (!window->DockIsActive || window->DockNode == nullptr || radius <= 0.0f) return;

		const EditorThemeColorsConfig& colors = m_themeService.GetColors();
		const ImRect rect = window->DockNode->Rect();
		const ImU32 color = ImGui::GetColorU32(colors.backgroundSunken);
		ImDrawList* drawList = window->DrawList;
		drawList->PushClipRect(rect.Min, rect.Max, false);
		FillCornerMask(drawList, rect.Min, 1.0f, 1.0f, radius, color);
		FillCornerMask(drawList, ImVec2(rect.Max.x, rect.Min.y), -1.0f, 1.0f, radius, color);
		FillCornerMask(drawList, ImVec2(rect.Min.x, rect.Max.y), 1.0f, -1.0f, radius, color);
		FillCornerMask(drawList, rect.Max, -1.0f, -1.0f, radius, color);

		const float baseBorderSize = m_themeService.GetMetrics().panelBorderSize;
		const float borderSize =
		    baseBorderSize > 0.0f ? (eastl::max)(1.0f, ImTrunc(baseBorderSize * m_themeService.GetDpiScale())) : 0.0f;
		if (borderSize > 0.0f)
		{
			const bool isFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
			const ImVec4& borderColor = isFocused ? colors.accentPlay : colors.border;
			const float inset = borderSize * 0.5f;
			drawList->AddRect(ImVec2(rect.Min.x + inset, rect.Min.y + inset),
			                  ImVec2(rect.Max.x - inset, rect.Max.y - inset), ImGui::GetColorU32(borderColor), radius,
			                  0, borderSize);
		}
		drawList->PopClipRect();
	}

	void EditorLayer::ApplyInputCapture()
	{
		if (m_uiInput == nullptr) return;

		ImGuiIO& io = ImGui::GetIO();
		m_uiInput->SetMouseCaptured(io.WantCaptureMouse && !m_context->isViewportHovered);
		m_uiInput->SetKeyboardCaptured(io.WantCaptureKeyboard && !m_context->isViewportFocused);

		if (m_context->isViewportFocused)
			io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
		else
			io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	}

} // namespace NeneEngine
