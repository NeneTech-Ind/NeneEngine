#pragma once

#include "Core/EASTLStdHash.h"

#include <EASTL/optional.h>
#include <EASTL/unordered_map.h>
#include <EASTL/vector.h>
#include <filesystem>
#include <string>
#include <string_view>

namespace NeneEngine
{
	using ScriptWriteTime = eastl::optional<std::filesystem::file_time_type>;

	struct ScriptReloadOptions
	{
		bool forceAll = false;
		eastl::vector<std::filesystem::path> targets;
	};

	struct TrackedScriptSource
	{
		std::filesystem::path path;
		ScriptWriteTime lastAttemptedWriteTime;
		eastl::vector<std::string> modules;
	};

	struct TrackedScriptModule
	{
		std::filesystem::path path;
		ScriptWriteTime lastAttemptedWriteTime;
		bool needsPreparation = false;
	};

	struct ScriptReloadRequest
	{
		std::filesystem::path scriptsRoot;
		std::string moduleSearchPath;
		ScriptReloadOptions options;
		eastl::vector<TrackedScriptSource> scripts;
		eastl::unordered_map<std::string, TrackedScriptModule> modules;
	};

	struct PreparedScriptChunk
	{
		std::filesystem::path path;
		ScriptWriteTime writeTime;
		eastl::vector<char> bytecode;
		std::string error;
	};

	struct ScriptReloadResult
	{
		eastl::unordered_map<std::filesystem::path, PreparedScriptChunk, std::hash<std::filesystem::path>> scripts;
		eastl::unordered_map<std::string, PreparedScriptChunk> modules;
		bool sourcesChangedDuringRead = false;
	};

	[[nodiscard]] ScriptWriteTime ReadScriptWriteTime(const std::filesystem::path& path);
	[[nodiscard]] std::filesystem::path FindScriptModulePath(std::string_view searchPath, std::string name);
	[[nodiscard]] PreparedScriptChunk PrepareScriptChunk(const std::filesystem::path& path);
	[[nodiscard]] ScriptReloadResult PrepareScriptReload(const ScriptReloadRequest& request);

} // namespace NeneEngine
