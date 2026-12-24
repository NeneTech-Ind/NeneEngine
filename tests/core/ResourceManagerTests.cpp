#include "Core/ResourceManager.h"

#include <exception>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace
{
	struct TestResource
	{
		std::string sourcePath;
		int loadNumber;
	};

	struct OtherResource
	{
		std::string sourcePath;
	};

	void Require(bool condition, const char* message)
	{
		if (!condition) throw std::runtime_error(message);
	}

	void CheckResourceKeys()
	{
		using namespace NeneEngine;
		auto& resources = ResourceManager::GetInstance();
		const auto loadCount = std::make_shared<int>(0);
		resources.RegisterLoader<TestResource>([loadCount](const std::string& path)
		                                      { return TestResource{path, ++*loadCount}; });
		resources.RegisterLoader<OtherResource>([](const std::string& path) { return OtherResource{path}; });

		const auto relativePath = std::filesystem::path(u8"resource-\u30e2\u30c7\u30eb") / "mesh.obj";
		const auto relative = GenericPathToUtf8(relativePath);
		const auto absolute = GenericPathToUtf8(std::filesystem::absolute(relativePath));
		const auto equivalent =
		    GenericPathToUtf8(relativePath.parent_path() / "unused" / ".." / relativePath.filename());

		const auto first = resources.Load<TestResource>(equivalent);
		Require(first && first->GetData().sourcePath == equivalent, "Loader must receive the original path");
		Require(resources.Load<TestResource>(relative) == first && resources.Load<TestResource>(absolute) == first,
		        "Equivalent Unicode paths must share a cached resource");
		Require(*loadCount == 1, "Equivalent paths must invoke the loader only once");

		const auto other = resources.Load<OtherResource>(absolute);
		Require(other && other->GetData().sourcePath == absolute, "Resource types must have independent caches");
		resources.Invalidate<TestResource>(absolute);
		const auto reloaded = resources.Load<TestResource>(relative);
		Require(reloaded && reloaded != first && reloaded->GetData().loadNumber == 2 && *loadCount == 2,
		        "Invalidating an equivalent path must reload the resource");
		Require(resources.Load<OtherResource>(equivalent) == other, "Invalidation must preserve other resource types");
	}
}

int main()
{
	try
	{
		CheckResourceKeys();
		return 0;
	}
	catch (const std::exception& exception)
	{
		std::cerr << exception.what() << '\n';
		return 1;
	}
}
