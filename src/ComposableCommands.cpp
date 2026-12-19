#include "ComposableCommands.h"
#include "GW2API.h"
#include <set>

namespace AlterEgo::LibraryView {
ComponentCommandResult ExecuteComponentCommand(const ComponentUICommand& command,std::string& setSelectedId){
    ComponentCommandResult result;
    auto& success=result.success;
    using API=AlterEgo::GW2API;
    switch (command.type) {
    case ComponentUICommand::CreateSet:
        success=API::CreateEquipmentSet(command.name,command.data.at("refs").get<ReferenceMap>(),command.expected_revision,&setSelectedId);
        break;
    case ComponentUICommand::SaveSetDraft:
        success=API::SaveEquipmentSetDraft(command.loadout_id,command.name,command.data.at("refs").get<ReferenceMap>(),command.expected_revision);
        break;
    case ComponentUICommand::SaveReferences:
        success=API::SaveLoadoutReferenceDraft(command.loadout_id,command.component_id,command.data.at("fashion").get<std::string>(),command.data.at("refs").get<ReferenceMap>(),command.expected_revision);
        break;
    case ComponentUICommand::ApplySet:
        success=API::ApplyEquipmentSet(command.loadout_id,command.component_id);
        break;
    case ComponentUICommand::DetachSet:
        success=API::DetachEquipmentSet(command.loadout_id);
        break;
    case ComponentUICommand::SaveSet:
        success=API::SaveLoadoutAsEquipmentSet(command.loadout_id,command.name,&setSelectedId,command.data.get<std::set<std::string>>(),command.expected_revision);
        break;
    case ComponentUICommand::DuplicateSet:
        success=API::DuplicateEquipmentSet(command.component_id,command.name,&setSelectedId,command.expected_revision);
        break;
    case ComponentUICommand::AssignSetPart:
        success=API::AssignEquipmentSetComponent(command.loadout_id,command.kind,command.component_id,command.expected_revision);
        break;
    case ComponentUICommand::RenameSet:
        success=API::RenameEquipmentSet(command.component_id,command.name);
        break;
    case ComponentUICommand::RemoveSet:
        success=API::RemoveEquipmentSet(command.component_id,command.expected_revision);
        break;
    case ComponentUICommand::Consolidate:
        success=API::ConsolidateLoadoutComponent(command.kind,command.component_id,command.loadout_id,command.expected_revision);
        break;
    case ComponentUICommand::Assign:
        success = API::AssignLoadoutComponent(
            command.loadout_id, command.kind, command.component_id);
        break;
    case ComponentUICommand::ReuseEdited:
    case ComponentUICommand::CopyEditedForLoadout:
        if (command.type == ComponentUICommand::ReuseEdited)
            success = API::ReuseEditedLoadoutComponent(command.loadout_id, command.kind,
                command.component_id, command.candidate_id, command.data, command.expected_revision,&command.reviewedBaseStances);
        else
            success = API::CopyEditedLoadoutComponent(
                command.loadout_id, command.kind, command.component_id,
                command.name, command.data,command.expected_revision,command.nameOrigin,&command.reviewedBaseStances);
        break;
    case ComponentUICommand::SetFashion:
        success = API::SetLoadoutFashion(command.loadout_id, command.component_id);
        break;
    case ComponentUICommand::Create: {
        success = API::CreateLoadoutComponent(command.kind, command.name, command.data,
                                              &result.componentId,false,{},command.nameOrigin,command.generateName);
        break;
    }
    case ComponentUICommand::Duplicate:
        success = API::DuplicateLoadoutComponent(
            command.kind, command.component_id, command.name);
        break;
    case ComponentUICommand::Rename:
        success = API::RenameLoadoutComponent(
            command.kind, command.component_id, command.name,command.expected_revision,command.nameOrigin);
        break;
    case ComponentUICommand::EditShared:
        success = API::EditAndRenameLoadoutComponent(
            command.kind, command.component_id, command.name, command.data,command.expected_revision,command.nameOrigin,&command.reviewedBaseStances);
        break;
    case ComponentUICommand::ImportPortableComponent: {
        success=API::ImportPortableComponent(command.data,&result.componentId);
        break;
    }
    case ComponentUICommand::ImportPortableLoadout:
        success = API::ImportPortableLoadout(command.data);
        break;
    case ComponentUICommand::RemoveUnused:
        success=API::DeleteUnusedLoadoutComponent(command.kind,command.component_id,command.expected_revision);
        break;
    default: break;
    }
    return result;
}
}
