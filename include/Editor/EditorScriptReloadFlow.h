// EditorScriptReloadFlow.h

#pragma once

#include "Editor/EditorContext.h"

#include <EASTL/optional.h>
#include <chrono>
#include <cstdint>

namespace NeneEngine
{
	class ScriptEngine;

	class EditorScriptReloadFlow
	{
	  public:
		void RequestManualReload(ScriptEngine& scripts, EditorMode mode);
		void PollChanges(ScriptEngine& scripts, bool canEdit, std::chrono::steady_clock::time_point now);
		[[nodiscard]] const EditorStatus& UpdateStatus(const ScriptEngine& scripts, double now);

		[[nodiscard]] bool PreparePlay(ScriptEngine& scripts);
		[[nodiscard]] bool ConsumeReadyPlay(const ScriptEngine& scripts);
		[[nodiscard]] bool IsPlayPending() const { return m_playPending; }
		void CancelPlay() { m_playPending = false; }

	  private:
		std::chrono::steady_clock::time_point m_nextReloadCheck{};
		eastl::optional<std::uint64_t> m_manualReloadGeneration;
		EditorStatus m_status;
		bool m_playPending = false;
	};
} // namespace NeneEngine
