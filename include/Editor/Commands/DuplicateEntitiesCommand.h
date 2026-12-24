// DuplicateEntitiesCommand.h

#pragma once

#include "Editor/Commands/IEditorCommand.h"
#include "Scene/EntitySerializer.h"

#include <EASTL/vector.h>

namespace NeneEngine
{
	class EditorSelection;
	struct EditorContext;

	void DuplicateSelection(EditorContext& context, ECS::Entity clickedEntity = ECS::NullEntity);

	class DuplicateEntitiesCommand final : public IEditorCommand
	{
	public:
		DuplicateEntitiesCommand(const ECS::World& world, const EditorSelection& selection);

		[[nodiscard]] const char* GetName() const override { return "Duplicate Entities"; }
		void Execute(ECS::World& world) override;
		void Undo(ECS::World& world) override;
		[[nodiscard]] const eastl::vector<ECS::Entity>& GetSelectedCopies() const { return m_selectedCopies; }

	private:
		nlohmann::json m_records = nlohmann::json::array();
		eastl::vector<ECS::Entity> m_roots;
		eastl::vector<ECS::Entity> m_sources;
		eastl::vector<ECS::Entity> m_selectedSources;
		EntityDeserializationMap m_externalEntities;
		EntityDeserializationMap m_copies;
		eastl::vector<ECS::Entity> m_selectedCopies;
	};
}
