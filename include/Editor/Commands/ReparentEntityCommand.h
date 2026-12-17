// ReparentEntityCommand.h

#pragma once

#include "ECS/Entity.h"
#include "Editor/Commands/IEditorCommand.h"

#include <cstddef>

namespace NeneEngine
{
	class ReparentEntityCommand final : public IEditorCommand
	{
	  public:
		ReparentEntityCommand(const ECS::World& world, ECS::Entity entity, ECS::Entity parent);

		[[nodiscard]] const char* GetName() const override { return "Change Parent"; }
		void Execute(ECS::World& world) override;
		void Undo(ECS::World& world) override;

	  private:
		struct Location
		{
			ECS::Entity parent;
			size_t index;
		};

		void Move(ECS::World& world, Location from, Location to, bool undo) const;

		ECS::Entity m_entity;
		Location m_before{ECS::NullEntity, 0};
		Location m_after{ECS::NullEntity, 0};
		bool m_hadHierarchy;
		bool m_parentHadHierarchy;
	};
}
