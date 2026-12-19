#include "SessionPreferences.h"
#include "LibraryView.h"
#include "LibraryModeFilter.h"
#include "CompareView.h"
#include "SkinventoryView.h"
#include "CharacterSelectionCore.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <set>
#include <stdexcept>
namespace AlterEgo::SessionPreferences {
void WriteLibrary(nlohmann::json& j,const LibraryView::BrowseState& browse){
    if(!browse.selectedId.empty())j["lib_selected_id"]=browse.selectedId;
    j["lib_filter_modes"] = browse.modes;
    j["lib_collapsed_professions"] = browse.collapsedProfessions;
    j["component_collapsed_kinds"] = browse.collapsedKinds;
    j["lib_detail_section_overrides"] = browse.detailOverrides;
}
void ApplyLibrarySession(const nlohmann::json& j,AlterEgo::LibraryView::BrowseState& browse){
        if(j.contains("lib_selected_id"))browse.selectedId=j["lib_selected_id"].get<std::string>();
        if(j.contains("lib_filter_modes")&&j["lib_filter_modes"].is_array()) {
            browse.modes.clear();
            for(const auto& value:j["lib_filter_modes"])if(value.is_string())browse.modes.insert(value.get<std::string>());
            AlterEgo::LibraryFilter::Validate(browse.modes);
        } else if(j.contains("lib_filter")&&j["lib_filter"].is_number_integer())
            browse.modes=AlterEgo::LibraryFilter::Legacy(j["lib_filter"].get<int>());
        if (j.contains("lib_collapsed_professions") &&
            j["lib_collapsed_professions"].is_array()) {
            browse.collapsedProfessions.clear();
            for (const auto& prof : j["lib_collapsed_professions"])
                if (prof.is_string())
                    browse.collapsedProfessions.insert(prof.get<std::string>());
        }
        if(j.contains("component_collapsed_kinds")){
            const auto& kinds=j.at("component_collapsed_kinds");
            if(kinds.size()>32)throw std::runtime_error("Library preference exceeds runtime bounds");
            browse.collapsedKinds.clear();
            for(const auto& kind:kinds){
                const auto value=kind.get<std::string>();
                if(value.size()>64)throw std::runtime_error("Library preference exceeds runtime bounds");
                browse.collapsedKinds.insert(value);
            }
        }
        browse.detailOverrides.clear();
        if(j.contains("lib_detail_section_overrides")&&j["lib_detail_section_overrides"].is_array()){
            for(const auto& key:j["lib_detail_section_overrides"])
                if(key.is_string()&&(key=="components"||key=="loadout"))browse.detailOverrides.insert(key.get<std::string>());
        }
}

void WriteCompare(nlohmann::json& j,const CompareView::State& state){
    if (!state.savedId.empty()) j["compare_saved_id"] = state.savedId;
    const auto compare=AlterEgo::CharacterIdentity::EncodeSelection(state.selection);
    const auto previous=AlterEgo::CharacterIdentity::EncodeSelection(state.previousSelection);
    if(!compare.is_null())j["compare_character_ref"]=compare;
    if(!previous.is_null())j["compare_previous_ref"]=previous;
    j["compare_manual"]=state.manual;
    j["compare_build_tab"]=state.buildTab;
    j["compare_equip_tab"]=state.equipmentTab;

}
void ReadCompare(const nlohmann::json& j,CompareView::State& state){
        if (j.contains("compare_saved_id"))
            state.savedId = j["compare_saved_id"].get<std::string>();
        state.selection={};state.previousSelection={};
        if(j.contains("compare_character_ref"))if(const auto v=AlterEgo::CharacterIdentity::DecodeSelection(j["compare_character_ref"]))state.selection=*v;
        if(j.contains("compare_previous_ref"))if(const auto v=AlterEgo::CharacterIdentity::DecodeSelection(j["compare_previous_ref"]))state.previousSelection=*v;
        state.manual=j.value("compare_manual",false);
        state.buildTab=std::clamp(j.value("compare_build_tab",-1),-1,100);
        state.equipmentTab=std::clamp(j.value("compare_equip_tab",0),0,100);

}
void WriteSkins(nlohmann::json& j,const SkinventoryViewState& state){
    // Skinventory state
    j["skin_active_tab"] = state.activeTab;
    j["skin_filters"]={{"category",state.browserFilters.category},{"weight",state.browserFilters.weight},
        {"slot",state.browserFilters.slot},{"weapon",state.browserFilters.weapon},{"rarity",state.browserFilters.rarity}};
    j["skin_selected_id"] = state.selectedId;
    j["skin_show_owned"] = state.showOwned;
    j["skin_show_unowned"] = state.showUnowned;
    j["skin_view_mode"] = state.viewMode;
    // Retain as a bounded session extension so older builds can still read
    // the session; no storage-schema or typed registry revision is needed.
    j["skin_expanded_groups"] = state.expandedGroups;

}
void ReadSkins(const nlohmann::json& j,SkinventoryViewState& state){
        // Skinventory
        if (j.contains("skin_active_tab")) state.activeTab = j["skin_active_tab"].get<int>();
        if(j.contains("skin_filters")&&j["skin_filters"].is_object()) {
            const auto& sf=j["skin_filters"];
            state.browserFilters.category=sf.value("category",Skinventory::Choices{});
            state.browserFilters.weight=sf.value("weight",Skinventory::Choices{});
            state.browserFilters.slot=sf.value("slot",Skinventory::Choices{});
            state.browserFilters.weapon=sf.value("weapon",Skinventory::Choices{});
            state.browserFilters.rarity=sf.value("rarity",Skinventory::Choices{});
            state.browserFilters.Prune();
        } // Old mandatory category navigation is intentionally not a new filter.
        if (j.contains("skin_selected_id")) state.selectedId = j["skin_selected_id"].get<uint32_t>();
        if (j.contains("skin_show_owned")) state.showOwned = j["skin_show_owned"].get<bool>();
        if (j.contains("skin_show_unowned")) state.showUnowned = j["skin_show_unowned"].get<bool>();
        if (j.contains("skin_view_mode")) state.viewMode = Skinventory::Browser::NormalizeMode(j["skin_view_mode"].get<int>());
        if(j.contains("skin_expanded_groups")){
            const auto& groups=j.at("skin_expanded_groups");
            if(!groups.is_array()||groups.size()>4096)throw std::runtime_error("Malformed skin expansion preferences");
            const auto keys=groups.get<std::set<std::string>>();
            for(const auto& key:keys){
                if(key.empty()||key.size()>1024)throw std::runtime_error("Malformed skin expansion key");
                state.expandedGroups.insert(key);
            }
        }
}
}
