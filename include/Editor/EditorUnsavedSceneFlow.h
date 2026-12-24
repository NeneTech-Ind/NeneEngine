// EditorUnsavedSceneFlow.h

#pragma once

#include <EASTL/optional.h>
#include <string>

namespace NeneEngine
{
	class EditorUnsavedSceneFlow
	{
	  public:
		enum class SceneAction
		{
			None,
			Load,
			Exit
		};

		enum class Decision
		{
			Saved,
			SaveFailed,
			Discard,
			Cancel
		};

		[[nodiscard]] SceneAction Request(SceneAction action, bool dirty);
		[[nodiscard]] eastl::optional<SceneAction> Resolve(Decision decision, std::string saveError = {});
		[[nodiscard]] bool HasPendingAction() const { return m_pendingAction != SceneAction::None; }
		[[nodiscard]] const std::string& GetSaveError() const { return m_saveError; }

	  private:
		SceneAction m_pendingAction = SceneAction::None;
		std::string m_saveError;
	};
} // namespace NeneEngine
