// EditorUnsavedSceneFlow.cpp

#include "Editor/EditorUnsavedSceneFlow.h"

#include <utility>

namespace NeneEngine
{
	EditorUnsavedSceneFlow::SceneAction EditorUnsavedSceneFlow::Request(SceneAction action, bool dirty)
	{
		if (HasPendingAction()) return SceneAction::None;
		if (!dirty) return action;

		m_pendingAction = action;
		return SceneAction::None;
	}

	eastl::optional<EditorUnsavedSceneFlow::SceneAction> EditorUnsavedSceneFlow::Resolve(
	    Decision decision, std::string saveError)
	{
		if (!HasPendingAction()) return eastl::nullopt;
		if (decision == Decision::SaveFailed)
		{
			m_saveError = std::move(saveError);
			return eastl::nullopt;
		}

		const SceneAction action = std::exchange(m_pendingAction, SceneAction::None);
		m_saveError.clear();
		return decision == Decision::Cancel ? SceneAction::None : action;
	}
} // namespace NeneEngine
