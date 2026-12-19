#pragma once
#include "ComponentNameOrigin.h"
#include <nlohmann/json.hpp>
#include <cstdint>
#include <map>
#include <string>

namespace AlterEgo::LibraryView {
using ComponentJson=nlohmann::json;
struct ComponentUICommand {
    enum Type { None, Assign, CopyEditedForLoadout, SetFashion, Create, Duplicate,
                Rename, EditShared, RemoveUnused, ImportPortableLoadout, ImportPortableComponent, Consolidate, ReuseEdited, ApplySet, RenameSet, RemoveSet, DetachSet, SaveSet, DuplicateSet, AssignSetPart, SaveReferences, SaveSetDraft, CreateSet } type = None;
    std::string loadout_id, kind, component_id, name;
    ComponentJson data = ComponentJson::object();
    uint64_t expected_revision = 0;
    std::string candidate_id;
    AlterEgo::Composable::NameOrigin nameOrigin=AlterEgo::Composable::NameOrigin::Unknown;
    bool generateName=false;
    ComponentJson reviewedBaseStances=ComponentJson::array();
};

using ReferenceMap=std::map<std::string,std::string>;

struct ComponentCommandResult {
    bool success=false;
    std::string componentId;
};
// Synchronous dispatch to the existing transaction authority. The caller
// checks its captured revision before dispatch and retains all draft lifecycle
// and post-commit navigation decisions. setSelectedId is the existing API out parameter.
ComponentCommandResult ExecuteComponentCommand(const ComponentUICommand& command,std::string& setSelectedId);
}
