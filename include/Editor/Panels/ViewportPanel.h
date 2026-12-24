// ViewportPanel.h

#pragma once

#include "Editor/IEditorPanel.h"
#include "Editor/Theme/EditorIcons.h"
#include "Editor/ViewportTransformEdit.h"
#include "Graphics/Runtime/RenderTypes.h"

namespace NeneEngine
{
	class IRenderAdapter;

	enum class GizmoSpace
	{
		Local,
		World
	};

	class ViewportPanel final : public IEditorPanel
	{
	  public:
		~ViewportPanel() override;
		[[nodiscard]] const char* GetName() const override { return "Viewport"; }
		[[nodiscard]] const char* GetIcon() const override { return NENE_ICON_VIEWPORT; }
		[[nodiscard]] EditorDockSlot GetDefaultDockSlot() const override { return EditorDockSlot::Center; }
		[[nodiscard]] ImGuiWindowFlags GetWindowFlags() const override
		{
			return ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
		}

		void Draw(EditorContext& context) override;
		void CommitPendingEdits(EditorContext& context) override;
		void DrawPlayPreview(EditorContext& context);
		void OnSceneLoaded() override { m_transformEdit.Clear(); }

	  private:
		void DrawViewport(EditorContext& context, bool showToolbar);
		void HandleShortcuts(const EditorContext& context);
		void DrawToolbar(const EditorContext& context);
		void DrawGizmo(EditorContext& context);

		GizmoOperation m_operation = GizmoOperation::Translate;
		GizmoSpace m_space = GizmoSpace::World;
		bool m_useSnap = false;

		ViewportTransformEdit m_transformEdit;
		IRenderAdapter* m_renderer = nullptr;
		RenderTarget m_target{};
		ImVec2 m_imagePosition{};
		ImVec2 m_imageSize{};
	};

} // namespace NeneEngine
