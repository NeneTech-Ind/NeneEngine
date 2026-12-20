// EditorScriptReloadFlow.cpp

#include "Editor/EditorScriptReloadFlow.h"

#include "Core/PathResolver.h"
#include "Scripting/ScriptEngine.h"

namespace NeneEngine
{
	namespace
	{
		constexpr auto kScriptReloadInterval = std::chrono::milliseconds{500};
	}

	void EditorScriptReloadFlow::RequestManualReload(ScriptEngine& scripts, EditorMode mode)
	{
		m_manualReloadGeneration = scripts.GetScriptCacheGeneration();
		if (mode == EditorMode::Play)
			scripts.ReloadChangedScripts();
		else
			scripts.ReloadAll();
	}

	void EditorScriptReloadFlow::PollChanges(ScriptEngine& scripts, bool canEdit,
	                                        std::chrono::steady_clock::time_point now)
	{
		if (!canEdit || m_playPending || m_manualReloadGeneration || now < m_nextReloadCheck) return;
		scripts.PollScriptChanges();
		m_nextReloadCheck = now + kScriptReloadInterval;
	}

	const EditorStatus& EditorScriptReloadFlow::UpdateStatus(const ScriptEngine& scripts, double now)
	{
		const auto* failedScript = scripts.FindFailedScript();
		if (m_manualReloadGeneration && !scripts.IsReloadPending())
		{
			if (failedScript == nullptr && scripts.GetScriptCacheGeneration() != *m_manualReloadGeneration)
				m_status = {EditorStatusKind::Success, "Lua scripts reloaded", now};
			m_manualReloadGeneration.reset();
		}
		if (failedScript != nullptr)
		{
			std::string message = "Lua script load failed: " + GenericPathToUtf8(*failedScript);
			if (m_status.message != message) m_status = {EditorStatusKind::Danger, std::move(message), now};
		}
		else if (m_status.kind == EditorStatusKind::Danger)
			m_status = {EditorStatusKind::Success, "Lua scripts reloaded", now};

		return m_status;
	}

	bool EditorScriptReloadFlow::PreparePlay(ScriptEngine& scripts)
	{
		scripts.ReloadChangedScripts();
		m_playPending = scripts.IsReloadPending();
		return !m_playPending;
	}

	bool EditorScriptReloadFlow::ConsumeReadyPlay(const ScriptEngine& scripts)
	{
		if (!m_playPending || scripts.IsReloadPending()) return false;
		m_playPending = false;
		return true;
	}
} // namespace NeneEngine
