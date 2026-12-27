// ClipPlaybackTests.cpp

#include "Core/JobSystem.h"
#include "Core/LogHistorySink.h"
#include "Core/NeneLogger.h"
#include "Core/ResourceManager.h"
#include "ECS/Components/AnimationPlaybackComponent.h"
#include "ECS/Components/AnimationSceneClipsComponent.h"
#include "ECS/Components/CameraComponent.h"
#include "ECS/Components/MeshRendererComponent.h"
#include "ECS/Components/RigidbodyComponent.h"
#include "ECS/Components/SkinnedMeshComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/Systems/AnimationPlaybackSystem.h"
#include "ECS/Systems/PhysicsSystem.h"
#include "ECS/Systems/PlayerControllerSystem.h"
#include "ECS/Systems/RenderSystem.h"
#include "ECS/Systems/Rendering/RenderGeometryResolver.h"
#include "ECS/VisibilityRegistry.h"
#include "ECS/World.h"
#include "Graphics/Loaders/AnimatedModelLoader.h"
#include "Graphics/Runtime/ClipPlayer.h"
#include "Graphics/Runtime/MeshSkinning.h"
#include "Graphics/Runtime/SkeletonPose.h"
#include "Input/InputActions.h"
#include "Input/InputDevice.h"
#include "Input/InputManager.h"
#include "Scene/SceneSerializer.h"
#include "../TestRenderAdapter.h"

#include <EASTL/shared_ptr.h>
#include <glm/gtc/matrix_transform.hpp>
#include <ozz/animation/offline/animation_builder.h>
#include <ozz/animation/offline/raw_animation.h>
#include <ozz/animation/offline/raw_skeleton.h>
#include <ozz/animation/offline/skeleton_builder.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <iostream>
#include <limits>

namespace
{

	using NeneEngine::ClipPlayer;
	using Mode = ClipPlayer::Mode;
	using State = ClipPlayer::State;

	void Expect(bool condition, const char* message)
	{
		if (condition) return;

		std::cerr << message << '\n';
		std::exit(EXIT_FAILURE);
	}

	void ExpectConservativeBounds(const NeneEngine::PackedSkinnedGeometry& packed,
	                              const eastl::vector<glm::mat4>& palette, const NeneEngine::MeshData& cpuMesh)
	{
		const auto bounds = packed.ComputeLocalBounds({palette.data(), palette.size()});
		Expect(bounds.has_value(), "Expected a finite conservative box for the pose");
		for (const auto& vertex : cpuMesh.vertices)
			Expect(glm::all(glm::greaterThanEqual(vertex.position, bounds->min)) &&
			           glm::all(glm::lessThanEqual(vertex.position, bounds->max)),
			       "The conservative box must contain every CPU-deformed vertex");
	}

	void CheckPackedSkinnedGeometry()
	{
		using namespace NeneEngine;
		SkinnedMeshPart weighted;
		weighted.geometry.data.vertices = {
		    {{1.0f, 0.0f, 0.0f}}, {{0.0f, 1.0f, 0.0f}}, {{0.0f, 0.0f, 1.0f}}};
		weighted.geometry.data.indices = {0, 1, 2};
		weighted.influenceOffsets = {0, 5, 5, 6};
		weighted.influences = {{0, 1.0f}, {1, 2.0f}, {2, 3.0f}, {3, 4.0f}, {4, 5.0f}, {0, 2.0f}};

		MeshSkinBinding first{0, {{0}, {1}, {2}, {3}, {4}}};
		MeshSkinBinding second = first;
		second.meshIndex = 1;
		second.joints[0].inverseBindMatrix = glm::translate(glm::mat4(1.0f), glm::vec3(2.0f, -1.0f, 0.0f));

		auto secondPart = weighted;
		secondPart.meshIndex = 1;
		SkinnedMeshPart rigid;
		rigid.meshIndex = 2;
		rigid.geometry = weighted.geometry;
		const glm::mat4 parent = glm::translate(glm::mat4(1.0f), glm::vec3(-3.0f, 2.0f, 0.0f));
		const glm::mat4 child = glm::rotate(glm::mat4(1.0f), 0.6f, glm::vec3(0.0f, 0.0f, 1.0f));
		const eastl::vector<SkinnedModelNode> nodes = {{"parent", -1, parent, {2}}, {"child", 0, child, {2}}};

		const auto makeModel = [&](SkinnedMeshPart part, eastl::vector<MeshSkinBinding> bindings,
		                           eastl::vector<SkinnedModelNode> modelNodes)
		{
			ozz::animation::offline::RawSkeleton raw;
			raw.roots.resize(5);
			for (size_t i = 0; i < raw.roots.size(); ++i) raw.roots[i].name = std::to_string(i).c_str();
			auto skeleton = ozz::animation::offline::SkeletonBuilder{}(raw);
			Expect(static_cast<bool>(skeleton), "Expected a synthetic skeleton");
			return ImportedSkinnedModel(ImportedSkeleton(std::move(*skeleton), std::move(bindings)),
			                            {std::move(part), secondPart, rigid}, std::move(modelNodes));
		};

		const auto model = makeModel(weighted, {first, second}, nodes);
		const auto& packed = model.GetPackedGeometry();
		Expect(packed.has_value(), "Expected an immutable description for a valid synthetic model");
		const auto& geometry = packed->GetGeometry();
		const auto& ranges = packed->GetInfluenceRanges();
		const auto& influences = packed->GetInfluences();
		Expect(geometry.vertices.size() == 12 && ranges.size() == 12 && influences.size() == 12 &&
		           ranges[0].count == 5 && ranges[1].count == 0 && ranges[3].count == 5 &&
		           ranges[6].count == 0 && ranges[9].count == 0,
		       "Expected all influences, untouched vertices and both references to the rigid mesh");
		Expect(influences[ranges[0].first].paletteSlot != influences[ranges[3].first].paletteSlot,
		       "The same joint in two bindings must have independent palette slots");

		const auto compare = [&](const std::array<ozz::math::Float4x4, 5>& pose)
		{
			MeshData reference;
			eastl::vector<glm::mat4> palette;
			const ozz::span<const ozz::math::Float4x4> matrices{pose.data(), pose.size()};
			Expect(DeformSkinnedModel(model, matrices, reference) && packed->BuildPalette(matrices, palette),
			       "CPU deformation and packed palette build must succeed");
			Expect(reference.indices == geometry.indices && reference.vertices.size() == geometry.vertices.size(),
			       "Packed geometry must match the ordering and indices of the CPU mesh");
			ExpectConservativeBounds(*packed, palette, reference);
			for (size_t i = 0; i < geometry.vertices.size(); ++i)
			{
				const auto& vertex = geometry.vertices[i];
				glm::vec3 position = vertex.position;
				if (ranges[i].count != 0)
				{
					position = glm::vec3(0.0f);
					for (uint32_t j = 0; j < ranges[i].count; ++j)
					{
						const auto& influence = influences[ranges[i].first + j];
						position += influence.weight *
						            glm::vec3(palette[influence.paletteSlot] * glm::vec4(vertex.position, 1.0f));
					}
				}
				Expect(glm::length(position - reference.vertices[i].position) < 1e-5f &&
				           vertex.uv == reference.vertices[i].uv,
				       "Packed geometry must reproduce CPU positions and preserve UVs");
			}
			const auto previous = palette;
			Expect(!packed->BuildPalette({}, palette) && palette == previous,
			       "An invalid pose must leave the previous palette intact");

			Expect(!packed->ComputeLocalBounds({palette.data(), palette.size() - 1}),
			       "An incomplete palette must not return a partial box");
			palette.front()[0][0] = (std::numeric_limits<float>::quiet_NaN)();
			const auto unknown = packed->ComputeLocalBounds({palette.data(), palette.size()});
			Expect(!unknown, "A non-finite used palette matrix must make the box unknown");

			using namespace ECS;
			VisibilityRegistry visibility;
			const auto entity = static_cast<Entity>(1);
			const VisibilityCamera camera(glm::mat4(1.0f), {}, {0.0f, 0.0f, 1.0f}, 1.0f);
			eastl::vector<Entity> visible;
			Expect(visibility.Register(entity, WorldAabb{glm::vec3(100.0f), glm::vec3(101.0f)}),
			       "Expected an offscreen entity with a previously valid box");
			visibility.QueryVisible(camera, visible);
			Expect(visible.empty(), "The old offscreen box should cull the entity");
			Expect(visibility.UpdateGeometryBounds(entity, unknown, glm::mat4(1.0f)), "Expected to clear the old box");
			visibility.QueryVisible(camera, visible);
			Expect(visible.size() == 1 && visible.front() == entity,
			       "Unknown skin bounds must leave the entity visible");
		};

		std::array<ozz::math::Float4x4, 5> pose;
		pose.fill(ozz::math::Float4x4::identity());
		compare(pose);
		for (size_t i = 0; i < pose.size(); ++i)
		{
			const auto angle = static_cast<float>(i + 1) * 0.3f;
			const glm::mat4 rotation = glm::rotate(
			    glm::translate(glm::mat4(1.0f), glm::vec3(angle, -angle, 2.0f)), angle, glm::vec3(0.0f, 0.0f, 1.0f));
			const glm::mat4 transform = glm::scale(rotation, {-2.0f, 0.25f, 3.0f});
			for (glm::length_t col = 0; col < 4; ++col)
				pose[i].cols[col] = ozz::math::simd_float4::LoadPtrU(&transform[col].x);
		}
		compare(pose);

		const auto reject = [&](SkinnedMeshPart part)
		{
			Expect(!makeModel(std::move(part), {first, second}, nodes).GetPackedGeometry(),
			       "Malformed skin data must keep the model on the CPU path");
		};
		auto invalid = weighted;
		invalid.influenceOffsets[2] = 4;
		reject(invalid);
		invalid = weighted;
		invalid.geometry.data.indices[0] = 3;
		reject(invalid);
		invalid = weighted;
		invalid.influences[0].jointIndex = 5;
		reject(invalid);
		invalid = weighted;
		invalid.influences[0].weight = (std::numeric_limits<float>::infinity)();
		reject(invalid);
		invalid.influences[0].weight = -1.0f;
		reject(invalid);
		invalid.influences[0].weight = (std::numeric_limits<float>::max)();
		invalid.influences[1].weight = invalid.influences[0].weight;
		reject(invalid);
		invalid = weighted;
		invalid.influences.back().weight = 0.0f;
		reject(invalid);
		auto invalidNodes = nodes;
		invalidNodes[0].parentIndex = 0;
		Expect(!makeModel(weighted, {first, second}, invalidNodes).GetPackedGeometry(),
		       "A forward or cyclic parent reference must be rejected");
		auto invalidBinding = first;
		invalidBinding.joints[0].inverseBindMatrix[0][0] = (std::numeric_limits<float>::quiet_NaN)();
		Expect(!makeModel(weighted, {invalidBinding, second}, nodes).GetPackedGeometry(),
		       "A non-finite inverse bind must be rejected");
	}

	void CheckPlaybackControls()
	{
		ClipPlayer player;
		constexpr double clipDurationSeconds = 2.0;
		Expect(player.GetState() == State::Stopped && player.GetSpeed() == 1.0, "Invalid initial playback state");

		Expect(player.Play(clipDurationSeconds), "A clip with a valid duration should start");
		player.Update(0.5);
		Expect(player.GetState() == State::Playing && player.GetTimeSeconds() == 0.5, "Expected 0.5 s at 1x speed");

		Expect(player.SetSpeed(2.0), "Expected to accept 2x speed");
		Expect(player.GetTimeSeconds() == 0.5, "Changing speed must preserve the current position");
		player.Update(0.5);
		Expect(player.GetTimeSeconds() == 1.5, "Expected a 1 s advance at 2x speed");

		player.Update(1.0);
		Expect(player.GetState() == State::Finished && player.GetTimeSeconds() == clipDurationSeconds,
		       "An update past the end should finish at the clip duration");
		player.Update(1.0);
		Expect(player.GetTimeSeconds() == clipDurationSeconds, "A finished clip must retain its final time");

		Expect(player.Play(clipDurationSeconds), "Expected to replay a finished clip");
		Expect(player.GetState() == State::Playing && player.GetTimeSeconds() == 0.0, "Replay should start at zero");
		player.Update(0.25);
		Expect(player.GetTimeSeconds() == 0.5, "Replay should retain the configured speed");

		player.Stop();
		player.Update(1.0);
		Expect(player.GetState() == State::Stopped && player.GetTimeSeconds() == 0.0,
		       "A stopped clip must stay at zero");
		Expect(player.Play(clipDurationSeconds), "Expected to start again after stopping");
		player.Update(1.0);
		Expect(player.GetState() == State::Finished && player.GetTimeSeconds() == clipDurationSeconds,
		       "Reaching the exact end should finish playback");
	}

	void CheckPlaybackModes()
	{
		ClipPlayer player;
		constexpr double clipDurationSeconds = 2.0;
		Expect(player.Play(clipDurationSeconds, Mode::Loop), "Expected looping playback to start");

		player.Update(2.0);
		Expect(player.GetState() == State::Playing && player.GetTimeSeconds() == 0.0,
		       "A loop should wrap to zero at the exact end");
		player.Update(4.5);
		Expect(player.GetState() == State::Playing && player.GetTimeSeconds() == 0.5,
		       "A loop should retain the remainder after crossing multiple ends");

		Expect(player.SetSpeed(2.0), "Expected to accept 2x loop speed");
		player.Update(1.0);
		Expect(player.GetState() == State::Playing && player.GetTimeSeconds() == 0.5,
		       "A full loop at 2x should return to the same position");
		player.Update(0.875);
		Expect(player.GetTimeSeconds() == 0.25, "Expected to retain the remainder after wrapping from a nonzero time");
		player.Update((std::numeric_limits<double>::max)());
		Expect(player.GetState() == State::Playing && player.GetTimeSeconds() == 0.25,
		       "An unrepresentable loop advance must preserve the current position");

		Expect(player.SetSpeed(1.0), "Expected to restore normal speed");
		Expect(player.Play(clipDurationSeconds, Mode::OneShot), "Expected to restart in one-shot mode");
		player.Update(2.0);
		Expect(player.GetState() == State::Finished && player.GetTimeSeconds() == clipDurationSeconds,
		       "One-shot playback should finish at the exact end");
		player.Update(4.5);
		Expect(player.GetTimeSeconds() == clipDurationSeconds, "A finished one-shot should hold its final time");
	}

	void CheckWorldPlayback()
	{
		using namespace NeneEngine::ECS;

		World world;
		world.AddSystem(eastl::make_unique<AnimationPlaybackSystem>());
		world.NotifyPlayStarted();
		const Entity first = world.CreateEntity("First player");
		const Entity second = world.CreateEntity("Second player");
		world.AddComponent<AnimationPlaybackComponent>(first);
		auto& secondPlayer = world.AddComponent<AnimationPlaybackComponent>(second).player;
		auto& firstPlayer = world.GetComponent<AnimationPlaybackComponent>(first)->player;
		constexpr double clipDurationSeconds = 2.0;
		Expect(firstPlayer.Play(clipDurationSeconds, Mode::Loop) && secondPlayer.Play(clipDurationSeconds, Mode::Loop),
		       "Expected both animation components to start playback");

		world.Update(0.5f);
		Expect(firstPlayer.GetTimeSeconds() == 0.5 && secondPlayer.GetTimeSeconds() == 0.5,
		       "World updates should advance both players");
		Expect(firstPlayer.SetSpeed(2.0), "Expected to change only the first player's speed");
		world.Update(0.5f);
		Expect(firstPlayer.GetTimeSeconds() == 1.5 && secondPlayer.GetTimeSeconds() == 1.0,
		       "Changing one player's speed must not affect the other");

		firstPlayer.Stop();
		world.Update(0.25f);
		Expect(firstPlayer.GetState() == State::Stopped && firstPlayer.GetTimeSeconds() == 0.0 &&
		           secondPlayer.GetTimeSeconds() == 1.25,
		       "Stopping one player must not affect the other");
		world.DestroyEntity(first);
		world.Update(0.25f);
		Expect(!world.HasComponent<AnimationPlaybackComponent>(first) &&
		           world.GetComponent<AnimationPlaybackComponent>(second)->player.GetTimeSeconds() == 1.5,
		       "The remaining player should advance after the first entity is destroyed");

		Expect(world.GetComponent<AnimationPlaybackComponent>(second)->player.SetSpeed(2.0),
		       "Expected to change the speed during Play");
		world.NotifyPlayStopping();
		world.NotifyPlayStarted();
		auto& remainingPlayer = world.GetComponent<AnimationPlaybackComponent>(second)->player;
		Expect(remainingPlayer.GetState() == State::Stopped && remainingPlayer.GetTimeSeconds() == 0.0 &&
		           remainingPlayer.GetSpeed() == 1.0,
		       "Leaving Play should stop and reset the remaining player");
		Expect(remainingPlayer.Play(clipDurationSeconds, Mode::Loop), "Expected to restart playback after reentering Play");
		world.Update(0.5f);
		Expect(remainingPlayer.GetTimeSeconds() == 0.5, "A new Play session should use the initial speed");

		World preparedScene;
		const Entity replacement = preparedScene.CreateEntity("Replacement player");
		auto& preparedPlayer = preparedScene.AddComponent<AnimationPlaybackComponent>(replacement).player;
		Expect(preparedPlayer.Play(clipDurationSeconds, Mode::Loop) && preparedPlayer.SetSpeed(2.0),
		       "Expected to prepare a player with transient state");
		preparedPlayer.Update(0.5);
		world.SwapSceneRegistry(preparedScene);
		Expect(!world.HasComponent<AnimationPlaybackComponent>(second),
		       "The previous scene's animation component should leave the active world");
		const auto& replacementPlayer = world.GetComponent<AnimationPlaybackComponent>(replacement)->player;
		Expect(replacementPlayer.GetState() == State::Stopped && replacementPlayer.GetTimeSeconds() == 0.0 &&
		           replacementPlayer.GetSpeed() == 1.0,
		       "A replacement scene should start with fresh playback state");
	}

	void CheckWorldPoseSampling()
	{
		using namespace NeneEngine;
		using namespace NeneEngine::ECS;

		ozz::animation::offline::RawAnimation rawClip;
		rawClip.duration = 2.0f;
		rawClip.tracks.resize(1);
		rawClip.tracks[0].translations = {{0.0f, {2.0f, 0.0f, 0.0f}}, {2.0f, {6.0f, 0.0f, 0.0f}}};
		auto animation = ozz::animation::offline::AnimationBuilder{}(rawClip);
		Expect(static_cast<bool>(animation), "Expected to build the fixture clip");
		auto clip = eastl::make_shared<AnimationClip>(std::move(*animation));

		const auto expectPose = [](const AnimationPlaybackComponent& playback, float expected)
		{
			const auto pose = playback.GetLocalPose();
			Expect(pose.size() == 1, "Expected one block of local joint transforms");
			Expect(std::abs(ozz::math::GetX(pose[0].translation.x) - expected) < 0.01f,
			       "The sampled joint translation should match the playback time");
		};

		const auto expectActiveCount = [](World& world, std::uint32_t expected, const char* message)
		{
			const auto* stats = world.GetRegistry().ctx().find<AnimationPlaybackStats>();
			Expect(stats != nullptr, "Expected animation stats after an update");
			Expect(stats->activeInstanceCount == expected, message);
			Expect(std::isfinite(stats->updateMs) && stats->updateMs >= 0.0f,
			       "Expected a finite non-negative animation update time");
		};

		World world;
		world.AddSystem(eastl::make_unique<AnimationPlaybackSystem>());
		world.NotifyPlayStarted();
		const Entity empty = world.CreateEntity("Unconfigured animated entity");
		world.AddComponent<AnimationPlaybackComponent>(empty);
		world.Update(0.0f);
		expectActiveCount(world, 0, "An instance without a clip must not be counted");

		const Entity entity = world.CreateEntity("Animated entity");
		auto& playback = world.AddComponent<AnimationPlaybackComponent>(entity);
		Expect(playback.Play(clip), "Expected to start the fixture clip");
		expectPose(playback, 2.0f);
		world.Update(1.0f);
		expectPose(playback, 4.0f);
		expectActiveCount(world, 1, "Expected one active animation instance");
		world.Update(1.5f);
		Expect(playback.player.GetState() == State::Finished, "Expected the one-shot clip to finish");
		expectPose(playback, 6.0f);
		world.Update(0.5f);
		expectPose(playback, 6.0f);
		expectActiveCount(world, 1, "A finished clip still samples its final pose");

		Expect(playback.Play(clip, Mode::Loop), "Expected to restart in loop mode");
		world.Update(2.5f);
		expectPose(playback, 3.0f);

		const Entity second = world.CreateEntity("Second animated entity");
		Expect(world.AddComponent<AnimationPlaybackComponent>(second).Play(clip), "Expected to reuse the fixture clip");
		world.Update(0.0f);
		expectActiveCount(world, 2, "Two instances sharing a clip must be counted separately");
		world.DeferDestroyEntity(second);
		world.Update(0.0f);
		Expect(!world.HasComponent<AnimationPlaybackComponent>(second), "Expected deferred destruction to finish");
		expectActiveCount(world, 2, "The snapshot must describe the pass before deferred destruction");
		world.Update(0.0f);
		expectActiveCount(world, 1, "The next pass must reflect deferred destruction");

		world.NotifyPlayStopping();
		Expect(world.GetRegistry().ctx().find<AnimationPlaybackStats>() == nullptr,
		       "Stopping Play must clear the published animation stats");
		expectPose(playback, 2.0f);
		world.DestroyEntity(entity);
		Expect(!world.HasComponent<AnimationPlaybackComponent>(entity), "Expected to remove the animated instance");
		world.NotifyPlayStarted();
		world.Update(0.0f);
		expectActiveCount(world, 0, "Expected no active instances after the last clip was removed");

		World preparedScene;
		preparedScene.AddSystem(eastl::make_unique<AnimationPlaybackSystem>());
		const Entity replacement = preparedScene.CreateEntity("Replacement animated entity");
		auto& preparedPlayback = preparedScene.AddComponent<AnimationPlaybackComponent>(replacement);
		Expect(preparedPlayback.Play(clip), "Expected to bind the clip in the replacement scene");
		preparedScene.Update(1.0f);
		expectPose(preparedPlayback, 4.0f);
		expectActiveCount(preparedScene, 1, "Expected the prepared scene to have its own stats");
		world.SwapSceneRegistry(preparedScene);
		Expect(world.GetRegistry().ctx().find<AnimationPlaybackStats>() == nullptr,
		       "Restoring a scene must discard stats carried by the replacement registry");
		const auto& replacementPlayback = *world.GetComponent<AnimationPlaybackComponent>(replacement);
		Expect(replacementPlayback.player.GetTimeSeconds() == 0.0, "Expected a new scene to start at zero");
		expectPose(replacementPlayback, 2.0f);
		world.Update(0.0f);
		expectActiveCount(world, 1, "The next pass must count the restored scene's instances");
	}

	void CheckAnimationStateTransitions()
	{
		using namespace NeneEngine;
		using namespace NeneEngine::ECS;
		using AnimationState = AnimationPlaybackComponent::State;

		const auto model = eastl::make_shared<ImportedAnimatedModel>(
		    LoadAnimatedModelFromFile(NENE_TEST_ASSET_DIR "/models/momosuzu_nene_posed/momosuzu_nene.gltf"));
		const auto findClip = [&model](std::string_view name)
		{
			const auto* clip = model->FindClip(name);
			Expect(clip != nullptr, "Expected a named clip in the model");
			return eastl::shared_ptr<const AnimationClip>(model, clip);
		};
		const auto idle = findClip("Idle");
		const auto move = findClip("Move");
		const auto action = findClip("Action");
		const float actionDuration = action->GetDurationSeconds();

		World world;
		world.AddSystem(eastl::make_unique<AnimationPlaybackSystem>());
		const auto entity = world.CreateEntity("Character with animation transitions");
		auto& playback = world.AddComponent<AnimationPlaybackComponent>(entity);
		Expect(playback.ConfigureStateClips({idle, move, action}), "Expected to configure the imported clips");
		world.NotifyPlayStarted();
		Expect(playback.GetState() == AnimationState::Idle && !playback.GetLocalPose().empty(),
		       "Expected to start with an imported Idle pose");

		playback.SetMoving(true);
		world.Update(0.0f);
		Expect(playback.GetState() == AnimationState::Move, "Expected to enter Move");
		const float moveStep = move->GetDurationSeconds() / 4.0f;
		world.Update(moveStep);
		world.Update(moveStep);
		Expect(playback.player.GetTimeSeconds() == 2.0 * moveStep, "Move should advance without restarting");
		playback.SetMoving(false);
		world.Update(0.0f);
		Expect(playback.GetState() == AnimationState::Idle, "Expected to return to Idle when movement stops");

		playback.SetMoving(true);
		world.Update(0.0f);
		playback.RequestAction();
		world.Update(0.0f);
		Expect(playback.GetState() == AnimationState::Action, "Expected Action to start from Move");
		playback.RequestAction();
		world.Update(actionDuration);
		Expect(playback.GetState() == AnimationState::Move, "Expected Move after Action with movement still active");
		world.Update(0.0f);
		Expect(playback.GetState() == AnimationState::Move, "Requests during Action must not queue another Action");

		playback.RequestAction();
		world.Update(0.0f);
		Expect(playback.GetState() == AnimationState::Action, "Expected another Action to start from Move");
		playback.SetMoving(false);
		world.Update(actionDuration / 2.0f);
		Expect(playback.GetState() == AnimationState::Action && playback.player.GetTimeSeconds() > 0.0,
		       "Action should keep playing when movement stops");
		world.Update(actionDuration / 2.0f);
		Expect(playback.GetState() == AnimationState::Idle, "Expected Idle after Action when movement has stopped");

		playback.SetMoving(true);
		world.Update(0.0f);
		playback.RequestAction();
		world.NotifyPlayStopping();
		world.NotifyPlayStarted();
		world.Update(0.0f);
		Expect(playback.GetState() == AnimationState::Idle, "Expected Idle after restarting Play");
		playback.SetMoving(true);
		world.Update(0.0f);
		world.Update(0.0f);
		Expect(playback.GetState() == AnimationState::Move, "A request from the previous Play session must be cleared");
		playback.SetMoving(false);
		playback.RequestAction();
		world.Update(0.0f);
		Expect(playback.GetState() == AnimationState::Action, "Action should take priority over stopping in Move");
	}

	void CheckSharedAnimationInstances()
	{
		using namespace NeneEngine;
		using namespace NeneEngine::ECS;
		using AnimationState = AnimationPlaybackComponent::State;

		const std::string modelPath = NENE_TEST_ASSET_DIR "/models/momosuzu_nene_posed/momosuzu_nene.gltf";
		auto& resources = ResourceManager::GetInstance();
		resources.Invalidate<ImportedAnimatedModel>(modelPath);
		int importCount = 0;
		resources.RegisterLoader<ImportedAnimatedModel>([&importCount](const std::string& path)
		{
			++importCount;
			return LoadAnimatedModelFromFile(path);
		});

		World world;
		world.AddSystem(eastl::make_unique<AnimationPlaybackSystem>());
		const auto first = world.CreateEntity("First character");
		const auto second = world.CreateEntity("Second character");
		for (const auto entity : {first, second})
		{
			auto& clips = world.AddComponent<AnimationSceneClipsComponent>(entity);
			clips.modelPath = modelPath;
			clips.idle = "Idle";
			clips.move = "Move";
			clips.action = "Action";
		}
		constexpr double secondPhase = 0.125;
		world.GetComponent<AnimationSceneClipsComponent>(second)->startPhase = secondPhase;

		World restored;
		SceneSerializer::Deserialize(SceneSerializer::Serialize(world), restored);
		const auto& restoredRegistry = restored.GetRegistry();
		const auto restoredClips = restoredRegistry.view<const AnimationSceneClipsComponent>();
		Expect(std::count_if(restoredClips.begin(), restoredClips.end(),
		                     [&](Entity entity)
		                     { return restoredRegistry.get<AnimationSceneClipsComponent>(entity).startPhase == secondPhase; }) == 1,
		       "Expected the explicit start phase to survive scene serialization");
		Expect(std::count_if(restoredClips.begin(), restoredClips.end(),
		                     [&](Entity entity)
		                     { return restoredRegistry.get<AnimationSceneClipsComponent>(entity).startPhase == 0.0; }) == 1,
		       "Expected an omitted start phase to load as zero");

		world.NotifyPlayStarted();
		Expect(importCount == 1, "Two instances of the same model must share one import");
		const auto model = resources.Load<ImportedAnimatedModel>(modelPath);
		Expect(model && importCount == 1, "The imported model must be available from the resource cache");
		resources.RegisterLoader<ImportedAnimatedModel>(LoadAnimatedModelFromFile);

		const auto& data = model->GetData();
		const int jointCount = data.GetSkeleton().GetSkeleton().num_joints();
		const auto* idle = data.FindClip("Idle");
		const auto* move = data.FindClip("Move");
		constexpr float step = 0.125f;
		Expect(jointCount > 0 && idle && move && idle->GetDurationSeconds() > 2 * step &&
		           move->GetDurationSeconds() > 2 * step,
		       "Expected a skeleton and clips long enough to sample before looping");

		const auto expectPose = [jointCount](const AnimationPlaybackComponent& playback, const AnimationClip& clip,
		                                     double time, ozz::span<const ozz::math::SoaTransform> source = {},
		                                     double targetWeight = 1.0)
		{
			const auto& animation = clip.GetAnimation();
			ozz::animation::SamplingJob::Context context(animation.num_tracks());
			std::vector<ozz::math::SoaTransform> expected(animation.num_soa_tracks());
			Expect(clip.SampleLocalPose(time, context, {expected.data(), expected.size()}),
			       "Expected to sample the reference pose");
			if (!source.empty())
			{
				std::vector<ozz::math::SoaTransform> blended(expected.size());
				Expect(BlendLocalPoses(source, {expected.data(), expected.size()}, targetWeight,
				                       {blended.data(), blended.size()}),
				       "Expected to blend the reference pose");
				expected.swap(blended);
			}
			const auto actual = playback.GetLocalPose();
			Expect(animation.num_tracks() == jointCount && actual.size() == expected.size(),
			       "Expected a sampled transform for each joint");

			for (size_t block = 0; block < expected.size(); ++block)
			{
				const auto& a = actual[block];
				const auto& e = expected[block];
				const auto expectLanes = [&](ozz::math::SimdFloat4 actualValues, ozz::math::SimdFloat4 expectedValues)
				{
					float actualLanes[4], expectedLanes[4];
					ozz::math::StorePtrU(actualValues, actualLanes);
					ozz::math::StorePtrU(expectedValues, expectedLanes);
					const int jointLanes = (std::min)(4, jointCount - static_cast<int>(block) * 4);
					for (int lane = 0; lane < jointLanes; ++lane)
						Expect(std::abs(actualLanes[lane] - expectedLanes[lane]) < 0.001f,
						       "Instance pose must match its own clip and time");
				};
				expectLanes(a.translation.x, e.translation.x);
				expectLanes(a.translation.y, e.translation.y);
				expectLanes(a.translation.z, e.translation.z);
				expectLanes(a.rotation.x, e.rotation.x);
				expectLanes(a.rotation.y, e.rotation.y);
				expectLanes(a.rotation.z, e.rotation.z);
				expectLanes(a.rotation.w, e.rotation.w);
				expectLanes(a.scale.x, e.scale.x);
				expectLanes(a.scale.y, e.scale.y);
				expectLanes(a.scale.z, e.scale.z);
			}
		};

		const double secondStart = idle->GetDurationSeconds() * secondPhase;
		const auto expectInitialPlayback = [&](Entity entity, double startTime)
		{
			auto* playback = world.GetComponent<AnimationPlaybackComponent>(entity);
			Expect(playback && playback->GetState() == AnimationState::Idle &&
			           playback->player.GetTimeSeconds() == startTime && playback->player.GetSpeed() == 1.0,
			       "Expected fresh Idle playback for each instance");
			expectPose(*playback, *idle, startTime);
			return playback;
		};
		auto* firstPlayback = expectInitialPlayback(first, 0.0);
		auto* secondPlayback = expectInitialPlayback(second, secondStart);
		Expect(firstPlayback->GetLocalPose().data() != secondPlayback->GetLocalPose().data(),
		       "Each instance must own its pose buffer");

		world.Update(step);
		const double secondAfterStep = secondStart + step;
		expectPose(*secondPlayback, *idle, secondAfterStep);
		const auto idlePose = firstPlayback->GetLocalPose();
		const std::vector<ozz::math::SoaTransform> source(idlePose.begin(), idlePose.end());
		firstPlayback->SetMoving(true);
		world.Update(0.0f);
		Expect(firstPlayback->GetState() == AnimationState::Move && firstPlayback->player.GetTimeSeconds() == 0.0,
		       "Switching the first instance to Move must reset its clip time");
		Expect(firstPlayback->player.SetSpeed(2.0), "Expected to set the first instance's playback speed");
		Expect(secondPlayback->GetState() == AnimationState::Idle && secondPlayback->player.GetSpeed() == 1.0 &&
		           secondPlayback->player.GetTimeSeconds() == secondAfterStep,
		       "Changing the first instance must preserve the second instance's playback state");
		Expect(firstPlayback->IsBlending() && firstPlayback->GetTransitionTargetWeight() == 0.0 &&
		           !secondPlayback->IsBlending(),
		       "Only the instance switching clips should start blending");
		expectPose(*firstPlayback, *idle, step);
		expectPose(*secondPlayback, *idle, secondAfterStep);

		world.Update(step * 0.5f);
		const double secondAfterHalfStep = secondAfterStep + step * 0.5;
		Expect(firstPlayback->player.GetTimeSeconds() == step &&
		           secondPlayback->player.GetTimeSeconds() == secondAfterHalfStep,
		       "Each instance must advance from its own clip time at its own speed");
		Expect(firstPlayback->GetTransitionTargetWeight() == 0.25,
		       "Blend weight should advance with elapsed time, independently of playback speed");
		expectPose(*firstPlayback, *move, step, {source.data(), source.size()}, 0.25);
		expectPose(*secondPlayback, *idle, secondAfterHalfStep);
		world.Update(step * 1.5f);
		Expect(!firstPlayback->IsBlending() && firstPlayback->GetTransitionTargetWeight() == 1.0,
		       "The transition should finish at full target weight");
		expectPose(*firstPlayback, *move, firstPlayback->player.GetTimeSeconds());

		world.NotifyPlayStopping();
		world.NotifyPlayStarted();
		expectInitialPlayback(first, 0.0);
		expectInitialPlayback(second, secondStart);
	}

	void CheckAnimationDemoScene()
	{
		using namespace NeneEngine;
		using namespace NeneEngine::ECS;
		using AnimationState = AnimationPlaybackComponent::State;
		ResourceManager::GetInstance().RegisterLoader<ImportedAnimatedModel>(LoadAnimatedModelFromFile);

		InputDevice device;
		InputManager input(&device);
		input.BindAction(std::string(InputActions::PlayerMoveRight), KeyCode::Right);
		input.BindAction(std::string(InputActions::PlayerAction), KeyCode::F);
		input.BindAction(std::string(InputActions::AnimationToggleMovementTransition), KeyCode::G);
		input.BindAction(std::string(InputActions::AnimationSlowPlayback), KeyCode::D1);
		input.BindAction(std::string(InputActions::AnimationFastPlayback), KeyCode::D2);
		JobSystem jobs;
		jobs.Initialize(1);
		World world;
		world.AddSystem(eastl::make_unique<PlayerControllerSystem>(input));
		auto animationSystem = eastl::make_unique<AnimationPlaybackSystem>();
		auto& playbackSystem = *animationSystem;
		world.AddSystem(std::move(animationSystem));
		world.AddSystem(eastl::make_unique<PhysicsSystem>(jobs));
		const auto scene = SceneSerializer::ReadFromFile(NENE_TEST_ASSET_DIR "/scenes/examples/animation.json");
		SceneSerializer::Apply(SceneSerializer::Prepare(scene), world);
		const auto snapshot = SceneSerializer::Serialize(world);
		const auto checkStats = [&](std::uint32_t expectedCount, const char* phase)
		{
			const auto* stats = world.GetRegistry().ctx().find<AnimationPlaybackStats>();
			Expect(stats && stats->activeInstanceCount == expectedCount, "Unexpected demo animation instance count");
			Expect(std::isfinite(stats->updateMs) && stats->updateMs >= 0.0f, "Invalid demo animation update time");
			std::cout << "Animation demo " << phase << ": activeInstanceCount=" << stats->activeInstanceCount
			          << ", updateMs=" << stats->updateMs << '\n';
		};
		playbackSystem.Update(world, 0.0f);
		checkStats(0, "before Play");
		const auto update = [&](float seconds)
		{
			input.UpdateState();
			world.Update(seconds);
			device.EndFrame();
		};

		for (int session = 0; session < 2; ++session)
		{
			const auto character = world.GetRegistry().view<AnimationSceneClipsComponent>().front();
			Expect(character != NullEntity, "Expected the demo character's clip configuration");
			Expect(!world.GetRegistry().all_of<AnimationPlaybackComponent>(character),
			       "Playback should be created when entering Play");
			world.NotifyPlayStarted();
			const auto* playback = world.GetRegistry().try_get<AnimationPlaybackComponent>(character);
			Expect(playback && playback->GetState() == AnimationPlaybackComponent::State::Idle &&
			           playback->player.GetTimeSeconds() == 0.0 && playback->player.GetSpeed() == 1.0 &&
			           !playback->GetLocalPose().empty(),
			       "Expected a sampled Idle pose at time zero on entering Play");
			update(0.1f);
			Expect(playback->player.GetTimeSeconds() > 0.0, "Expected the demo clip to advance");
			checkStats(1, "during Idle playback");

			const auto& renderer = world.GetRegistry().get<MeshRendererComponent>(character);
			const auto& body = world.GetRegistry().get<RigidbodyComponent>(character);
			const auto& transform = world.GetRegistry().get<TransformComponent>(character);
			const float initialX = transform.position.x;
			const auto initialTint = renderer.tint;
			const auto& actionTint = world.GetRegistry().get<AnimationSceneClipsComponent>(character).actionTint;
			device.NotifyKeyDown(KeyCode::Right);
			update(0.1f);
			Expect(playback->GetState() == AnimationState::Move && transform.position.x > initialX,
			       "Expected the arrow to move the demo character and enter Move");

			if (session == 0)
			{
				const float beforeToggleX = transform.position.x;
				device.NotifyKeyDown(KeyCode::G);
				update(0.1f);
				Expect(playback->GetState() == AnimationState::Idle && transform.position.x > beforeToggleX,
				       "Disabling the transition should keep movement but return playback to Idle");
				update(0.1f);
				Expect(playback->GetState() == AnimationState::Idle, "Holding G must not toggle again");
				device.NotifyKeyUp(KeyCode::G);
				device.NotifyKeyDown(KeyCode::G);
				update(0.1f);
				device.NotifyKeyUp(KeyCode::G);
				Expect(playback->GetState() == AnimationState::Move, "Re-enabling the transition should resume Move");
			}

			const float beforeActionX = transform.position.x;
			device.NotifyKeyDown(KeyCode::F);
			update(0.1f);
			Expect(playback->GetState() == AnimationState::Action && transform.position.x > beforeActionX &&
			           actionTint && renderer.tint == *actionTint,
			       "Expected F to tint the character without interrupting movement");
			checkStats(1, "during Action transition");

			if (session == 0)
			{
				update(0.1f);
				const double beforeSlow = playback->player.GetTimeSeconds();
				device.NotifyKeyDown(KeyCode::D1);
				update(0.1f);
				Expect(playback->player.GetSpeed() == 0.5 &&
				           std::abs(playback->player.GetTimeSeconds() - beforeSlow - 0.05) < 1e-6,
				       "1 should slow the current Action without restarting it");
				const double beforeFast = playback->player.GetTimeSeconds();
				device.NotifyKeyDown(KeyCode::D2);
				update(0.1f);
				Expect(playback->player.GetSpeed() == 2.0 &&
				           std::abs(playback->player.GetTimeSeconds() - beforeFast - 0.2) < 1e-6,
				       "2 should speed up the current Action without restarting it");
			}

			if (session == 1) device.NotifyKeyUp(KeyCode::Right);
			update(1.0f);
			Expect(playback->GetState() == (session == 0 ? AnimationState::Move : AnimationState::Idle) &&
			           renderer.tint == initialTint && (body.velocity.x > 0.0f) == (session == 0),
			       "Expected Action to restore the tint and return to the state matching movement");
			if (session == 0)
			{
				Expect(playback->player.GetSpeed() == 2.0, "The next clip should keep the playback speed");
				update(0.1f);
				Expect(playback->GetState() == AnimationState::Move, "Holding F must not trigger another Action");
				device.NotifyKeyDown(KeyCode::G);
				update(0.1f);
				Expect(playback->GetState() == AnimationState::Idle,
				       "Leave the transition disabled to verify the next Play session resets it");
			}
			device.ResetState();

			world.NotifyPlayStopping();
			Expect(!world.GetRegistry().all_of<AnimationPlaybackComponent>(character),
			       "Expected scene-owned playback to be released when leaving Play");
			Expect(world.GetRegistry().ctx().find<AnimationPlaybackStats>() == nullptr,
			       "Expected leaving Play to discard the demo animation stats");
			playbackSystem.Update(world, 0.0f);
			checkStats(0, "after releasing playback");
			SceneSerializer::Deserialize(snapshot, world);
		}
	}

	void CheckAnimatedBounds(const NeneEngine::ImportedAnimatedModel& animated)
	{
		using namespace NeneEngine;
		const auto& model = animated.GetSkinnedModel();
		const auto& packed = model.GetPackedGeometry();
		Expect(packed.has_value(), "Expected packed geometry for the animation stress model");
		const auto& skeleton = model.GetSkeleton().GetSkeleton();
		ozz::animation::SamplingJob::Context context(skeleton.num_joints());
		eastl::vector<ozz::math::SoaTransform> local(skeleton.num_soa_joints());
		eastl::vector<ozz::math::Float4x4> global(skeleton.num_joints());
		MeshData cpuMesh;
		eastl::vector<glm::mat4> palette;
		for (const auto* name : {"Idle", "Walk", "Run"})
		{
			const auto* clip = animated.FindClip(name);
			Expect(clip != nullptr, "Expected a clip for the skin bounds check");
			context.Invalidate();
			for (double phase : {0.0, 0.25, 0.625, 0.95})
			{
				const auto time = phase * clip->GetDurationSeconds();
				Expect(clip->SampleLocalPose(time, context, {local.data(), local.size()}) &&
				           ComputeGlobalPose(skeleton, {local.data(), local.size()}, {global.data(), global.size()}),
				       "Expected to sample the clip in model space");
				const ozz::span<const ozz::math::Float4x4> pose{global.data(), global.size()};
				Expect(DeformSkinnedModel(model, pose, cpuMesh) && packed->BuildPalette(pose, palette),
				       "Expected independent CPU deformation and palette output");
				ExpectConservativeBounds(*packed, palette, cpuMesh);
			}
		}
	}

	void CheckStaticGeometry()
	{
		using namespace NeneEngine;
		Tests::TestRenderAdapter renderer;
		SceneAssetResolver assets;
		ECS::RenderGeometryResolver geometry(assets, renderer);
		ECS::MeshRendererComponent cube;
		cube.primitiveType = PrimitiveType::Cube;
		auto textured = cube;
		textured.texturePath = "wood.png";
		auto shaded = cube;
		shaded.shaderPath = "custom.shader";
		const auto id = geometry.ResolveStatic(textured);
		Expect(id.IsValid() && geometry.ResolveStatic(shaded) == id && !geometry.ResolveStatic(cube).IsValid(),
		       "Materials must share cube geometry without changing the untextured primitive");

		auto quad = textured;
		quad.primitiveType = PrimitiveType::Quad;
		const auto quadId = geometry.ResolveStatic(quad);
		Expect(quadId.IsValid() && quadId != id, "Distinct primitives must not share a material's mesh");

		ECS::MeshRendererComponent first;
		first.meshPath = "@cube";
		first.meshPart = 0;
		auto second = first;
		second.meshPart = 1;
		const auto firstId = geometry.ResolveStatic(first);
		const auto secondId = geometry.ResolveStatic(second);
		Expect(firstId.IsValid() && secondId.IsValid() && firstId != secondId && geometry.ResolveStatic(first) == firstId,
		       "Mesh parts must retain distinct geometry within a frame");
	}

	void CheckAnimationStressScene()
	{
		using namespace NeneEngine;
		using namespace NeneEngine::ECS;

		auto& resources = ResourceManager::GetInstance();
		resources.RegisterLoader<ImportedAnimatedModel>(LoadAnimatedModelFromFile);
		World world;
		world.AddSystem(eastl::make_unique<AnimationPlaybackSystem>());
		const auto scene = SceneSerializer::ReadFromFile(NENE_TEST_ASSET_DIR "/scenes/stress/animation.json");
		SceneSerializer::Deserialize(scene, world);

		constexpr std::uint32_t characterCount = 20;
		auto& registry = world.GetRegistry();
		const auto characters = registry.view<const AnimationSceneClipsComponent>();
		Expect(characters.size() == characterCount, "Expected 20 animation configurations in the stress scene");

		const auto model = resources.Load<ImportedAnimatedModel>(
		    NENE_TEST_ASSET_DIR "/models/chibi_princess/chibi_princess.glb");
		Expect(static_cast<bool>(model), "Expected to load the animation stress model");
		CheckAnimatedBounds(model->GetData());
		{
			using NeneEngine::Tests::TestRenderAdapter;
			struct SkinRenderer : TestRenderAdapter
			{
				bool supportsMaterial = true;
				bool reserveSucceeds = true;
				ResourceLoadState state = ResourceLoadState::Ready;
				size_t reserved = 0;
				size_t requests = 0;
				eastl::vector<RenderItem> submitted;
				eastl::shared_ptr<const IGPUSkinGeometry> handle = eastl::make_shared<IGPUSkinGeometry>();

				bool SupportsSkinGeometry() const override { return true; }
				void SubmitRenderItem(const RenderItem& item) override { submitted.push_back(item); }
				bool SupportsSkinMaterial(ShaderId, TextureId) override { return supportsMaterial; }
				bool ReserveSkinPalettes(size_t count) override
				{
					reserved = count;
					return reserveSucceeds;
				}
				SkinGeometryBinding ResolveSkinGeometry(const eastl::shared_ptr<const PackedSkinnedGeometry>&,
				                                        ResourceLoadQueue&) override
				{
					++requests;
					return {state == ResourceLoadState::Ready ? handle : eastl::shared_ptr<const IGPUSkinGeometry>{}, state};
				}
			};

			World selectionWorld;
			const auto entity = selectionWorld.CreateEntity("Skin preflight");
			selectionWorld.AddComponent<MeshRendererComponent>(entity);
			const auto& imported = model->GetData().GetSkinnedModel();
			auto& skin = selectionWorld.AddComponent<SkinnedMeshComponent>(
			    entity, SkinnedMeshComponent{eastl::shared_ptr<const ImportedSkinnedModel>(model, &imported)});
			auto& mode = selectionWorld.GetRegistry().ctx().emplace<SkinningSettings>().mode;
			SkinRenderer first, second;
			IRenderAdapter* windows[] = {&first, &second};
			JobSystem jobs;
			ResourceLoadQueue loads(jobs);
			const auto prepare = [&](size_t count)
			{
				AnimationPlaybackSystem::PrepareSkinning(selectionWorld, nullptr, &loads, {windows, count});
			};
			prepare(2);
			Expect(first.requests == 0 && skin.selectedSource == SkinGeometrySource::CPU,
			       "ForceCPU must be the default and must avoid GPU resource requests");
			mode = SkinningMode::Auto;
			prepare(0);
			Expect(first.requests == 0 && skin.selectedSource == SkinGeometrySource::CPU,
			       "Headless Auto must stay on the CPU");
			second.state = ResourceLoadState::Loading;
			prepare(2);
			Expect(first.requests == 1 && second.requests == 1 && first.reserved == 0 &&
			           skin.selectedSource == SkinGeometrySource::CPU,
			       "An unfinished upload in either window must defer GPU selection");
			second.state = ResourceLoadState::Ready;
			second.supportsMaterial = false;
			prepare(2);
			Expect(skin.selectedSource == SkinGeometrySource::CPU, "An unsupported shader must keep both windows on CPU");
			prepare(1);
			Expect(skin.selectedSource == SkinGeometrySource::GPU, "A removed window must leave the readiness check");
			second.supportsMaterial = true;
			prepare(2);
			Expect(skin.selectedSource == SkinGeometrySource::GPU &&
			           first.reserved == imported.GetPackedGeometry()->GetPaletteSize() && first.reserved == second.reserved,
			       "Both windows must reserve palette storage before selecting GPU");

			auto& playback = selectionWorld.AddComponent<AnimationPlaybackComponent>(entity);
			const auto* loop = model->GetData().FindClip("Idle");
			Expect(loop && playback.BindSkeleton(imported.GetSkeleton().GetSharedSkeleton()) &&
			           playback.Play(eastl::shared_ptr<const AnimationClip>(model, loop), Mode::Loop),
			       "Expected playback on the same model for both paths");
			AnimationPlaybackSystem animation;
			animation.Update(selectionWorld, 0.125f);
			const auto& gpuWork = selectionWorld.GetRegistry().ctx().get<SkinningWorkStats>();
			Expect(skin.palette && !skin.geometry && gpuWork.cpuDeformations == 0 && gpuWork.palettesBuilt == 1,
			       "GPU pose updates must not deform the CPU mesh");
			MeshData gpuReference;
			Expect(DeformSkinnedModel(imported, playback.GetModelSpacePose(), gpuReference),
			       "Expected an independent CPU reference for the GPU pose");
			ExpectConservativeBounds(*imported.GetPackedGeometry(), *skin.palette, gpuReference);
			const auto retained = skin.palette;
			prepare(2);
			Expect(skin.palette == retained && selectionWorld.GetRegistry().ctx().get<SkinningWorkStats>().palettesBuilt == 1,
			       "Render preflight must reuse the prepared pose on consecutive frames");
			selectionWorld.AddComponent<TransformComponent>(entity);
			const auto camera = selectionWorld.CreateEntity("Skin camera");
			selectionWorld.AddComponent<CameraComponent>(camera);
			selectionWorld.AddComponent<TransformComponent>(camera);
			selectionWorld.SyncVisibility(nullptr, {});
			const auto* worldBounds = selectionWorld.GetVisibilityRegistry().FindBounds(entity);
			Expect(worldBounds && worldBounds->has_value(), "GPU poses must publish their bounds to visibility");
			const Entity candidates[] = {entity};
			const eastl::span<const Entity> visible(candidates);
			RenderSystem firstRender(&first, camera);
			RenderSystem secondRender(&second, camera);
			firstRender.Render(selectionWorld, visible);
			secondRender.Render(selectionWorld, visible);
			Expect(first.submitted.size() == 1 && second.submitted.size() == 1 && first.submitted.front().skin &&
			           second.submitted.front().skin && first.submitted.front().skin->geometry == first.handle &&
			           second.submitted.front().skin->geometry == second.handle && !first.submitted.front().frameMesh &&
			           first.submitted.front().skin->palette == retained,
			       "Both renderers must receive the same immutable pose with their own GPU geometry");

			SkinRenderer unprepared;
			RenderSystem missingDomain(&unprepared, camera);
			missingDomain.Render(selectionWorld, visible);
			Expect(unprepared.submitted.empty() && missingDomain.GetStats().selectedObjectCount == 1 &&
			           missingDomain.GetStats().itemCount == 0,
			       "A selected GPU pose without geometry for this adapter must not submit a fallback mesh");

			const auto cube = selectionWorld.CreateEntity("Static cube");
			selectionWorld.AddComponent<TransformComponent>(cube);
			selectionWorld.AddComponent<MeshRendererComponent>(cube).meshPath = "@cube";
			const auto hidden = selectionWorld.CreateEntity("Hidden");
			selectionWorld.AddComponent<TransformComponent>(hidden);
			selectionWorld.AddComponent<MeshRendererComponent>(hidden).visible = false;
			const auto quad = selectionWorld.CreateEntity("Quad");
			selectionWorld.AddComponent<TransformComponent>(quad);
			selectionWorld.AddComponent<MeshRendererComponent>(quad).primitiveType = PrimitiveType::Quad;
			const Entity mixed[] = {cube, hidden, camera, entity, cube, quad, entity};
			first.submitted.clear();
			firstRender.Render(selectionWorld, eastl::span<const Entity>(mixed));
			const auto& stats = firstRender.GetStats();
			Expect(stats.visibilitySource == VisibilitySource::External && stats.candidateCount == 7 &&
			           stats.selectedObjectCount == 3 && stats.itemCount == 3 && first.submitted.size() == 3,
			       "Explicit selection must skip hidden objects, missing renderers and duplicate candidates");
			Expect(first.submitted[0].meshId.IsValid() && !first.submitted[0].skin && first.submitted[1].skin &&
			           first.submitted[1].skin->geometry == first.handle &&
			           first.submitted[2].primitiveType == PrimitiveType::Quad && !first.submitted[2].meshId.IsValid(),
			       "Static meshes, GPU poses and primitives must retain first occurrence order");

			first.submitted.clear();
			firstRender.Render(selectionWorld, eastl::span<const Entity>{});
			Expect(first.submitted.empty() && stats.visibilitySource == VisibilitySource::External &&
			           stats.candidateCount == 0 && stats.selectedObjectCount == 0 && stats.itemCount == 0,
			       "An explicit empty selection must clear the previous frame and bypass the visibility query");

			auto& mesh = *selectionWorld.GetComponent<MeshRendererComponent>(entity);
			mesh.meshPart = 1;
			firstRender.Render(selectionWorld, visible);
			Expect(first.submitted.size() == 1 && !first.submitted.front().skin && !first.submitted.front().frameMesh &&
			           first.submitted.front().primitiveType == mesh.primitiveType,
			       "A pose for another mesh part must leave the original primitive intact");
			mesh.meshPart = skin.meshPart;

			auto pose = eastl::make_shared<SkinPose>();
			pose->matrices.resize(imported.GetSkeleton().GetSkeleton().num_joints(), ozz::math::Float4x4::identity());
			for (auto& matrix : pose->matrices)
				matrix.cols[3] = ozz::math::simd_float4::Load(2.0f, 0.0f, 0.0f, 1.0f);
			skin.lastPose = pose;
			MeshData expected;
			Expect(DeformSkinnedModel(imported, {pose->matrices.data(), pose->matrices.size()}, expected),
			       "Expected deformation for the saved pose");
			skin.geometry = eastl::make_shared<MeshData>(imported.GetPackedGeometry()->GetGeometry());
			second.reserveSucceeds = false;
			prepare(2);
			Expect(skin.selectedSource == SkinGeometrySource::CPU && skin.geometry && !skin.palette && skin.localBounds &&
			           skin.geometry->vertices.front().position == expected.vertices.front().position,
			       "A late allocation failure must restore CPU geometry from the saved pose");
			first.submitted.clear();
			second.submitted.clear();
			firstRender.Render(selectionWorld, visible);
			secondRender.Render(selectionWorld, visible);
			const auto& cpuWork = selectionWorld.GetRegistry().ctx().get<SkinningWorkStats>();
			Expect(first.submitted.size() == 1 && second.submitted.size() == 1 &&
			           first.submitted.front().frameMesh == skin.geometry && second.submitted.front().frameMesh == skin.geometry &&
			           !first.submitted.front().skin && cpuWork.cpuDeformations == 1 && cpuWork.cpuFallbacks == 1,
			       "A late failure must submit only the shared CPU fallback to both windows");
		}
		const auto* idle = model ? model->GetData().FindClip("Idle") : nullptr;
		Expect(idle && idle->GetDurationSeconds() > 0.0, "Expected a looping Idle clip for the stress scene");
		const double duration = idle->GetDurationSeconds();
		const float step = static_cast<float>(duration / 8.0);

		for (int session = 0; session < 2; ++session)
		{
			world.NotifyPlayStarted();
			std::array<eastl::shared_ptr<const MeshData>, characterCount> initialGeometry{};
			for (const auto [entity, clips] : characters.each())
			{
				const auto phaseIndex = std::lround(clips.startPhase * characterCount);
				Expect(phaseIndex >= 0 && phaseIndex < characterCount &&
				           std::abs(clips.startPhase - static_cast<double>(phaseIndex) / characterCount) < 1e-6,
				       "Expected the stress scene start phases to be evenly spaced");
				Expect(!initialGeometry[phaseIndex], "Expected each stress character to start at a distinct phase");

				const auto* playback = registry.try_get<AnimationPlaybackComponent>(entity);
				Expect(playback && playback->GetState() == AnimationPlaybackComponent::State::Idle &&
				           !playback->GetLocalPose().empty() && playback->player.GetSpeed() == 1.0 &&
				           std::abs(playback->player.GetTimeSeconds() - clips.startPhase * duration) < 1e-6,
				       "Expected every stress character to sample Idle at its configured start phase");
				const auto* skin = registry.try_get<SkinnedMeshComponent>(entity);
				Expect(skin && skin->geometry && !skin->geometry->vertices.empty(),
				       "Expected each stress character to have deformed geometry at its starting phase");
				initialGeometry[phaseIndex] = skin->geometry;
			}

			world.Update(step);
			const auto* stats = registry.ctx().find<AnimationPlaybackStats>();
			Expect(stats && stats->activeInstanceCount == characterCount, "Expected 20 active animations in Play");
			for (const auto [entity, clips] : characters.each())
			{
				const auto& playback = registry.get<AnimationPlaybackComponent>(entity);
				const double expectedTime = std::fmod(clips.startPhase * duration + step, duration);
				Expect(std::abs(playback.player.GetTimeSeconds() - expectedTime) < 1e-6,
				       "Expected every stress character to advance from its own Idle phase");
				const auto phaseIndex = std::lround(clips.startPhase * characterCount);
				const auto& before = initialGeometry[phaseIndex]->vertices;
				const auto& geometry = registry.get<SkinnedMeshComponent>(entity).geometry;
				Expect(geometry && geometry->vertices.size() == before.size(),
				       "Expected the updated skin to preserve the mesh vertex count");
				const bool moved = !std::equal(before.begin(), before.end(), geometry->vertices.begin(),
				                               [](const Vertex& a, const Vertex& b)
				                               {
					                               const auto delta = a.position - b.position;
					                               return glm::dot(delta, delta) < 1e-10f;
				                               });
				Expect(moved, "Expected skinning to move vertices on every stress character");
			}

			world.NotifyPlayStopping();
			Expect(registry.view<AnimationPlaybackComponent>().empty(), "Expected Stop to release stress playback");
			Expect(registry.view<SkinnedMeshComponent>().empty(), "Expected Stop to release stress skinning");
			Expect(!registry.ctx().find<AnimationPlaybackStats>(), "Expected Stop to clear stress animation stats");
		}
	}

	void CheckMissingAnimationClip()
	{
		using namespace NeneEngine;
		using namespace NeneEngine::ECS;
		ResourceManager::GetInstance().RegisterLoader<ImportedAnimatedModel>(LoadAnimatedModelFromFile);

		World world;
		world.AddSystem(eastl::make_unique<AnimationPlaybackSystem>());
		const auto scene = SceneSerializer::ReadFromFile(NENE_TEST_ASSET_DIR "/scenes/examples/animation.json");
		SceneSerializer::Apply(SceneSerializer::Prepare(scene), world);
		auto& registry = world.GetRegistry();
		const auto character = registry.view<AnimationSceneClipsComponent>().front();
		Expect(character != NullEntity, "Expected the demo character's clip configuration");
		auto& clips = registry.get<AnimationSceneClipsComponent>(character);
		const auto action = clips.action;

		world.NotifyPlayStarted();
		auto* playback = registry.try_get<AnimationPlaybackComponent>(character);
		Expect(playback && playback->player.SetSpeed(2.0), "Expected to start playback at 2x speed");
		playback->SetMoving(true);
		world.Update(0.0f);
		world.Update(0.125f);
		Expect(playback->player.GetTimeSeconds() > 0.0 && playback->IsBlending() &&
		           playback->GetTransitionTargetWeight() == 0.5,
		       "Expected nonzero playback time and a partial transition before leaving Play");
		world.NotifyPlayStopping();

		clips.action = "MissingAction";
		auto& logger = NeneLogger::GetInstance();
		Expect(logger.Initialize({}, spdlog::level::err, false), "Expected to initialize the log history");
		world.NotifyPlayStarted();
		world.Update(0.1f);
		eastl::vector<LogEntry> entries;
		logger.GetHistory()->CopySince(0, entries);
		logger.Shutdown();
		const auto expectedMessage = "Animation clip 'MissingAction' for state 'Action' was not found in '" +
		                             clips.modelPath + "'";
		Expect(std::count_if(entries.begin(), entries.end(),
		                     [&](const LogEntry& entry)
		                     { return entry.level == spdlog::level::err && entry.message == expectedMessage; }) == 1,
		       "Expected one error naming the missing clip, its state and its model");
		const auto* stats = registry.ctx().find<AnimationPlaybackStats>();
		Expect(!registry.all_of<AnimationPlaybackComponent>(character) && stats && stats->activeInstanceCount == 0,
		       "Expected the world to update without a playback instance for the invalid clip reference");
		world.NotifyPlayStopping();

		clips.action = action;
		world.NotifyPlayStarted();
		playback = registry.try_get<AnimationPlaybackComponent>(character);
		Expect(playback && playback->GetState() == AnimationPlaybackComponent::State::Idle &&
		           playback->player.GetTimeSeconds() == 0.0 && playback->player.GetSpeed() == 1.0 &&
		           !playback->IsBlending() && playback->GetTransitionTargetWeight() == 0.0 &&
		           !playback->GetLocalPose().empty(),
		       "Expected fresh Idle playback and neutral transition weights after restoring the clip reference");
		world.NotifyPlayStopping();
	}

	void CheckInvalidInputs()
	{
		ClipPlayer player;
		Expect(player.Play(2.0) && player.SetSpeed(2.0), "Expected to start playback at 2x speed");
		player.Update(0.25);

		constexpr double infinity = std::numeric_limits<double>::infinity();
		const double nan = std::numeric_limits<double>::quiet_NaN();
		for (const double value : {0.0, -1.0, infinity, nan})
		{
			Expect(!player.Play(value), "Expected to reject invalid clip duration");
			Expect(!player.SetSpeed(value), "Expected to reject invalid playback speed");
			player.Update(value);
			Expect(player.GetTimeSeconds() == 0.5 && player.GetSpeed() == 2.0 && player.GetState() == State::Playing,
			       "Invalid input must preserve playback state");
		}
		for (const double phase : {-0.25, 1.0, 1.25, infinity, nan})
		{
			Expect(!player.Play(2.0, Mode::Loop, phase), "Expected to reject invalid start phase");
			Expect(player.GetTimeSeconds() == 0.5 && player.GetSpeed() == 2.0 && player.GetState() == State::Playing,
			       "Invalid start phase must preserve playback state");
		}
	}

} // namespace

int main()
{
	CheckPackedSkinnedGeometry();
	CheckPlaybackControls();
	CheckPlaybackModes();
	CheckWorldPlayback();
	CheckWorldPoseSampling();
	CheckAnimationStateTransitions();
	CheckSharedAnimationInstances();
	CheckAnimationDemoScene();
	CheckStaticGeometry();
	CheckAnimationStressScene();
	CheckMissingAnimationClip();
	CheckInvalidInputs();
}
