// AnimationClipLoader.cpp

#include "SkeletalImport.h"

#include <EASTL/string_view.h>
#include <EASTL/unordered_map.h>
#include <cmath>
#include <ozz/animation/runtime/skeleton_utils.h>
#include <stdexcept>

namespace NeneEngine::SkeletalImport
{
	namespace
	{
		ozz::math::Float3 ReadVector(const aiVector3D& value, const std::string& context)
		{
			if (!std::isfinite(value.x) || !std::isfinite(value.y) || !std::isfinite(value.z))
				throw std::runtime_error(context + "non-finite vector");
			return {value.x, value.y, value.z};
		}

		ozz::math::Quaternion ReadRotation(const aiQuaternion& value, const std::string& context)
		{
			const float length =
			    std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z + value.w * value.w);
			if (!std::isfinite(length) || length <= 0.0f) throw std::runtime_error(context + "invalid rotation");
			return {value.x / length, value.y / length, value.z / length, value.w / length};
		}

		template <typename Source, typename Keys, typename Convert>
		void ReadKeys(const Source* source, unsigned count, Keys& keys, double ticksPerSecond, float duration,
		              const std::string& context, Convert convert)
		{
			keys.reserve(count);
			for (unsigned index = 0; index < count; ++index)
			{
				const float time = static_cast<float>(source[index].mTime / ticksPerSecond);
				if (!std::isfinite(time) || time < 0.0f || time > duration ||
				    (!keys.empty() && time <= keys.back().time))
					throw std::runtime_error(context + "invalid key time at index " + std::to_string(index));
				keys.push_back({time, convert(source[index].mValue, context)});
			}
		}
	} // namespace

	ozz::animation::offline::RawAnimation ReadClip(const aiAnimation& source, const ozz::animation::Skeleton& skeleton,
	                                               const std::string& path)
	{
		const std::string context = "Animation '" + std::string(source.mName.C_Str()) + "' in '" + path + "': ";
		if (source.mName.length == 0) throw std::runtime_error(context + "missing clip name");
		if (!std::isfinite(source.mTicksPerSecond) || source.mTicksPerSecond <= 0.0)
			throw std::runtime_error(context + "invalid ticks per second");
		if (source.mNumChannels == 0) throw std::runtime_error(context + "no joint channels");

		ozz::animation::offline::RawAnimation raw;
		raw.name = source.mName.C_Str();
		raw.duration = static_cast<float>(source.mDuration / source.mTicksPerSecond);
		if (!std::isfinite(raw.duration) || raw.duration <= 0.0f)
			throw std::runtime_error(context + "invalid duration");
		raw.tracks.resize(skeleton.num_joints());

		eastl::unordered_map<eastl::string_view, JointIndex> indices;
		for (int i = 0; i < skeleton.num_joints(); ++i)
			indices.emplace(skeleton.joint_names()[i], static_cast<JointIndex>(i));

		for (unsigned i = 0; i < source.mNumChannels; ++i)
		{
			const auto& channel = *source.mChannels[i];
			const char* name = channel.mNodeName.C_Str();
			const auto joint = indices.find(name);
			if (joint == indices.end()) throw std::runtime_error(context + "unknown skeleton joint '" + name + "'");
			const std::string label = context + "joint '" + name + "': ";
			auto& track = raw.tracks[joint->second];
			if (!track.translations.empty() || !track.rotations.empty() || !track.scales.empty())
				throw std::runtime_error(label + "duplicate channel");
			if (!channel.mNumPositionKeys && !channel.mNumRotationKeys && !channel.mNumScalingKeys)
				throw std::runtime_error(label + "empty channel");
			ReadKeys(channel.mPositionKeys, channel.mNumPositionKeys, track.translations, source.mTicksPerSecond,
			         raw.duration, label + "translation: ", ReadVector);
			ReadKeys(channel.mRotationKeys, channel.mNumRotationKeys, track.rotations, source.mTicksPerSecond,
			         raw.duration, label + "rotation: ", ReadRotation);
			ReadKeys(channel.mScalingKeys, channel.mNumScalingKeys, track.scales, source.mTicksPerSecond, raw.duration,
			         label + "scale: ", ReadVector);
		}

		// ozz fills empty tracks with identity. Preserve each unanimated local component instead.
		for (int i = 0; i < skeleton.num_joints(); ++i)
		{
			auto& track = raw.tracks[i];
			const auto rest = ozz::animation::GetJointRestPoseLocalSpace(skeleton, i);
			if (track.translations.empty()) track.translations.push_back({0.0f, rest.translation});
			if (track.rotations.empty()) track.rotations.push_back({0.0f, rest.rotation});
			if (track.scales.empty()) track.scales.push_back({0.0f, rest.scale});
		}
		if (!raw.Validate()) throw std::runtime_error(context + "invalid ozz animation tracks");
		return raw;
	}
} // namespace NeneEngine::SkeletalImport
