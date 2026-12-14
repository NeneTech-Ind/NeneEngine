// PoseBlend.h

#pragma once

#include <ozz/base/maths/soa_transform.h>
#include <ozz/base/span.h>

namespace NeneEngine
{

	[[nodiscard]] bool BlendLocalPoses(ozz::span<const ozz::math::SoaTransform> source,
	                                   ozz::span<const ozz::math::SoaTransform> target, double targetWeight,
	                                   ozz::span<ozz::math::SoaTransform> output) noexcept;

	class PoseTransition
	{
	  public:
		[[nodiscard]] bool Start(double durationSeconds) noexcept;
		void Update(double deltaTimeSeconds) noexcept;

		[[nodiscard]] double GetTargetWeight() const noexcept;
		[[nodiscard]] bool IsBlending() const noexcept { return m_state == State::Blending; }
		[[nodiscard]] bool IsFinished() const noexcept { return m_state == State::Finished; }

	  private:
		enum class State
		{
			Idle,
			Blending,
			Finished
		};

		State m_state = State::Idle;
		double m_durationSeconds = 0.0;
		double m_elapsedSeconds = 0.0;
	};

} // namespace NeneEngine
