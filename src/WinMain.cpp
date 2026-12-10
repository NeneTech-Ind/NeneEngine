#include "App/NeneEngineApp.h"
#include "BuildInfo.h"
#include "Core/PathResolver.h"
#include "Core/Profiler.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace
{
	bool HasCommandLineFlag(LPWSTR commandLine, std::wstring_view flag)
	{
		if (commandLine == nullptr || *commandLine == L'\0') return false;

		std::wistringstream input(commandLine);
		std::wstring argument;
		while (input >> argument)
		{
			if (argument == flag) return true;
		}

		return false;
	}

	void WaitForProfilerConnection()
	{
#ifdef NENEENGINE_ENABLE_TRACY
		constexpr auto kWaitTimeout = std::chrono::seconds{30};
		constexpr auto kPollInterval = std::chrono::milliseconds{10};
		const auto deadline = std::chrono::steady_clock::now() + kWaitTimeout;

		OutputDebugStringA("30 seconds for the profiler to connect\n");
		while (!NENE_PROFILE_IS_CONNECTED())
		{
			if (std::chrono::steady_clock::now() >= deadline)
			{
				OutputDebugStringA("connection timed out\n");
				return;
			}

			std::this_thread::sleep_for(kPollInterval);
		}

		OutputDebugStringA("profiler connected\n");
#else
		OutputDebugStringA("profiler wait skipped because profiling is disabled\n");
#endif
	}

	void WriteCrashReport(const std::string& message)
	{
		std::filesystem::path temporaryPath;
		try
		{
			const auto reportPath = NeneEngine::GetCrashReportPath();
			const nlohmann::json report{
			    {"buildId", NeneEngine::BuildInfo::kBuildId},
			    {"sha", NeneEngine::BuildInfo::kGitSha},
			    {"message", message},
			};

			std::filesystem::create_directories(reportPath.parent_path());
			temporaryPath = reportPath;
			temporaryPath += ".tmp";
			std::ofstream output;
			output.exceptions(std::ios::failbit | std::ios::badbit);
			output.open(temporaryPath, std::ios::binary);
			output << report.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) << '\n';
			output.close();
			std::filesystem::rename(temporaryPath, reportPath);
		}
		catch (const std::exception& error)
		{
			std::error_code cleanupError;
			if (!temporaryPath.empty()) std::filesystem::remove(temporaryPath, cleanupError);
			std::cerr << "Could not write crash report: " << error.what() << '\n';
		}
	}

	void ReportFatalError(const std::string& message, bool showDialog)
	{
		std::cerr << message << "\n";
		WriteCrashReport(message);
		if (showDialog) MessageBoxA(nullptr, message.c_str(), "NeneEngine", MB_OK | MB_ICONERROR);
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR commandLine, int)
{
	const bool smokeTestMode = HasCommandLineFlag(commandLine, L"--smoke-test");
	const bool crashTestMode = HasCommandLineFlag(commandLine, L"--crash-test");
	const bool showFatalErrorDialog = !smokeTestMode && !crashTestMode;

	try
	{
		if (crashTestMode) throw std::runtime_error("Controlled crash test");
		if (HasCommandLineFlag(commandLine, L"--wait-for-profiler")) WaitForProfilerConnection();

		NeneEngine::NeneEngineApp app;
		if (!app.Init(1280, 720))
		{
			ReportFatalError("Failed to initialize the application. See the NeneEngine log in Local AppData or the logs folder next to the executable.",
			                 showFatalErrorDialog);
			return -1;
		}

		if (smokeTestMode) return 0;

		app.Run();
		return 0;
	}
	catch (const std::exception& e)
	{
		ReportFatalError(std::string("Fatal error: ") + e.what(), showFatalErrorDialog);
		return -1;
	}
	catch (...)
	{
		ReportFatalError("Fatal error: unknown exception", showFatalErrorDialog);
		return -1;
	}
}
