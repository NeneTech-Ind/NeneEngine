// InputDevice.h

#pragma once

#include "Input/KeyCode.h"

#include <EASTL/unordered_set.h>
#include <glm/glm.hpp>

namespace NeneEngine
{

	class InputDevice
	{
	  public:
		void NotifyKeyDown(KeyCode key);
		void NotifyKeyUp(KeyCode key);
		void NotifyMouseMove(glm::vec2 position);
		void NotifyMouseDelta(glm::vec2 delta, glm::vec2 position);
		void EndFrame();
		void SetFocused(bool focused);
		void SetMouseCaptured(bool captured) { m_isMouseCaptured = captured; }
		void SetKeyboardCaptured(bool captured) { m_isKeyboardCaptured = captured; }
		void ResetState();
		void ResetMouseState();

		bool IsKeyDown(KeyCode key) const;
		bool IsKeyPressed(KeyCode key) const;
		bool IsFocused() const { return m_isFocused; }
		glm::vec2 GetMousePosition() const { return m_mousePosition; }
		glm::vec2 GetMouseDelta() const { return m_mouseDelta; }

	  private:
		eastl::unordered_set<KeyCode> m_pressedKeys;
		eastl::unordered_set<KeyCode> m_pressedThisFrame;
		glm::vec2 m_mousePosition = {0.0f, 0.0f};
		glm::vec2 m_mouseDelta = {0.0f, 0.0f};
		bool m_hasMousePosition = false;
		bool m_isFocused = true;
		bool m_isMouseCaptured = false;
		bool m_isKeyboardCaptured = false;
	};

} // namespace NeneEngine
