#pragma once

#include <glm/vec4.hpp>
#include <optional>
#include <string>

namespace NeneEngine::ECS
{

	struct AnimationSceneClipsComponent
	{
		std::string modelPath;
		std::string idle;
		std::string move;
		std::string action;
		std::optional<glm::vec4> actionTint;
		bool liveControls = false;
		double startPhase = 0.0;
		std::string stateMachinePath;
	};

} // namespace NeneEngine::ECS
