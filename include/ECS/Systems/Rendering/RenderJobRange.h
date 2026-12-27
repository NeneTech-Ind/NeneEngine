#pragma once

#include "Core/JobSystem.h"

namespace NeneEngine::ECS
{
	inline constexpr uint32_t kMinRenderJobRange = 256;

	inline void ForEachRenderRange(JobSystem* jobs, const char* name, uint32_t count,
	                               const JobSystem::RangeFunction& function)
	{
		if (count == 0) return;
		if (jobs && count > kMinRenderJobRange)
		{
			const JobHandle job = jobs->ParallelFor(name, count, kMinRenderJobRange, function);
			if (job.IsValid())
			{
				jobs->Wait(job);
				return;
			}
		}
		function(0, count);
	}
}
