// AnimationStateMachineLoader.cpp

#include "Graphics/Loaders/AnimationStateMachineLoader.h"

#include "Graphics/Loaders/AnimatedModelLoader.h"

#include <cmath>
#include <format>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace NeneEngine
{
	namespace
	{
		using State = AnimationStateMachine::State;
		using Condition = AnimationStateMachine::Condition;

		State ReadState(std::string_view name)
		{
			for (const auto state : {State::Idle, State::Move, State::Action})
				if (name == AnimationStateMachine::StateName(state)) return state;
			throw std::runtime_error(std::format("Unknown animation state '{}'", name));
		}

		Condition ReadCondition(std::string_view name)
		{
			if (name == "Moving") return Condition::Moving;
			if (name == "NotMoving") return Condition::NotMoving;
			if (name == "ActionRequested") return Condition::ActionRequested;
			if (name == "FinishedAndMoving") return Condition::FinishedAndMoving;
			if (name == "FinishedAndNotMoving") return Condition::FinishedAndNotMoving;
			throw std::runtime_error(std::format("Unknown transition condition '{}'", name));
		}
	} // namespace

	AnimationStateMachine LoadAnimationStateMachineFromFile(const std::filesystem::path& path,
	                                                        const eastl::shared_ptr<const ImportedAnimatedModel>& model,
	                                                        const std::array<std::string_view, 3>& defaultClips)
	{
		if (!model) throw std::runtime_error("Missing animated model");
		std::ifstream stream(path);
		if (!stream) throw std::runtime_error("Cannot open animation state machine");
		const auto json = nlohmann::json::parse(stream);
		const auto& states = json.at("states");
		const auto& transitions = json.at("transitions");
		if (!states.is_array() || !transitions.is_array())
			throw std::runtime_error("Expected arrays of states and transitions");

		AnimationStateMachine machine;
		if (json.contains("transitionDuration") && !json.at("transitionDuration").is_number())
			throw std::runtime_error("Expected a numeric transition duration");
		machine.transitionDurationSeconds = json.value("transitionDuration", machine.transitionDurationSeconds);
		if (!std::isfinite(machine.transitionDurationSeconds) || machine.transitionDurationSeconds < 0.0)
			throw std::runtime_error("Invalid transition duration");

		for (const auto& entry : states)
		{
			const auto name = entry.at("name").get<std::string>();
			const auto index = static_cast<unsigned>(ReadState(name));
			auto& playback = machine.states[index];
			if (playback.clip) throw std::runtime_error(std::format("Duplicate state '{}'", name));
			const auto clipName = entry.value("clip", std::string(defaultClips[index]));
			const auto* clip = model->FindClip(clipName);
			if (!clip || clipName.empty())
				throw std::runtime_error(
				    std::format("Animation clip '{}' for state '{}' was not found", clipName, name));
			playback.clip = eastl::shared_ptr<const AnimationClip>(model, clip);
			playback.mode = entry.at("loop").get<bool>() ? ClipPlayer::Mode::Loop : ClipPlayer::Mode::OneShot;
		}

		const auto requireState = [&](const std::string& name)
		{
			const auto state = ReadState(name);
			if (!machine.Get(state).clip) throw std::runtime_error(std::format("Undefined state '{}'", name));
			return state;
		};
		machine.initialState = requireState(json.at("initialState").get<std::string>());
		for (const auto& entry : transitions)
			machine.transitions.push_back({requireState(entry.at("from").get<std::string>()),
			                               requireState(entry.at("to").get<std::string>()),
			                               ReadCondition(entry.at("condition").get<std::string>())});
		return machine;
	}
} // namespace NeneEngine
