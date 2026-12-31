#pragma once

#include <thread>

namespace NeneEngine
{
	class SplashScreen final
	{
	  public:
		enum class Stage { Startup, Scene, Graphics, Assets, Shaders, Editor, FirstFrame, Finished };

		explicit SplashScreen(bool enabled);
		~SplashScreen();
		static void SetStage(Stage stage);
		static void Close();

	  private:
		std::jthread m_thread;
	};
} // namespace NeneEngine
