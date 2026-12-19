// EditorComponentActions.h

#pragma once

#include "Editor/Commands/ComponentPresenceCommand.h"

#include <EASTL/unique_ptr.h>
#include <string>

namespace NeneEngine
{
	template <typename Component>
	[[nodiscard]] eastl::unique_ptr<IEditorCommand> MakeAddComponentCommand(ECS::Entity entity, const char* label)
	{
		using Command = ComponentPresenceCommand<Component>;
		return eastl::make_unique<Command>(std::string("Add ") + label, entity, Command::Action::Add, Component{});
	}

	template <typename Component>
	[[nodiscard]] eastl::unique_ptr<IEditorCommand> MakeRemoveComponentCommand(ECS::Entity entity, const char* label)
	{
		using Command = ComponentPresenceCommand<Component>;
		return eastl::make_unique<Command>(std::string("Remove ") + label, entity, Command::Action::Remove, Component{});
	}
} // namespace NeneEngine
