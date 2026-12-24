#include "Core/JobSystem.h"
#include "Graphics/Loaders/MeshLoader.h"

#include <stb_image.h>

#include <atomic>
#include <cstdint>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace
{
	void CheckModel()
	{
		const auto model = NeneEngine::LoadMeshPartsFromFile(NENE_TEST_FIXTURE_DIR "/translated-mesh-parts.gltf");
		if (model.parts.size() != 2) throw std::runtime_error("Expected two imported mesh parts");
		for (const auto& part : model.parts)
		{
			if (part.data.vertices.empty() || part.data.indices.empty())
				throw std::runtime_error("Imported mesh part has no geometry");
			for (const auto index : part.data.indices)
				if (index >= part.data.vertices.size()) throw std::runtime_error("Imported mesh index is out of bounds");
		}
	}

	void CheckJpeg(const char* path)
	{
		int width = 0;
		int height = 0;
		int channels = 0;
		const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
		    stbi_load(path, &width, &height, &channels, 0), &stbi_image_free);
		if (!pixels)
		{
			std::cerr << path << ": " << stbi_failure_reason() << '\n';
			throw std::runtime_error("JPEG decoding failed");
		}
		if (width != 1120 || height != 448 || channels != 3)
			throw std::runtime_error("Unexpected JPEG dimensions or channel count");
	}

	void CheckJobs()
	{
		constexpr uint32_t kItemCount = 100000;
		constexpr uint64_t kExpectedSum = static_cast<uint64_t>(kItemCount) * (kItemCount - 1) / 2;
		std::atomic<uint64_t> sum{0};
		NeneEngine::JobSystem jobs;
		jobs.Initialize();
		const auto job = jobs.ParallelFor("RuntimeLibraryTest", kItemCount, 1024,
		                                 [&sum](uint32_t begin, uint32_t end)
		                                 {
			                                 uint64_t rangeSum = 0;
			                                 for (uint32_t index = begin; index < end; ++index) rangeSum += index;
			                                 sum.fetch_add(rangeSum, std::memory_order_relaxed);
		                                 });
		jobs.Wait(job);
		jobs.Shutdown();
		if (job.HasFailed() || sum.load(std::memory_order_relaxed) != kExpectedSum)
			throw std::runtime_error("Parallel job failed or produced an incorrect sum");
	}
}

int main(int argc, char** argv)
{
	try
	{
		if (argc != 2) throw std::runtime_error("Expected a path to the JPEG fixture");
		CheckModel();
		CheckJpeg(argv[1]);
		CheckJobs();
		return 0;
	}
	catch (const std::exception& exception)
	{
		std::cerr << exception.what() << '\n';
		return 1;
	}
}
