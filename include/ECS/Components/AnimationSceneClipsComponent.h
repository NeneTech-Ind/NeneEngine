#pragma once

#include <string>

namespace NeneEngine::ECS
{

	struct AnimationSceneClipsComponent
	{
		std::string modelPath;
		std::string idle;
		std::string move;
		std::string action;
	};

} // namespace NeneEngine::ECS
