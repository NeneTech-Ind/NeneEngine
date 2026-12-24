#include "Core/ResourceManager.h"

#include <atomic>
#include <chrono>
#include <exception>
#include <filesystem>
#include <future>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

namespace NeneEngine
{
	struct ResourceManagerTestAccess
	{
		static size_t ActiveCount(ResourceManager& resources)
		{
			std::scoped_lock lock(resources.m_mutex);
			return resources.m_activeLoads.size();
		}

		template <typename T> static size_t ParticipantCount(ResourceManager& resources, const std::string& path)
		{
			std::scoped_lock lock(resources.m_mutex);
			const auto entry = resources.m_activeLoads.find({std::type_index(typeid(T)), resources.MakeResourceKey(path)});
			return entry == resources.m_activeLoads.end() ? 0 : entry->second.participants;
		}
	};
}

namespace
{
	using namespace std::chrono_literals;
	using NeneEngine::ResourceManager;
	using NeneEngine::ResourceManagerTestAccess;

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

	template <bool InvalidateDuringLoad> void CheckConcurrentLoads()
	{
		struct Resource {};
		struct LoadState
		{
			std::promise<void> entered;
			std::shared_future<void> release;
			std::atomic<int> calls{0};
		};

		auto& resources = ResourceManager::GetInstance();
		const auto baseline = ResourceManagerTestAccess::ActiveCount(resources);
		const auto state = std::make_shared<LoadState>();
		std::promise<void> release;
		state->release = release.get_future().share();
		auto entered = state->entered.get_future();
		const std::string path = "concurrent-resource";
		resources.RegisterLoader<Resource>([state, path](const std::string& requested)
		                                   {
			                                   if (requested == path && ++state->calls == 1)
			                                   {
				                                   state->entered.set_value();
				                                   if (state->release.wait_for(10s) != std::future_status::ready)
					                                   throw std::runtime_error("Timed out waiting to release loader");
			                                   }
			                                   return Resource{};
		                                   });

		auto first = std::async(std::launch::async, [&] { return resources.Load<Resource>(path); });
		const bool enteredInTime = entered.wait_for(2s) == std::future_status::ready;
		if constexpr (InvalidateDuringLoad) resources.Invalidate<Resource>(path);
		auto second = std::async(std::launch::async, [&] { return resources.Load<Resource>(path); });
		auto independent = std::async(std::launch::async, [&] { return resources.Load<Resource>("other-key"); });
		const bool independentCompleted = independent.wait_for(2s) == std::future_status::ready;
		const auto deadline = std::chrono::steady_clock::now() + 2s;
		bool sharedLock = false;
		while (!(sharedLock = ResourceManagerTestAccess::ParticipantCount<Resource>(resources, path) == 2) &&
		       std::chrono::steady_clock::now() < deadline)
			std::this_thread::sleep_for(1ms);

		release.set_value();
		const auto firstResult = first.get();
		const auto secondResult = second.get();
		Require(enteredInTime, "First loader did not start");
		Require(independentCompleted && independent.get(), "Different keys must load independently");
		Require(sharedLock, "Same-key requests must share one lock, including after invalidation");
		Require(firstResult && firstResult == secondResult && state->calls == 1,
		        "Same-key requests must reuse the result of the in-flight load");
		Require(ResourceManagerTestAccess::ActiveCount(resources) == baseline, "Completed loads left active locks");
	}

	void CheckFailedLoads()
	{
		struct MissingLoader {};
		struct RetryResource {};
		auto& resources = ResourceManager::GetInstance();
		const auto baseline = ResourceManagerTestAccess::ActiveCount(resources);
		Require(!resources.Load<MissingLoader>("no-loader"), "Missing loader must return no resource");
		Require(ResourceManagerTestAccess::ActiveCount(resources) == baseline, "Missing loader created an active lock");

		const auto attempts = std::make_shared<int>(0);
		resources.RegisterLoader<RetryResource>([attempts](const std::string& path)
		                                        {
			                                        if (path != "retry" || ++*attempts == 1)
				                                        throw std::runtime_error("Expected test load failure");
			                                        return RetryResource{};
		                                        });
		Require(!resources.Load<RetryResource>("retry"), "Throwing loader must return no resource");
		Require(ResourceManagerTestAccess::ActiveCount(resources) == baseline, "Throwing loader left an active lock");
		Require(static_cast<bool>(resources.Load<RetryResource>("retry")), "A failed key must be retryable");
		for (int index = 0; index < 1000; ++index)
			Require(!resources.Load<RetryResource>("failed-" + std::to_string(index)), "Expected a failed load");
		Require(ResourceManagerTestAccess::ActiveCount(resources) == baseline, "Failed paths left active locks");
	}
}

int main()
{
	try
	{
		CheckResourceKeys();
		CheckConcurrentLoads<false>();
		CheckConcurrentLoads<true>();
		CheckFailedLoads();
		return 0;
	}
	catch (const std::exception& exception)
	{
		std::cerr << exception.what() << '\n';
		return 1;
	}
}
