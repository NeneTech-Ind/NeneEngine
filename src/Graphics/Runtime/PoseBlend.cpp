// PoseBlend.cpp

#include "Graphics/Runtime/PoseBlend.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <ozz/animation/runtime/blending_job.h>
#include <ozz/animation/runtime/skeleton.h>

namespace NeneEngine
{
	namespace
	{

		bool Overlaps(ozz::span<const ozz::math::SoaTransform> input,
		              ozz::span<const ozz::math::SoaTransform> output) noexcept
		{
			const std::less<const ozz::math::SoaTransform*> less;
			return less(input.begin(), output.end()) && less(output.begin(), input.end());
		}

	} // namespace

	bool BlendLocalPoses(ozz::span<const ozz::math::SoaTransform> source,
	                     ozz::span<const ozz::math::SoaTransform> target, double targetWeight,
	                     ozz::span<ozz::math::SoaTransform> output) noexcept
	{
		const auto size = source.size();
		if (size == 0 || size > ozz::animation::Skeleton::kMaxSoAJoints || target.size() != size ||
		    output.size() < size || !std::isfinite(targetWeight))
			return false;

		const auto result = output.first(size);
		if (Overlaps(source, result) || Overlaps(target, result)) return false;

		if (targetWeight <= 0.0)
		{
			std::copy(source.begin(), source.end(), result.begin());
			return true;
		}
		if (targetWeight >= 1.0)
		{
			std::copy(target.begin(), target.end(), result.begin());
			return true;
		}

		ozz::animation::BlendingJob::Layer layers[2];
		layers[0].transform = source;
		layers[0].weight = static_cast<float>(1.0 - targetWeight);
		layers[1].transform = target;
		layers[1].weight = static_cast<float>(targetWeight);

		ozz::animation::BlendingJob job;
		job.layers = ozz::make_span(layers);
		job.rest_pose = source;
		job.output = result;
		return job.Run();
	}

	bool PoseTransition::Start(double durationSeconds) noexcept
	{
		if (!std::isfinite(durationSeconds) || durationSeconds < 0.0) return false;

		m_durationSeconds = durationSeconds;
		m_elapsedSeconds = 0.0;
		m_state = durationSeconds > 0.0 ? State::Blending : State::Finished;
		return true;
	}

	void PoseTransition::Update(double deltaTimeSeconds) noexcept
	{
		if (!IsBlending() || !std::isfinite(deltaTimeSeconds) || deltaTimeSeconds <= 0.0) return;

		m_elapsedSeconds = std::min(m_elapsedSeconds + deltaTimeSeconds, m_durationSeconds);
		if (m_elapsedSeconds >= m_durationSeconds) m_state = State::Finished;
	}

	double PoseTransition::GetTargetWeight() const noexcept
	{
		if (IsFinished()) return 1.0;
		if (IsBlending()) return m_elapsedSeconds / m_durationSeconds;
		return 0.0;
	}

} // namespace NeneEngine
