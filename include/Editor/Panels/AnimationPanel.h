// AnimationPanel.h

#pragma once

#include "Editor/IEditorPanel.h"
#include "Editor/Theme/EditorIcons.h"

namespace NeneEngine
{

	class AnimationPanel final : public IEditorPanel
	{
	  public:
		[[nodiscard]] const char* GetName() const override { return "Animation"; }
		[[nodiscard]] const char* GetIcon() const override { return NENE_ICON_PLAY; }
		[[nodiscard]] EditorDockSlot GetDefaultDockSlot() const override { return EditorDockSlot::Bottom; }

		void Draw(EditorContext& context) override;
	};

} // namespace NeneEngine
