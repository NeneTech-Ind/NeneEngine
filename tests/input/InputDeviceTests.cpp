#include "Input/InputDevice.h"

#include <exception>
#include <iostream>
#include <stdexcept>

namespace
{
	using NeneEngine::InputDevice;
	using NeneEngine::KeyCode;

	void Require(bool condition, const char* message)
	{
		if (!condition) throw std::runtime_error(message);
	}

	void CheckKeyboard()
	{
		InputDevice input;
		input.NotifyKeyDown(KeyCode::A);
		Require(input.IsKeyDown(KeyCode::A) && input.IsKeyPressed(KeyCode::A), "First key press must set both states");
		input.EndFrame();
		Require(input.IsKeyDown(KeyCode::A) && !input.IsKeyPressed(KeyCode::A), "Held key must survive EndFrame");
		input.NotifyKeyDown(KeyCode::A);
		Require(!input.IsKeyPressed(KeyCode::A), "Auto-repeat must not start a new press");
		input.SetKeyboardCaptured(true);
		input.NotifyKeyUp(KeyCode::A);
		input.NotifyKeyDown(KeyCode::A);
		Require(!input.IsKeyDown(KeyCode::A), "Capture must allow release and block new keyboard input");
		input.SetKeyboardCaptured(false);
		input.NotifyKeyDown(KeyCode::A);
		Require(input.IsKeyPressed(KeyCode::A), "Press after release must start a new edge");
		input.NotifyMouseDelta({1.0f, 2.0f}, {1.0f, 2.0f});
		input.SetFocused(false);
		Require(!input.IsFocused() && !input.IsKeyDown(KeyCode::A) && !input.IsKeyPressed(KeyCode::A) &&
		            input.GetMouseDelta() == glm::vec2(0.0f), "Focus loss must reset input state");
		input.SetFocused(true);
		input.NotifyKeyDown(KeyCode::A);
		Require(input.IsFocused() && input.IsKeyPressed(KeyCode::A), "Input must resume after regaining focus");
	}

	void CheckMouse()
	{
		InputDevice input;
		input.NotifyMouseMove({10.0f, 20.0f});
		Require(input.GetMouseDelta() == glm::vec2(0.0f), "First position must establish a baseline");
		input.NotifyMouseMove({12.0f, 23.0f});
		input.NotifyMouseDelta({1.0f, -1.0f}, {13.0f, 22.0f});
		Require(input.GetMouseDelta() == glm::vec2(3.0f, 2.0f), "Mouse movement must accumulate within a frame");
		input.EndFrame();
		Require(input.GetMouseDelta() == glm::vec2(0.0f) && input.GetMousePosition() == glm::vec2(13.0f, 22.0f),
		        "EndFrame must clear movement and preserve position");
		input.SetMouseCaptured(true);
		input.NotifyMouseMove({14.0f, 24.0f});
		input.NotifyKeyDown(KeyCode::MouseLeft);
		Require(input.GetMouseDelta() == glm::vec2(0.0f) && input.GetMousePosition() == glm::vec2(14.0f, 24.0f) &&
		            !input.IsKeyDown(KeyCode::MouseLeft), "Mouse capture must preserve position and block game input");
		input.NotifyKeyDown(KeyCode::A);
		input.SetMouseCaptured(false);
		input.NotifyKeyDown(KeyCode::MouseLeft);
		Require(input.IsKeyPressed(KeyCode::MouseLeft), "Mouse input must resume after capture");
		input.ResetMouseState();
		Require(!input.IsKeyDown(KeyCode::MouseLeft) && !input.IsKeyPressed(KeyCode::MouseLeft) &&
		            input.IsKeyDown(KeyCode::A) && input.IsKeyPressed(KeyCode::A), "Mouse reset must preserve keyboard state");
		input.NotifyMouseMove({50.0f, 60.0f});
		Require(input.GetMouseDelta() == glm::vec2(0.0f), "Mouse reset must discard the previous position baseline");
	}
}

int main()
{
	try
	{
		CheckKeyboard();
		CheckMouse();
		return 0;
	}
	catch (const std::exception& exception)
	{
		std::cerr << exception.what() << '\n';
		return 1;
	}
}
