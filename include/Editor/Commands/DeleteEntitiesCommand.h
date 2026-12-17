// DeleteEntitiesCommand.h

#pragma once

#include "ECS/Entity.h"
#include "Editor/Commands/IEditorCommand.h"

#include <EASTL/vector.h>
#include <memory>

namespace NeneEngine
{
	struct EditorContext;

	class DeleteEntitiesCommand final : public IEditorCommand
	{
	  public:
		DeleteEntitiesCommand(const EditorContext& context, eastl::vector<ECS::Entity> roots);
		~DeleteEntitiesCommand() override;

		[[nodiscard]] const char* GetName() const override { return "Delete Entities"; }
		void Execute(ECS::World& world) override;
		void Undo(ECS::World& world) override;

	  private:
		struct Snapshot;
		std::unique_ptr<Snapshot> m_snapshot;
	};
}
