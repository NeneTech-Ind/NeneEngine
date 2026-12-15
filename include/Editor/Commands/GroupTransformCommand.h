// GroupTransformCommand.h

#pragma once

#include "ECS/Entity.h"
#include "Editor/Commands/IEditorCommand.h"

#include <EASTL/vector.h>
#include <glm/vec3.hpp>

namespace NeneEngine
{
	class GroupTransformCommand final : public IEditorCommand
	{
	public:
		struct Change
		{
			ECS::Entity entity;
			glm::vec3 before;
			glm::vec3 after;
		};

		explicit GroupTransformCommand(eastl::vector<Change> changes);

		[[nodiscard]] const char* GetName() const override { return "Translate Selection"; }
		void Execute(ECS::World& world) override;
		void Undo(ECS::World& world) override;

	private:
		void Apply(ECS::World& world, glm::vec3 Change::* position) const;

		eastl::vector<Change> m_changes;
	};

} // namespace NeneEngine
