#include "GW2API.h"
#include "GW2APILibraryState.h"
#include "AccountIdentity.h"
#include "PublicCatalog.h"
#include "ProfessionMetadataCore.h"
#include "ChatLink.h"
#include "BuildGroupOrder.h"
#include "NativeLibraryStore.h"
#include "NativeLibraryEditing.h"
#include "InfusionTotalsCore.h"
#include "SkillEditCore.h"
#include "LibraryBackup.h"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <set>
#include <memory>
#include <cctype>
#include <climits>
#include <stdexcept>

using json = nlohmann::json;

namespace AlterEgo {
    using namespace GW2APILibraryState;

    // =========================================================================
    // Build Library
    // =========================================================================

    static const char* GameModeToStr(GameMode m) {
        switch (m) {
            case GameMode::PvE:     return "PvE";
            case GameMode::WvW:     return "WvW";
            case GameMode::PvP:     return "PvP";
            case GameMode::Raid:    return "Raid";
            case GameMode::Fractal: return "Fractal";
            default:                return "Other";
        }
    }

    static GameMode StrToGameMode(const std::string& s) {
        if (s == "PvE")     return GameMode::PvE;
        if (s == "WvW")     return GameMode::WvW;
        if (s == "PvP")     return GameMode::PvP;
        if (s == "Raid")    return GameMode::Raid;
        if (s == "Fractal") return GameMode::Fractal;
        return GameMode::Other;
    }

    const std::vector<SavedBuild>& GW2API::GetSavedBuilds() {
        return s_saved_builds;
    }

    static json SerializeSavedBuild(const SavedBuild& b);
    static bool DeserializeSavedBuild(const json& j,SavedBuild& b);
    static std::string LookupComponentDisplayName(const std::string&,uint32_t);

    int GW2API::AddSavedBuild(SavedBuild build,const std::string& setId,const std::string& newSetName,const std::set<std::string>& kinds) {
        int position=-1;
        const bool ok=CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(build.id.empty()) {
                const auto prefix=std::to_string(std::time(nullptr))+"_";
                unsigned n=static_cast<unsigned>(doc.loadouts.size());
                do {build.id=prefix+std::to_string(n++);}while(Composable::FindLoadout(doc,build.id));
            }
            if(Composable::FindLoadout(doc,build.id))return false;
            if(!build.created)build.created=std::time(nullptr);
            position=static_cast<int>(doc.loadouts.size());
            for(int i=position-1;i>=0;--i)if(Composable::ProfessionOf(doc,doc.loadouts[i])==build.profession){position=i+1;break;}
            if(!NativeLibrary::PutLoadout(doc,SerializeSavedBuild(build),error,LookupComponentDisplayName,GW2API::QualifiedEliteId))return false;
            if(!setId.empty()) {
                const auto matches=NativeLibrary::ExactEquipmentSets(doc,SerializeSavedBuild(build));
                if(std::none_of(matches.begin(),matches.end(),[&](const auto& m){return m.id==setId;}))
                    return Composable::Fail(error,"Selected equipment set no longer matches the capture.");
                if(!NativeLibrary::ApplyEquipmentSet(doc,build.id,setId,error))return false;
            } else if(!newSetName.empty()) {
                std::string id="equipment-set:"+build.id;
                for(unsigned n=1;Composable::FindEquipmentSet(doc,id);++n)id="equipment-set:"+build.id+":"+std::to_string(n);
                if(!NativeLibrary::SaveSetFromLoadout(doc,build.id,id,newSetName,error,kinds))return false;
            }
            auto item=std::move(doc.loadouts.back());doc.loadouts.pop_back();
            doc.loadouts.insert(doc.loadouts.begin()+position,std::move(item));
            return true;
        });
        return ok?position:-1;
    }
    bool GW2API::RemoveSavedBuild(const std::string& id,uint64_t expectedRevision) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");return Composable::RemoveLoadout(doc,id,error);});
    }
    bool GW2API::RenameSavedLoadout(const std::string& id,const std::string& name,uint64_t expectedRevision){
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");
            return Composable::RenameLoadout(doc,id,name,error);
        });
    }
    bool GW2API::DuplicateSavedLoadout(const std::string& id,const std::string& name,uint64_t expectedRevision,std::string* savedId){
        std::string newId;
        const bool ok=CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");
            const auto now=std::time(nullptr);
            const auto prefix=std::to_string(now)+"_copy_";
            unsigned n=0;do{newId=prefix+std::to_string(n++);}while(Composable::FindLoadout(doc,newId));
            return Composable::DuplicateLoadout(doc,id,newId,name,static_cast<int64_t>(now),error);
        });
        if(ok&&savedId)*savedId=newId;
        return ok;
    }
    bool GW2API::UpdateSavedBuild(const std::string& id,const std::string& name,const std::string& notes) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string&){
            auto* l=Composable::FindLoadout(doc,id);if(!l)return false;
            l->metadata["name"]=name;l->metadata["notes"]=notes;return true;
        });
    }

    std::optional<int> GW2API::ResolveBuildTraitChoice(uint32_t specId,int tier,int traitId,bool allowImportedChoice){
        const auto si=traitId>0?GetSpecInfo(specId):nullptr;
        return SkillEdit::BuildTraitChoice(tier,traitId,si?&si->major_traits:nullptr,allowImportedChoice);
    }

    std::string GW2API::EncodeSavedBuildToChatLink(const SavedBuild& b,std::string* failure) {
        if(failure)failure->clear();
        auto fail=[&](const char* why)->std::string{if(failure)*failure=why;return {};};
        if(b.profession=="Revenant"&&SkillEdit::UnresolvedStanceEnvironments(b.rev_stance_source))return fail("Revenant stance environment is unresolved.");
        if((b.profession=="Ranger"&&(!SkillEdit::CompanionPairsRepresentable(b.CompanionSlots(false))||b.CompanionPayload(false).size()>4))||
           (b.profession=="Revenant"&&(!SkillEdit::CompanionPairsRepresentable(b.CompanionSlots(true))||b.CompanionPayload(true).size()>4)))return fail("Pet or legend selection is incomplete or unrepresentable.");
        auto inactive=b.inactive_rev_skills;
        auto inactiveContext=b.rev_inactive_context;
        if(b.profession=="Revenant"&&SkillEdit::HasManualSecondStance(b.rev_stance_source)){
            auto stance=SkillEdit::StancePayload(SerializeSavedBuild(b));
            for(size_t env=0;env<2;++env)if(stance.contains(SkillEdit::StanceBarKey(env,1))&&
                !SkillEdit::HasSkillSelection(SkillEdit::JsonDisplayBar(stance.value(SkillEdit::StanceBarKey(env,0),json::object())))&&
                !SkillEdit::HasPaletteBarEvidence(SkillEdit::ReadPaletteEvidence(stance),env!=0))return fail("Revenant first stance skill bar is unresolved.");
            if(!SkillEdit::ProjectManualSecondStancePalettes(stance,b.specializations[2].spec_id,
                ResolveEditableRevenantPalette,[](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},
                ResolveRevenantSkillPalette,inactive,inactiveContext))return fail("Revenant second stance palette or context cannot be resolved.");
        }
        const auto link=ProjectDerivedBuildLink(b,
            [](uint32_t specId,int tier,int traitId)->std::optional<int>{
                return ResolveBuildTraitChoice(specId,tier,traitId,true);
            },
            [&](uint32_t id,int env,int slot,const DecodedBuildLink& decoded)->std::optional<uint32_t>{
                if(b.profession=="Revenant")return ProjectRevenantPalette(b.rev_active_palettes,id,env,slot,decoded,
                    [&](uint32_t skill){return ResolveContextualRevenantSkillPalette(skill,WireLegendPaletteContext(decoded,env),env,slot);});
                if(!id)return 0u;
                const auto value=GetPaletteIdFromSkill(b.profession,id);
                return value?std::optional<uint32_t>(value):std::nullopt;
            },
            [&](int i)->std::optional<uint32_t>{return b.legend_codes[i];},
            inactive,inactiveContext,failure);
        return link?ChatLink::EncodeBuild(*link):std::string{};
    }

    SavedBuild GW2API::CreateBlankBuild(const std::string& profession, GameMode mode) {
        SavedBuild b;
        b.profession = profession;
        b.game_mode = mode;
        b.game_modes = {mode};
        b.name = profession + " Build";
        b.created = time(nullptr);
        return b;
    }

    bool GW2API::ReplaceSavedBuildDefinition(const std::string& id,const SavedBuild& def) {
        SavedBuild draft=def;draft.id=id;return SaveEditedLoadout(draft);
    }
    bool GW2API::SetSavedBuildGameMode(const std::string& id,GameMode mode) {
        return SetSavedBuildGameModes(id,{mode});
    }
    bool GW2API::SetSavedBuildGameModes(const std::string& id,const std::vector<GameMode>& modes) {
        if(modes.empty())return false;
        return CommitComposableEdit([&](Composable::Document& doc,std::string&){
            auto* l=Composable::FindLoadout(doc,id);if(!l)return false;
            json values=json::array();
            for(auto mode:modes)if(std::find(values.begin(),values.end(),json(GameModeToStr(mode)))==values.end())values.push_back(GameModeToStr(mode));
            l->metadata["game_modes"]=values;l->metadata["game_mode"]=values.front();return true;
        });
    }
    bool GW2API::ReorderSavedBuild(int fromIdx,int toIdx) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string&){
            int n=static_cast<int>(doc.loadouts.size());
            if(fromIdx<0||fromIdx>=n||toIdx<0||toIdx>n)return false;
            auto item=std::move(doc.loadouts[fromIdx]);doc.loadouts.erase(doc.loadouts.begin()+fromIdx);
            doc.loadouts.insert(doc.loadouts.begin()+(fromIdx<toIdx?toIdx-1:toIdx),std::move(item));return true;
        });
    }
    struct OrderedLoadout {std::string id,profession;};
    static bool ReorderGraph(Composable::Document& doc,const std::function<bool(std::vector<OrderedLoadout>&)>& operation) {
        std::vector<OrderedLoadout> order;
        for(const auto& l:doc.loadouts)order.push_back({l.id,Composable::ProfessionOf(doc,l)});
        if(!operation(order))return false;
        std::vector<Composable::Loadout> next;
        for(const auto& l:order)next.push_back(*Composable::FindLoadout(doc,l.id));
        doc.loadouts=std::move(next);return true;
    }
    bool GW2API::ReorderSavedBuildGroup(const std::string& from,const std::string& to,bool after) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string&){return ReorderGraph(doc,[&](auto& order){return BuildGroupOrder::MoveGroup(order,from,to,after);});});
    }
    bool GW2API::ReorderSavedBuildInGroup(const std::string& from,const std::string& to,bool after) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string&){return ReorderGraph(doc,[&](auto& order){return BuildGroupOrder::MoveWithinGroup(order,from,to,after);});});
    }

    // Serialize a single SavedBuild to JSON. Used by SaveBuildLibrary and
    // ExportBuildLibraryToFile so the on-disk format stays in lockstep.
    static json SerializeSavedBuild(const SavedBuild& b) {
        json bj;
        bj["id"] = b.id;
        bj["name"] = b.name;
        if (!b.source_character.empty()) bj["source_character"] = b.source_character;
        if(b.source_identity&&b.source_identity->Valid())
            bj["source_identity"]=CharacterIdentity::EncodeProvenance(*b.source_identity);
        if (!b.source_url.empty()) bj["source_url"] = b.source_url;
        bj["chat_link"] = b.chat_link;
        if (!b.ae2_code.empty()) bj["ae2_code"] = b.ae2_code;
        if (!b.original_chat_link.empty()) bj["original_chat_link"]=b.original_chat_link;
        if (!b.original_ae2_code.empty()) bj["original_ae2_code"]=b.original_ae2_code;
        bj["profession"] = b.profession;
        bj["game_mode"] = GameModeToStr(b.game_mode); // Legacy compatibility
        bj["game_modes"] = json::array();
        for (auto mode : (b.game_modes.empty() ? std::vector<GameMode>{b.game_mode} : b.game_modes))
            bj["game_modes"].push_back(GameModeToStr(mode));
        bj["notes"] = b.notes;
        if (!b.import_warning.empty()) bj["import_warning"] = b.import_warning;
        bj["created"] = (int64_t)b.created;

        json specs = json::array();
        for (int i = 0; i < 3; i++) {
            json sj;
            sj["id"] = b.specializations[i].spec_id;
            sj["traits"] = {b.specializations[i].traits[0],
                            b.specializations[i].traits[1],
                            b.specializations[i].traits[2]};
            specs.push_back(sj);
        }
        bj["specializations"] = specs;

        auto skillBarToJson = [](const SkillBar& sb) -> json {
            json sj;
            sj["heal"] = sb.heal;
            sj["utilities"] = {sb.utilities[0], sb.utilities[1], sb.utilities[2]};
            sj["elite"] = sb.elite;
            return sj;
        };
        bj["skills"] = skillBarToJson(b.terrestrial_skills);
        bj["aquatic_skills"] = skillBarToJson(b.aquatic_skills);

        const std::array<uint32_t,4> pets={b.pets.terrestrial[0],b.pets.terrestrial[1],b.pets.aquatic[0],b.pets.aquatic[1]};
        const std::array<uint32_t,4> legends={b.legend_codes[0],b.legend_codes[1],b.legend_codes[2],b.legend_codes[3]};
        if(b.pets_recorded||b.pets_source_slots.is_array()||Composable::HasCompanionSelection(pets))bj["pets"]=b.CompanionPayload(false);
        if(b.legends_recorded||b.legends_source_slots.is_array()||Composable::HasCompanionSelection(legends))bj["legend_codes"]=b.CompanionPayload(true);
        if(b.inactive_rev_skills)bj["inactive_rev_skills"]=*b.inactive_rev_skills;
        if(b.rev_inactive_context)bj["rev_inactive_context"]=*b.rev_inactive_context;
        if(b.rev_active_palettes)bj["rev_active_palettes"]=*b.rev_active_palettes;
        if(b.profession=="Revenant"&&b.rev_stance_source.is_object()){
            // Overlay exact raw evidence for omitted/trailing fields while
            // retaining deliberate typed utility edits in the current bar.
            for(const auto* key:{"skills","aquatic_skills"}){
                if(!b.rev_stance_source.contains(key)){
                    if(!SkillEdit::HasSkillSelection(SkillEdit::JsonDisplayBar(bj.at(key))))bj.erase(key);
                    continue;
                }
                const auto& raw=b.rev_stance_source.at(key);
                if(!raw.is_object())continue;
                bj[key]=NativeLibrary::OverlayRecordedStanceBar(raw,bj.at(key));
            }
            for(const auto* key:{"rev_stance_archive","rev_unresolved","rev_second_skills","rev_second_aquatic_skills"})
                if(b.rev_stance_source.contains(key))bj[key]=b.rev_stance_source.at(key);
        }
        if (!b.weapons.empty()) bj["weapons"] = b.weapons;

        if (!b.gear.empty()) {
            json gearJ = json::object();
            for (const auto& [slot, gs] : b.gear) {
                json gsj;
                if (gs.item_id != 0) gsj["item_id"] = gs.item_id;
                if (gs.infusion_snapshot) gsj["infusion_snapshot"] = true;
                if (!gs.infusion_ids.empty()) gsj["infusion_ids"] = gs.infusion_ids;
                if (!gs.infusion_attributes.empty())
                    gsj["infusion_attributes"] = gs.infusion_attributes;
                gsj["stat_id"] = gs.stat_id;
                gsj["stat_name"] = gs.stat_name;
                if (!gs.rune.empty()) gsj["rune"] = gs.rune;
                if (gs.rune_id != 0) gsj["rune_id"] = gs.rune_id;
                if (!gs.sigil.empty()) gsj["sigil"] = gs.sigil;
                if (gs.sigil_id != 0) gsj["sigil_id"] = gs.sigil_id;
                if (!gs.sigil2.empty()) gsj["sigil2"] = gs.sigil2;
                if (gs.sigil2_id != 0) gsj["sigil2_id"] = gs.sigil2_id;
                if (!gs.infusion.empty()) gsj["infusion"] = gs.infusion;
                if (!gs.weapon_type.empty()) gsj["weapon_type"] = gs.weapon_type;
                gearJ[slot] = gsj;
            }
            bj["gear"] = gearJ;
        }
        if (!b.infusion_totals.empty()) {
            json requirements = json::array();
            for (const auto& inf : b.infusion_totals)
                requirements.push_back({{"item_id", inf.item_id}, {"count", inf.count},
                                        {"attribute", inf.attribute}});
            bj["infusion_totals"] = requirements;
        }
        if (b.infusion_summary_present) {
            bj["infusion_summary_present"] = true;
            bj["infusion_ar_total"] = b.infusion_ar_total;
            bj["infusion_stat_totals"] = b.infusion_stat_totals;
        }
        if (!b.rune_name.empty()) bj["rune_name"] = b.rune_name;
        if (b.rune_id != 0) bj["rune_id"] = b.rune_id;
        if (!b.relic_name.empty()) bj["relic_name"] = b.relic_name;
        if (b.relic_id != 0) bj["relic_id"] = b.relic_id;
        return bj;
    }

    nlohmann::json GW2API::EditorBuildSnapshot(const SavedBuild& draft) {
        auto snapshot=SerializeSavedBuild(draft);
        // Codes are derived from editable fields, not separate user edits.
        snapshot.erase("chat_link");snapshot.erase("ae2_code");
        return snapshot;
    }

    static std::string LookupComponentDisplayName(const std::string& category, uint32_t id) {
        if (category == "spec" || category == "spec_class") {
            if (const auto info = GW2API::GetSpecInfo(id)) {
                if(category=="spec")return info->name;
                if(!info->profession.empty()&&!info->name.empty())
                    return info->profession+(info->elite?":elite":":core");
            }
        } else if (category == "skill") {
            if (const auto info = GW2API::GetSkillInfo(id)) return info->name;
        } else if(category=="pet"){
            const auto catalog=PublicCatalog::Get();
            if(const auto* pet=PublicCatalog::FindPet(catalog->pets,id))return pet->name;
        } else if(category=="legend"){
            const auto catalog=PublicCatalog::Get();
            if(const auto* legend=PublicCatalog::FindLegend(catalog->legends,id))return legend->name;
        } else if (category == "stat") {
            if (const auto info = GW2API::GetItemStatInfo(id)) return info->name;
        } else {
            if (const auto info = GW2API::GetItemInfo(id)) return info->name;
        }
        return {};
    }

    // Parse one build entry. Returns false if the entry is missing required fields.
    static bool DeserializeSavedBuild(const json& bj, SavedBuild& b) {
        if (!bj.is_object()) return false;
        b.id = bj.value("id", "");
        b.name = bj.value("name", "");
        b.source_character = bj.value("source_character", "");
        b.source_identity.reset();
        if(bj.contains("source_identity")){
            b.source_identity=CharacterIdentity::DecodeProvenance(bj.at("source_identity"));
            if(!b.source_identity)return false;
        }
        b.source_url = bj.value("source_url", "");
        b.chat_link = bj.value("chat_link", "");
        b.ae2_code = bj.value("ae2_code", "");
        b.original_chat_link=bj.value("original_chat_link",std::string());
        b.original_ae2_code=bj.value("original_ae2_code",std::string());
        b.profession = bj.value("profession", "");
        b.game_mode = StrToGameMode(bj.value("game_mode", "PvE"));
        if (bj.contains("game_modes") && bj["game_modes"].is_array()) {
            for (const auto& entry : bj["game_modes"]) {
                if (!entry.is_string()) continue;
                auto mode = StrToGameMode(entry.get<std::string>());
                if (std::find(b.game_modes.begin(), b.game_modes.end(), mode) == b.game_modes.end())
                    b.game_modes.push_back(mode);
            }
        }
        if (b.game_modes.empty()) b.game_modes.push_back(b.game_mode);
        b.game_mode = b.game_modes.front();
        b.notes = bj.value("notes", "");
        b.import_warning = bj.value("import_warning", "");
        b.created = bj.value("created", (int64_t)0);

        if (bj.contains("specializations") && bj["specializations"].is_array()) {
            int idx = 0;
            for (const auto& sj : bj["specializations"]) {
                if (idx >= 3) break;
                b.specializations[idx].spec_id = sj.value("id", (uint32_t)0);
                if (sj.contains("traits") && sj["traits"].is_array()) {
                    int ti = 0;
                    for (const auto& t : sj["traits"]) {
                        if (ti >= 3) break;
                        b.specializations[idx].traits[ti] = t.get<int>();
                        ti++;
                    }
                }
                idx++;
            }
        }

        auto parseSkillBarJson = [](const json& sj) -> SkillBar {
            SkillBar sb;
            sb.heal = sj.value("heal", (uint32_t)0);
            if (sj.contains("utilities") && sj["utilities"].is_array()) {
                int i = 0;
                for (const auto& u : sj["utilities"]) {
                    if (i >= 3) break;
                    sb.utilities[i] = u.is_null()?0:u.get<uint32_t>();
                    i++;
                }
            }
            sb.elite = sj.value("elite", (uint32_t)0);
            return sb;
        };

        if (bj.contains("skills"))
            b.terrestrial_skills = parseSkillBarJson(bj["skills"]);
        if (bj.contains("aquatic_skills"))
            b.aquatic_skills = parseSkillBarJson(bj["aquatic_skills"]);

        b.pets_recorded=bj.contains("pets")&&bj["pets"].is_array();
        b.legends_recorded=bj.contains("legend_codes")&&bj["legend_codes"].is_array();
        b.pets_source_slots=bj.value("pets",json());
        b.legends_source_slots=bj.value("legend_codes",json());
        const auto pets=Composable::ProjectCompanionSlots(b.pets_source_slots,UINT32_MAX);
        const auto legends=Composable::ProjectCompanionSlots(b.legends_source_slots,UINT8_MAX);
        for(size_t i=0;i<4;++i){
            if(i<2)b.pets.terrestrial[i]=pets[i];else b.pets.aquatic[i-2]=pets[i];
            b.legend_codes[i]=static_cast<uint8_t>(legends[i]);
        }
        b.rev_active_palettes=SkillEdit::ReadPaletteEvidence(bj);
        // An anomalous extension is preserved in the native graph,
        // but cannot become a typed protocol value by truncation.
        b.inactive_rev_skills=SkillEdit::ReadInactivePalettes(bj);
        b.rev_inactive_context=SkillEdit::ReadInactiveLegendContext(bj);
        if(b.profession=="Revenant")b.rev_stance_source=SkillEdit::StancePayload(bj);
        if (bj.contains("weapons") && bj["weapons"].is_array()) {
            for (const auto& w : bj["weapons"])
                b.weapons.push_back(w.get<uint32_t>());
        }

        if (bj.contains("gear") && bj["gear"].is_object()) {
            for (auto it = bj["gear"].begin(); it != bj["gear"].end(); ++it) {
                BuildGearSlot gs;
                gs.slot = it.key();
                gs.item_id = it.value().value("item_id", (uint32_t)0);
                gs.infusion_snapshot = it.value().value("infusion_snapshot", false);
                if (it.value().contains("infusion_ids") && it.value()["infusion_ids"].is_array()) {
                    for (const auto& infusion : it.value()["infusion_ids"]) {
                        uint32_t id=0;
                        if(Composable::ReadItemId(infusion,id))gs.infusion_ids.push_back(id);
                        else return false; // Never silently drop a slot or shift its attributes.
                    }
                }
                if (it.value().contains("infusion_attributes") &&
                    it.value()["infusion_attributes"].is_array()) {
                    for (const auto& attr : it.value()["infusion_attributes"])
                        gs.infusion_attributes.push_back(attr.is_string() ? attr.get<std::string>() : "");
                    // Never trust mismatched lengths in hand-edited or older JSON.
                    // Attribute-only requirements are valid; pad the shorter array, never truncate.
                    const auto positions=std::max(gs.infusion_ids.size(),gs.infusion_attributes.size());
                    gs.infusion_ids.resize(positions);gs.infusion_attributes.resize(positions);
                }
                gs.stat_id = it.value().value("stat_id", (uint32_t)0);
                gs.stat_name = it.value().value("stat_name", "");
                gs.rune = it.value().value("rune", "");
                gs.rune_id = it.value().value("rune_id", (uint32_t)0);
                gs.sigil = it.value().value("sigil", "");
                gs.sigil_id = it.value().value("sigil_id", (uint32_t)0);
                gs.sigil2 = it.value().value("sigil2", "");
                gs.sigil2_id = it.value().value("sigil2_id", (uint32_t)0);
                gs.infusion = it.value().value("infusion", "");
                gs.weapon_type = it.value().value("weapon_type", "");
                b.gear[gs.slot] = gs;
            }
        }
        if (bj.contains("infusion_totals") && bj["infusion_totals"].is_array()) {
            for (const auto& inf : bj["infusion_totals"]) {
                if (!inf.is_object()) continue;
                BuildInfusionTotal requirement;
                requirement.item_id = inf.value("item_id", (uint32_t)0);
                requirement.count = inf.value("count", 0);
                requirement.attribute = inf.value("attribute", "");
                if ((requirement.item_id != 0 || !requirement.attribute.empty()) && requirement.count > 0 && requirement.count <= 25)
                    b.infusion_totals.push_back(std::move(requirement));
            }
        }
        b.infusion_summary_present = bj.value("infusion_summary_present", false);
        if (b.infusion_summary_present) {
            b.infusion_ar_total = std::max(0, bj.value("infusion_ar_total", 0));
            if (bj.contains("infusion_stat_totals") && bj["infusion_stat_totals"].is_object()) {
                for (auto it = bj["infusion_stat_totals"].begin();
                     it != bj["infusion_stat_totals"].end(); ++it)
                    if (it.value().is_number_integer())
                        b.infusion_stat_totals[it.key()] = std::max(0, it.value().get<int>());
            }
        }
        b.rune_name = bj.value("rune_name", "");
        b.rune_id = bj.value("rune_id", (uint32_t)0);
        b.relic_name = bj.value("relic_name", "");
        b.relic_id = bj.value("relic_id", (uint32_t)0);
        return true;
    }

    bool GW2API::LoadBuildLibrary(std::string* deferredAlert) {
        std::lock_guard<std::mutex> persist(g_loadoutPersistenceMutex);
        NativeLibrary::Snapshot state;
        std::string error;
        auto& store=NativeLibrary::RuntimeStore();
        if(!store.Open(GetDataDirectory(),error)||!store.Read(state,error)) {
            if(s_api)s_api->Log(LOGL_WARNING,"AlterEgo",error.c_str());
            if(deferredAlert)*deferredAlert=error;
            else if(s_api)s_api->GUI_SendAlert(error.c_str());
            return false;
        }
        auto loaded=std::move(state.loadouts);

        json legacy;
        if (!Composable::ToLegacy(loaded, legacy, error)) return false;
        std::vector<SavedBuild> parsed;
        try {
            for (const auto& entry : legacy.at("builds")) {
                SavedBuild saved;
                if (!DeserializeSavedBuild(entry, saved))
                    return false; // Do not silently discard incomplete entries.
                parsed.push_back(std::move(saved));
            }
        } catch (...) { return false; }
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            s_saved_builds = std::move(parsed);
            g_loadoutDocument = std::move(loaded);
            g_loadoutDocumentLoaded = true;
            g_buildLibraryRevision.fetch_add(1);
        }
        return true;
    }

    static std::optional<uint32_t> CachedSkillEliteRequirement(const std::string& profession,uint32_t id){
        const auto skill=GW2API::GetSkillInfo(id);
        if(!skill||std::find(skill->professions.begin(),skill->professions.end(),profession)==skill->professions.end())
            return std::nullopt;
        if(skill->specialization){
            const auto spec=GW2API::GetSpecInfo(skill->specialization);
            if(!spec||!spec->elite||spec->profession!=profession)return std::nullopt;
        }
        return skill->specialization;
    }

    static SkillEdit::ContextVerdict CachedOrdinarySkillAdmission(const std::string& profession,const char* role,
        std::optional<uint32_t> elite,bool aquatic,uint32_t id){
        const auto info=GW2API::GetSkillInfo(id);
        return info?SkillEdit::OrdinarySkillContextVerdict(profession,role,elite,aquatic,id,
            info->type,info->professions,info->specialization,info->no_underwater):SkillEdit::ContextVerdict::Unknown;
    }
    // Apply native commands atomically; publish only after the durable commit.
    bool GW2API::CommitComposableEdit(
        const std::function<bool(Composable::Document&, std::string&)>& edit,bool validateSkillEdit,
        const json* sourceEvidence,std::string* editError,const Composable::StagedRevenantReference* stagedStances) {
        std::lock_guard<std::mutex> persist(g_loadoutPersistenceMutex);
        NativeLibrary::Snapshot snapshot;
        std::string error;
        // The caller owns the synchronous error output; it is never stored
        // globally or shared across transactions.
        struct ErrorOutput{std::string& error;std::string* output;~ErrorOutput(){if(output)*output=error;}} report{error,editError};
        auto& store=NativeLibrary::RuntimeStore();
        if(!store.Read(snapshot,error))return false;
        auto& before=snapshot.loadouts;
        Composable::Document next=before;
        if (!edit(next, error) || !Composable::Validate(next, error))
            return false;
        if(validateSkillEdit){
            const auto group=next.components.find("skills");
            if(group!=next.components.end())for(const auto& part:group->second){
                const auto* prior=Composable::Find(before,"skills",part.id);
                if(prior&&prior->data==part.data)continue;
                const auto elite=Composable::StoredSkillsElite(part.data);
                const auto profession=Composable::StoredSkillsProfession(part.data);
                if(!elite||profession.empty())return Composable::Fail(error,"Skills profession or specialization ownership is unresolved.");
                if(*elite){
                    const auto spec=GW2API::GetSpecInfo(*elite);
                    if(!spec||!spec->elite||spec->profession!=profession)return Composable::Fail(error,"Skills specialization metadata is incompatible or unavailable.");
                }
            }
        }
        if(validateSkillEdit&&!Composable::ValidateEditedSkillsOwnership(before,next,GW2API::QualifiedEliteId,error)){
            if(s_api)s_api->Log(LOGL_WARNING,"AlterEgo",error.c_str());
            return false;
        }
        // A private recorded provider refresh may retain unknown exact
        // physical slots, not newly known-incompatible ordinary choices.
        if((validateSkillEdit||sourceEvidence)&&!Composable::ValidateEditedOrdinarySkills(before,next,GW2API::QualifiedEliteId,
            CachedOrdinarySkillAdmission,error,sourceEvidence)){
            if(s_api)s_api->Log(LOGL_WARNING,"AlterEgo",error.c_str());
            return false;
        }
        if(validateSkillEdit&&!Composable::ValidateEditedRevenantWithStagedReference(before,next,
            stagedStances?*stagedStances:Composable::StagedRevenantReference{},GW2API::RevenantEliteContext,
            [](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},error,
            GW2API::ResolveEditableRevenantPalette,GW2API::ResolveRevenantSkillPalette)){
            if(s_api)s_api->Log(LOGL_WARNING,"AlterEgo",error.c_str());
            return false;
        }
        // Already an explicit library transaction: name-only metadata changes
        // share its revision, durable commit and publication. No new SQL/HTTP
        // is triggered by ordinary rendering.
        Composable::RepairSkillsProfessions(next,GW2API::CachedSkillProfessions);
        Composable::RepairSkillsSpecializations(next,GW2API::QualifiedEliteId,CachedSkillEliteRequirement);
        Composable::RefreshEditedAutomaticNames(before,next,LookupComponentDisplayName);
        Composable::RepairPendingNames(next,LookupComponentDisplayName);
        Composable::RepairAutomaticBaseBuildNames(next,LookupComponentDisplayName);
        if(!Composable::ValidateNoNewInfusionConflicts(before,next,error)){
            if(s_api)s_api->Log(LOGL_WARNING,"AlterEgo",error.c_str());
            return false;
        }

        // The game chat link is derived from specialization/skill selection.
        // AE2 embeds both skills and gear; invalidate it whenever a component
        // changes, instead of leaving an authoritative-looking stale code.
        std::set<std::string> affected;
        for (auto& loadout : next.loadouts) {
            auto* previous = Composable::FindLoadout(before, loadout.id);
            if (!previous) { affected.insert(loadout.id); continue; }
            bool changed = false, buildChanged = false;
            const auto oldRefs=Composable::EffectiveRefs(before,*previous);
            const auto newRefs=Composable::EffectiveRefs(next,loadout);
            for (const auto& kind : Composable::Kinds()) {
                auto oldRef = oldRefs.find(kind);
                auto newRef = newRefs.find(kind);
                if(oldRef==oldRefs.end()&&newRef==newRefs.end())continue;
                if (oldRef == oldRefs.end() || newRef == newRefs.end()) {
                    changed = true;
                    if(!Composable::IsEquipmentKind(kind))buildChanged=true;
                    continue;
                }
                const auto* oldPart = Composable::Find(before, kind, oldRef->second);
                const auto* newPart = Composable::Find(next, kind, newRef->second);
                // Reassignment/copy of an identical component does not
                // invalidate cached codes or require palette re-encoding.
                // Only a semantic payload change does.
                if (!oldPart || !newPart || (!NativeLibrary::ExactContent(oldPart->data,newPart->data)&&
                    (kind!="skills"||!NativeLibrary::ExactContent(Composable::SkillSelectionPayload(oldPart->data),
                                                                 Composable::SkillSelectionPayload(newPart->data))))) {
                    changed = true;
                    if (!Composable::IsEquipmentKind(kind)) buildChanged = true;
                }
            }
            if(previous->equipment_set_id!=loadout.equipment_set_id||previous->fashion_id!=loadout.fashion_id||oldRefs!=newRefs)affected.insert(loadout.id);
            if (changed) loadout.metadata.erase("ae2_code");
            if (changed || !NativeLibrary::ExactContent(previous->metadata,loadout.metadata)) affected.insert(loadout.id);
            if (buildChanged) {
                json recomposed;
                if (!Composable::Resolve(next, loadout, recomposed, error)) return false;
                SavedBuild saved;
                if (!DeserializeSavedBuild(recomposed, saved)) return false;
                const auto link = GW2API::EncodeSavedBuildToChatLink(saved);
                if (link.empty()) loadout.metadata.erase("chat_link");
                else loadout.metadata["chat_link"] = link;
            }
        }
        std::map<std::string,SavedBuild> cached;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            for(const auto& b:s_saved_builds)cached.emplace(b.id,b);
        }
        std::vector<SavedBuild> projected;projected.reserve(next.loadouts.size());
        try {
            for(const auto& l:next.loadouts) {
                auto existing=cached.find(l.id);
                if(!affected.count(l.id)&&existing!=cached.end()) {
                    projected.push_back(std::move(existing->second));continue;
                }
                json entry;SavedBuild record;
                if(!Composable::Resolve(next,l,entry,error)||!DeserializeSavedBuild(entry,record))return false;
                projected.push_back(std::move(record));
            }
        } catch(...) {return false;}
        auto proposed=snapshot;proposed.loadouts=next;
        if (!store.Commit(snapshot,std::move(proposed),error)) {
            if(s_api)s_api->Log(LOGL_WARNING,"AlterEgo",error.c_str());
            return false;
        }

        {
            std::lock_guard<std::mutex> lock(GW2API::s_mutex);
            GW2API::s_saved_builds = std::move(projected);
            g_loadoutDocument = std::move(next);
            g_loadoutDocumentLoaded = true;
            g_buildLibraryRevision.fetch_add(1);
        }
        return true;
    }

    bool GW2API::SaveEditedLoadout(const SavedBuild& draft, uint64_t expectedRevision) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(expectedRevision && expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed while editing.");
            auto* l=Composable::FindLoadout(doc,draft.id);json raw;SavedBuild old;
            if(!l||!Composable::Resolve(doc,*l,raw,error)||!DeserializeSavedBuild(raw,old))return false;
            return NativeLibrary::PutLoadout(doc,NativeLibrary::PatchDraft(raw,SerializeSavedBuild(old),SerializeSavedBuild(draft)),error,LookupComponentDisplayName,GW2API::QualifiedEliteId);
        },true);
    }

    bool GW2API::RebaseLoadoutDraft(SavedBuild& draft,const std::string& oldSet,const std::string& oldFashion,
        const std::map<std::string,std::string>& oldRefs,const std::string& newSet,const std::string& newFashion,
        const std::map<std::string,std::string>& newRefs,uint64_t revision,std::string& error,
        const std::map<std::string,std::string>& oldInherited,const std::map<std::string,std::string>& newInherited,
        unsigned* clearedSkills,SkillEdit::DraftSkillPruning* automaticPruning){
        if(clearedSkills)*clearedSkills=0;
        auto pruning=automaticPruning?*automaticPruning:SkillEdit::DraftSkillPruning{};
        json snapshot;Composable::Document doc;
        if(revision!=GetBuildLibraryRevision()||!GetComposableLoadouts(snapshot)||
           revision!=GetBuildLibraryRevision()||!Composable::FromJson(snapshot,doc,error))
            return Composable::Fail(error,"Library changed or could not be loaded.");
        const auto originalGraph=doc;
        if(!NativeLibrary::SaveParentReferenceDraft(doc,draft.id,oldSet,oldFashion,oldRefs,oldInherited,{},error))return false;
        auto* l=Composable::FindLoadout(doc,draft.id);
        json before;SavedBuild baseline;
        if(!l||!Composable::Resolve(doc,*l,before,error)||!DeserializeSavedBuild(before,baseline))return false;
        const auto previousRefs=Composable::EffectiveRefs(doc,*l);
        auto edited=NativeLibrary::PatchDraft(before,SerializeSavedBuild(baseline),SerializeSavedBuild(draft));
        doc=originalGraph;
        if(!NativeLibrary::SaveParentReferenceDraft(doc,draft.id,newSet,newFashion,newRefs,newInherited,{},error))return false;
        l=Composable::FindLoadout(doc,draft.id);
        json replacement;if(!l||!Composable::Resolve(doc,*l,replacement,error))return false;
        const auto afterRefs=Composable::EffectiveRefs(doc,*l);
        const auto oldParts=Composable::Split(before),editedParts=Composable::Split(edited);
        for(const auto& [kind,data]:editedParts){
            const auto old=previousRefs.find(kind),now=afterRefs.find(kind);
            const auto oldId=old==previousRefs.end()?std::string{}:old->second;
            const auto newId=now==afterRefs.end()?std::string{}:now->second;
            if(oldId!=newId&&!NativeLibrary::ExactContent(oldParts.at(kind),data)){
                if(kind=="legends"&&draft.profession=="Revenant"){
                    const auto sourceSpecs=draft.staged_stance_selection?
                        draft.staged_stance_selection->specs:SkillEdit::ContextSpecializations(oldParts.at("base_build"));
                    if(NativeLibrary::DiscardAutomaticStanceReplacement(edited,before,sourceSpecs,GW2API::RevenantEliteContext,
                        [](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;}))
                        continue;
                }
                if(kind=="skills"){
                    // Use actual transient slot-removal evidence, not a
                    // reconstruction from the final elite. Preserve raw
                    // extensions in the comparison just as for manual edits.
                    auto pruned=baseline;
                    pruning.ApplyToBaseline(pruned.terrestrial_skills,false);
                    pruning.ApplyToBaseline(pruned.aquatic_skills,true);
                    const auto prunedParts=Composable::Split(NativeLibrary::PatchDraft(before,
                        SerializeSavedBuild(baseline),SerializeSavedBuild(pruned)));
                    if(NativeLibrary::ExactContent(Composable::SkillSelectionPayload(prunedParts.at(kind)),
                        Composable::SkillSelectionPayload(data))){
                        // Discard only the automatic clearing diff so that
                        // it cannot overwrite the newly selected skill bar.
                        for(const auto& [field,owner]:Composable::RootOwnership()){
                            if(owner!="skills")continue;
                            if(before.contains(field))edited[field]=before.at(field);
                            else edited.erase(field);
                        }
                        continue;
                    }
                }
                return Composable::Fail(error,"Cannot replace "+kind+" while it has unsaved content edits. Undo those edits or save first.");
            }
        }
        SavedBuild rebased;
        if(!DeserializeSavedBuild(NativeLibrary::PatchDraft(replacement,before,edited),rebased))
            return Composable::Fail(error,"Selected components cannot be projected.");
        const auto previous=QualifiedEliteId(draft.profession,{draft.specializations[0].spec_id,
            draft.specializations[1].spec_id,draft.specializations[2].spec_id});
        const bool baseChanged=previousRefs.at("base_build")!=afterRefs.at("base_build");
        // Explicit reference replacement rechecks the resulting bar, even if
        // the elite identity did not change or Skills was selected in tandem.
        const auto selectionKind=draft.profession=="Revenant"?"legends":"skills";
        const bool skillsChanged=previousRefs.at(selectionKind)!=afterRefs.at(selectionKind);
        if(skillsChanged)pruning={};
        if(rebased.profession=="Revenant"){
            // A reference rebase materializes a new projection, so carry the
            // editor-only selection context explicitly. Capture it only
            // after the new reference is qualified against the durable graph.
            rebased.staged_stance_selection=draft.staged_stance_selection;
            if(skillsChanged){
                SkillEdit::StanceReferenceContext selected{afterRefs.at("base_build"),afterRefs.at("legends"),
                    {rebased.specializations[0].spec_id,rebased.specializations[1].spec_id,rebased.specializations[2].spec_id}};
                const auto* owner=Composable::FindLoadout(originalGraph,draft.id);
                const auto* original=owner?Composable::DirectComponent(originalGraph,*owner,"legends"):nullptr;
                if(!original)return Composable::Fail(error,"Original Stances reference is unavailable.");
                Composable::StagedRevenantReference source{draft.id,selected.base,selected.stances,selected.specs};
                Composable::Document qualified;
                if(!Composable::QualifyStagedRevenantReference(originalGraph,source,qualified,GW2API::RevenantEliteContext,
                    [](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},error,
                    GW2API::ResolveEditableRevenantPalette,GW2API::ResolveRevenantSkillPalette))return false;
                if(original->id==selected.stances)rebased.staged_stance_selection.reset();
                else rebased.staged_stance_selection=std::move(selected);
            }
        }
        if(rebased.profession=="Revenant"&&baseChanged&&!skillsChanged&&
           !ReconcileDraftStanceSpecialization(rebased,draft.specializations[2].spec_id))
            return Composable::Fail(error,"The new Base Build stance context could not be qualified.");
        const auto cleared=ReconcileDraftSkillSpecialization(rebased,previous,baseChanged||skillsChanged,&pruning);
        if(clearedSkills)*clearedSkills=cleared;
        if(automaticPruning)*automaticPruning=pruning;
        draft=std::move(rebased);return true;
    }

    std::optional<std::string> GW2API::QualifiedEliteContext(const std::string& profession,const std::array<uint32_t,3>& specs){
        if(!ProfessionMetadata::Code(profession))return std::nullopt;
        return SkillEdit::ResolveEliteContext(specs,[&](uint32_t id)->SkillEdit::EliteContext{
            const auto spec=GetSpecInfo(id);
            if(!spec||spec->profession!=profession||spec->name.empty())return std::nullopt;
            return spec->elite?spec->name:std::string{};
        });
    }
    std::optional<uint32_t> GW2API::QualifiedEliteId(const std::string& profession,const std::array<uint32_t,3>& specs){
        const auto context=QualifiedEliteContext(profession,specs);
        if(!context)return std::nullopt;
        return context->empty()?0u:specs[2];
    }
    bool GW2API::TransitionDraftStances(SavedBuild& draft,const json& pairs,uint32_t previousThird){
        if(draft.profession!="Revenant"||!RevenantEliteContext({draft.specializations[0].spec_id,
            draft.specializations[1].spec_id,draft.specializations[2].spec_id}))return false;
        auto raw=SerializeSavedBuild(draft);
        auto stance=SkillEdit::StancePayload(raw);
        // A missing raw source bar is not an explicit empty configuration.
        if(draft.rev_stance_source.is_object())for(const auto* key:{"skills","aquatic_skills"})
            if(!draft.rev_stance_source.contains(key)&&!SkillEdit::HasSkillSelection(SkillEdit::JsonDisplayBar(stance.value(key,json::object()))))stance.erase(key);
        if(!SkillEdit::TransitionStanceContext(stance,pairs,previousThird,draft.specializations[2].spec_id))return false;
        SkillEdit::ApplyStancePayload(draft,stance);
        return true;
    }
    bool GW2API::ReconcileDraftStanceSpecialization(SavedBuild& draft,uint32_t previousThird){
        if(draft.profession!="Revenant")return false;
        if(previousThird==draft.specializations[2].spec_id)return true;
        const auto elite=RevenantEliteContext({draft.specializations[0].spec_id,draft.specializations[1].spec_id,draft.specializations[2].spec_id});
        const auto pairs=SkillEdit::ReconcileStanceChoices(draft.CompanionPayload(true),elite,
            [](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;});
        // A fresh empty Base Build needs no historical context. Its first
        // specialization selections must be editable in any order.
        if(!Composable::HasContextualStanceConfiguration(SkillEdit::StancePayload(SerializeSavedBuild(draft)))){
            if(pairs!=draft.CompanionPayload(true)){
                const auto slots=SkillEdit::JsonCompanionSlots(pairs,255);
                for(size_t i=0;i<4;++i)draft.legend_codes[i]=static_cast<uint8_t>(slots.values[i]);
                draft.legends_source_slots=pairs;draft.legends_recorded=true;
            }
            return true;
        }
        if(!elite)return false;
        return TransitionDraftStances(draft,pairs,previousThird);
    }
    unsigned GW2API::ReconcileDraftSkillSpecialization(SavedBuild& draft,std::optional<uint32_t> previous,bool explicitReferenceChange,
        SkillEdit::DraftSkillPruning* automaticPruning){
        if(draft.profession=="Revenant")return 0; // retain exact legend/palette evidence
        const auto next=QualifiedEliteId(draft.profession,{draft.specializations[0].spec_id,
            draft.specializations[1].spec_id,draft.specializations[2].spec_id});
        auto requirement=[&](uint32_t id){return CachedSkillEliteRequirement(draft.profession,id);};
        auto reconcile=[&](auto& bar,bool aquatic){
            const auto old=SkillEdit::DisplayBar(bar);
            const auto cleared=SkillEdit::ClearIncompatibleEliteSkills(bar,previous,next,requirement,explicitReferenceChange,
                automaticPruning?&automaticPruning->pending[aquatic?1:0]:nullptr);
            if(cleared&&automaticPruning)automaticPruning->RecordAutomatic(aquatic,old,SkillEdit::DisplayBar(bar));
            return cleared;
        };
        return reconcile(draft.terrestrial_skills,false)+reconcile(draft.aquatic_skills,true);
    }
    unsigned GW2API::ResolvePendingDraftSkillPruning(SavedBuild& draft,SkillEdit::DraftSkillPruning& automaticPruning){
        if(draft.profession=="Revenant"||!automaticPruning.HasPending())return 0;
        const auto next=QualifiedEliteId(draft.profession,{draft.specializations[0].spec_id,
            draft.specializations[1].spec_id,draft.specializations[2].spec_id});
        auto requirement=[&](uint32_t id){return CachedSkillEliteRequirement(draft.profession,id);};
        auto reconcile=[&](auto& bar,bool aquatic){
            const auto old=SkillEdit::DisplayBar(bar);
            const auto cleared=SkillEdit::ResolvePendingEliteSkills(bar,next,requirement,automaticPruning.pending[aquatic?1:0]);
            if(cleared)automaticPruning.RecordAutomatic(aquatic,old,SkillEdit::DisplayBar(bar));
            return cleared;
        };
        return reconcile(draft.terrestrial_skills,false)+reconcile(draft.aquatic_skills,true);
    }
    std::optional<std::string> GW2API::RevenantEliteContext(const std::array<uint32_t,3>& specs){
        return QualifiedEliteContext("Revenant",specs);
    }
    std::vector<std::string> GW2API::RevenantContextWarnings(const json& raw){
        if(!raw.is_object()||raw.value("profession",std::string())!="Revenant")return {};
        const auto specs=SkillEdit::ContextSpecializations(raw);
        const auto context=RevenantEliteContext(specs);
        const auto elite=context?std::optional<uint32_t>(context->empty()?0:specs[2]):std::nullopt;
        auto warnings=SkillEdit::RevenantContextWarnings(raw,context,elite,
            [](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},
            [](uint32_t id)->std::optional<uint32_t>{
                const auto skill=GetSkillInfo(id);
                if(!skill||!skill->specialization)return std::nullopt;
                const auto spec=GetSpecInfo(skill->specialization);
                if(!spec||!spec->elite||spec->profession!="Revenant")return std::nullopt;
                return spec->id;
            },
            [](uint32_t id)->std::optional<bool>{const auto skill=GetSkillInfo(id);return skill?skill->no_underwater:std::nullopt;});
        const auto unresolved=SkillEdit::UnresolvedStanceEnvironments(raw);
        for(size_t env=0;env<2;++env)if(unresolved&(1u<<env))
            warnings.push_back(std::string(env?"Aquatic":"Terrestrial")+" stance configuration unresolved; previous source context retained.");
        return warnings;
    }
    bool GW2API::ReviewUnifiedLoadout(const SavedBuild& draft,const std::string& setId,const std::string& fashionId,
        const std::map<std::string,std::string>& refs,uint64_t revision,json& review,std::string& error,bool includeAll,
        const std::map<std::string,std::string>& inherited,json* reviewedSkillPlan){
        if(reviewedSkillPlan)reviewedSkillPlan->clear();
        json snapshot;Composable::Document doc;
        review=json::array();
        if(revision!=GetBuildLibraryRevision()||!GetComposableLoadouts(snapshot)||
           revision!=GetBuildLibraryRevision()||!Composable::FromJson(snapshot,doc,error))
            return Composable::Fail(error,"Library changed or could not be loaded.");
        const auto* original=Composable::FindLoadout(doc,draft.id);
        if(GetInfusionMode(draft)==InfusionMode::Conflict&&original&&
            Composable::InfusionReferenceMode(doc,Composable::EffectiveRefs(doc,*original))!=InfusionMode::Conflict)
            return Composable::Fail(error,"Resolve the mixed infusion requirements in the Loadout draft before saving.");
        if(!inherited.empty()){
            const auto* set=Composable::FindEquipmentSet(doc,setId);
            if(!set)return Composable::Fail(error,"Linked Equipment Set no longer exists.");
            const auto owners=Composable::EquipmentSetUsers(doc,setId).size();
            for(const auto& [kind,id]:inherited){
                const auto old=set->refs.find(kind);
                const auto* prior=old==set->refs.end()?nullptr:Composable::Find(doc,kind,old->second);
                const auto* selected=Composable::Find(doc,kind,id);
                if(!prior||!selected)return Composable::Fail(error,"Inherited reference no longer exists.");
                json affected=json::array();
                for(const auto& owner:doc.loadouts)if(owner.equipment_set_id==setId&&owner.id!=draft.id)
                    affected.push_back(owner.metadata.value("name",owner.id));
                review.push_back({{"kind",kind},{"name",prior->name+" -> "+selected->name},
                    {"reference",true},{"shared",owners+(original&&original->equipment_set_id!=setId?1:0)>1},
                    {"owners",1},{"loadouts",owners+(original&&original->equipment_set_id!=setId?1:0)},
                    {"set_users",owners},{"affected",affected}});
            }
        }
        const bool baseReferenceChanged=original&&refs.count("base_build")&&original->refs.at("base_build")!=refs.at("base_build");
        const auto source=Composable::StagedRevenantSource(doc,draft.id,refs,draft.staged_stance_selection);
        Composable::Document qualified;
        if(!source.owner.empty()){
            if(!Composable::QualifyStagedRevenantReference(doc,source,qualified,GW2API::RevenantEliteContext,
                [](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},error,
                GW2API::ResolveEditableRevenantPalette,GW2API::ResolveRevenantSkillPalette))return false;
        }
        if(!NativeLibrary::SaveParentReferenceDraft(doc,draft.id,setId,fashionId,refs,inherited,{},error))return false;
        const auto* l=Composable::FindLoadout(doc,draft.id);
        json raw;SavedBuild baseline;
        if(!l||!Composable::Resolve(doc,*l,raw,error)||!DeserializeSavedBuild(raw,baseline))return false;
        const auto edited=NativeLibrary::PatchDraft(raw,SerializeSavedBuild(baseline),SerializeSavedBuild(draft));
        const auto changes=NativeLibrary::UnifiedChanges(doc,*l,raw,edited,GW2API::QualifiedEliteId,baseReferenceChanged);
        const auto skillPlan=NativeLibrary::UnifiedSkillReviewPlan(doc,changes,edited,GW2API::RevenantContextWarnings,
            GW2API::RevenantEliteContext,[](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},GW2API::ResolveEditableRevenantPalette,GW2API::ResolveRevenantSkillPalette,
            source.owner.empty()?nullptr:&qualified,source.Token());
        if(skillPlan.is_null())return Composable::Fail(error,"Could not review the affected skill contexts.");
        if(reviewedSkillPlan)*reviewedSkillPlan=skillPlan;
        const auto& warnings=skillPlan.at("warnings");
        if(!warnings.empty())review.push_back({{"kind","revenant_context"},{"warnings",warnings}});
        for(const auto& change:changes){
            if(inherited.count(change.kind))return Composable::Fail(error,"Save the selected "+change.kind+" reference before editing its contents.");
            const bool shared=!change.oldId.empty()&&(change.owners>1||change.loadouts>1||change.setUsers>1);
            const auto* oldPart=Composable::Find(doc,change.kind,change.oldId);
            const bool privateOnly=change.kind=="skills"&&oldPart&&
                Composable::StoredSkillsElite(oldPart->data)!=Composable::StoredSkillsElite(change.data);
            if(!includeAll&&!shared&&change.matches.empty()&&!privateOnly)continue;
            std::string reuse;
            if(!change.matches.empty())reuse=change.matches.front().name;
            json row={{"kind",change.kind},{"name",change.name},{"shared",shared},
                {"owners",change.owners},{"loadouts",change.loadouts},{"set_users",change.setUsers},{"reuse",reuse},{"private_only",privateOnly}};
            if(change.kind=="base_build")for(const auto& planRow:skillPlan.at("changes"))
                if(planRow.value("kind",std::string())==change.kind&&!planRow.value("stance_error",std::string()).empty())
                    row["shared_blocked"]=planRow.at("stance_error");
            if(shared){
                json affected=json::array();
                for(const auto& id:Composable::EffectiveComponentUsers(doc,change.kind,change.oldId)){
                    if(id==draft.id)continue;
                    const auto* owner=Composable::FindLoadout(doc,id);
                    if(!owner)continue;
                    auto label=owner->metadata.value("name",id);
                    if(Composable::IsRevenantContextKind(change.kind)){
                        for(const auto& planRow:skillPlan.at("changes")){
                            if(planRow.value("kind",std::string())!=change.kind)continue;
                            const auto& ownerWarnings=planRow.at("owner_warnings");
                            if(ownerWarnings.contains(id))for(const auto& issue:ownerWarnings.at(id))
                                label+="; "+issue.get<std::string>();
                        }
                    }
                    affected.push_back(label);
                }
                row["affected"]=std::move(affected);
            }
            review.push_back(std::move(row));
        }
        return true;
    }

    bool GW2API::SaveUnifiedLoadout(const SavedBuild& draft,const std::string& setId,const std::string& fashionId,
        const std::map<std::string,std::string>& refs,const std::set<std::string>& sharedKinds,uint64_t revision,
        const std::map<std::string,std::string>& inherited,const std::set<std::string>& sharedReferences,
        const json& recordedSource,const std::map<std::string,std::string>& recordedSourceRefs,std::string* editError,
        const json* reviewedSkillPlan){
        const auto draftSnapshot=EditorBuildSnapshot(draft);
        const bool recordedEvidence=NativeLibrary::RecordedSourceSkillContextUnchanged(
            recordedSource,draftSnapshot,recordedSourceRefs,refs,sharedKinds);
        const bool retainedSourceSlots=NativeLibrary::RecordedSourceContextUnchanged(
            recordedSource,draftSnapshot,recordedSourceRefs,refs,sharedKinds)&&draft.profession!="Revenant";
        Composable::StagedRevenantReference stagedStances;
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(revision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed while editing.");
            const auto* original=Composable::FindLoadout(doc,draft.id);
            const bool baseReferenceChanged=original&&refs.count("base_build")&&original->refs.at("base_build")!=refs.at("base_build");
            stagedStances=Composable::StagedRevenantSource(doc,draft.id,refs,draft.staged_stance_selection);
            Composable::Document qualified;
            if(!stagedStances.owner.empty()&&!Composable::QualifyStagedRevenantReference(doc,stagedStances,qualified,GW2API::RevenantEliteContext,
                [](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},error,
                GW2API::ResolveEditableRevenantPalette,GW2API::ResolveRevenantSkillPalette))return false;
            if(!NativeLibrary::SaveParentReferenceDraft(doc,draft.id,setId,fashionId,refs,inherited,sharedReferences,error))return false;
            auto* l=Composable::FindLoadout(doc,draft.id);
            json raw;SavedBuild baseline;
            if(!l||!Composable::Resolve(doc,*l,raw,error)||!DeserializeSavedBuild(raw,baseline))return false;
            const auto edited=NativeLibrary::PatchDraft(raw,SerializeSavedBuild(baseline),SerializeSavedBuild(draft));
            for(const auto& change:NativeLibrary::UnifiedChanges(doc,*l,raw,edited,GW2API::QualifiedEliteId,baseReferenceChanged))
                if(inherited.count(change.kind))return Composable::Fail(error,"Save the selected "+change.kind+" reference before editing its contents.");
            return NativeLibrary::PutUnifiedLoadout(doc,edited,sharedKinds,error,LookupComponentDisplayName,GW2API::QualifiedEliteId,baseReferenceChanged,reviewedSkillPlan,GW2API::RevenantContextWarnings,
                GW2API::RevenantEliteContext,[](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},GW2API::ResolveEditableRevenantPalette,GW2API::ResolveRevenantSkillPalette,
                stagedStances.owner.empty()?nullptr:&qualified,stagedStances.Token());
        },!recordedEvidence,retainedSourceSlots?&recordedSource:nullptr,editError,&stagedStances);
    }

    bool GW2API::GetComposableLoadouts(nlohmann::json& snapshot) {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (!g_loadoutDocumentLoaded) return false;
        snapshot = Composable::ToJson(g_loadoutDocument);
        return true;
    }

    bool GW2API::AssignLoadoutComponent(const std::string& loadoutId,
                                        const std::string& kind,
                                        const std::string& componentId) {
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            return Composable::Assign(doc, loadoutId, kind, componentId, error);
        },true);
    }

    bool GW2API::CopyLoadoutComponent(const std::string& loadoutId,
                                      const std::string& kind,
                                      const std::string& newComponentName) {
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            static std::atomic<uint64_t> counter{0};
            const std::string prefix = kind + ":" + loadoutId + ":copy:";
            const std::string id = prefix + std::to_string(std::time(nullptr)) +
                ":" + std::to_string(counter.fetch_add(1));
            return Composable::CopyForLoadout(doc, loadoutId, kind, id,
                                               newComponentName, error);
        });
    }

    bool GW2API::CopyEditedLoadoutComponent(const std::string& loadoutId,
                                            const std::string& kind,
                                            const std::string& sourceComponentId,
                                            const std::string& name,
                                            const nlohmann::json& data,uint64_t expectedRevision,Composable::NameOrigin nameOrigin,const json* reviewedBaseStances) {
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed while editing.");
            if(!Composable::ValidNameOrigin(nameOrigin))return false;
            json stancePlan=json::array();
            if(kind=="base_build"&&!NativeLibrary::ReviewedBaseStanceTransitions(doc,sourceComponentId,data,loadoutId,
                GW2API::RevenantEliteContext,[](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},reviewedBaseStances,stancePlan,error))return false;
            static std::atomic<uint64_t> counter{0};
            std::string id;
            do {
                id = kind + ":" + loadoutId + ":private:" +
                    std::to_string(std::time(nullptr)) + ":" +
                    std::to_string(counter.fetch_add(1));
            } while (Composable::Find(doc, kind, id));
            if(!Composable::CopyEditedForLoadout(doc,loadoutId,kind,id,name,data,error,sourceComponentId))return false;
            auto* part=Composable::Find(doc,kind,id);part->nameOrigin=nameOrigin;
            if(Composable::IsAutomaticName(nameOrigin))Composable::ApplyGeneratedName(doc,kind,*part,LookupComponentDisplayName);
            return NativeLibrary::ApplyBaseStanceTransitions(doc,stancePlan,error,LookupComponentDisplayName);
        },true);
    }

    bool GW2API::ReuseEditedLoadoutComponent(const std::string& loadoutId,
        const std::string& kind,const std::string& sourceId,
        const std::string& candidateId,const nlohmann::json& draft,
        uint64_t expectedRevision,const json* reviewedBaseStances) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error) {
            if(expectedRevision!=g_buildLibraryRevision.load())
                return Composable::Fail(error,"Library changed since reuse was selected.");
            json stancePlan=json::array();
            if(kind=="base_build"&&!NativeLibrary::ReviewedBaseStanceTransitions(doc,sourceId,draft,loadoutId,
                GW2API::RevenantEliteContext,[](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},reviewedBaseStances,stancePlan,error))return false;
            if(!NativeLibrary::ReuseEditedForLoadout(doc,loadoutId,kind,sourceId,
                candidateId,draft,error,GW2API::QualifiedEliteId))return false;
            return NativeLibrary::ApplyBaseStanceTransitions(doc,stancePlan,error,LookupComponentDisplayName);
        },true);
    }

    bool GW2API::EditSharedLoadoutComponent(const std::string& kind,
                                             const std::string& componentId,
                                             const nlohmann::json& data) {
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            return Composable::UpdateShared(doc, kind, componentId, data, error);
        },true);
    }

    bool GW2API::EditAndRenameLoadoutComponent(const std::string& kind,
                                               const std::string& componentId,
                                               const std::string& name,
                                               const nlohmann::json& data,uint64_t expectedRevision,Composable::NameOrigin nameOrigin,const json* reviewedBaseStances) {
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed while editing.");
            json stancePlan=json::array();
            if(kind=="base_build"&&!NativeLibrary::ReviewedBaseStanceTransitions(doc,componentId,data,{},
                GW2API::RevenantEliteContext,[](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},reviewedBaseStances,stancePlan,error))return false;
            const auto* previous=Composable::Find(doc,kind,componentId);
            if(!previous||!Composable::ValidNameOrigin(nameOrigin))return false;
            auto target=*previous;target.name=name;target.data=data;target.nameOrigin=nameOrigin;
            if(Composable::IsAutomaticName(nameOrigin)&&
                (previous->name!=name||previous->nameOrigin!=nameOrigin||!NativeLibrary::ExactContent(previous->data,data)))
                Composable::ApplyGeneratedName(doc,kind,target,LookupComponentDisplayName);
            if(!Composable::UpdateSharedNamed(doc,kind,componentId,target.name,data,error))return false;
            Composable::Find(doc,kind,componentId)->nameOrigin=target.nameOrigin;
            return NativeLibrary::ApplyBaseStanceTransitions(doc,stancePlan,error,LookupComponentDisplayName);
        },true);
    }

    bool GW2API::SetLoadoutFashion(const std::string& loadoutId,
                                   const std::string& fashionId) {
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            return Composable::LinkFashion(doc, loadoutId, fashionId, error);
        });
    }


    bool GW2API::ConsolidateLoadoutComponent(const std::string& kind,const std::string& source,const std::string& survivor,uint64_t expectedRevision) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed since confirmation.");
            return NativeLibrary::ConsolidateExact(doc,kind,source,survivor,error,GW2API::QualifiedEliteId,
                GW2API::RevenantEliteContext,[](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;});
        },true);
    }

    bool GW2API::CreateLoadoutComponent(const std::string& kind,
                                         const std::string& name,
                                         const nlohmann::json& data,
                                         std::string* savedId, bool reuseExact, const std::string& profession,
                                         Composable::NameOrigin nameOrigin,bool generateName,bool validateSkillEdit,
                                         const json& captureContext) {
        if (Composable::ComponentNameKey(name).empty() || !data.is_object() || !Composable::IsKind(kind)||!Composable::ValidNameOrigin(nameOrigin))
            return false;
        std::string resultId;
        const bool ok = CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            if(kind=="skills"&&Composable::StoredSkillsProfession(data)=="Revenant")
                return Composable::Fail(error,"Revenant uses Stances, not ordinary Skills.");
            if(kind=="skills"&&validateSkillEdit&&!Composable::StoredSkillsElite(data))
                return Composable::Fail(error,"Choose a Skills specialization.");
            if(reuseExact)for(const auto& match:NativeLibrary::EditIndex(doc).Matches(kind,data,profession,true)){
                if(kind=="skills"&&!captureContext.empty()){
                    const auto* candidate=Composable::Find(doc,kind,match.id);
                    if(!candidate||!Composable::CurrentSkillsReuseAllowed(doc,*candidate,captureContext,
                        captureContext.value("legend_codes",json::array()),GW2API::QualifiedEliteId))continue;
                }
                if(kind=="legends"&&Composable::HasContextualStanceConfiguration(data)){
                    const auto* candidate=Composable::Find(doc,kind,match.id);
                    if(captureContext.empty()||!candidate||!Composable::CurrentStancesReuseAllowed(doc,*candidate,captureContext))continue;
                }
                resultId=match.id;return true;
            }
            static std::atomic<uint64_t> counter{0};
            std::string id;
            do {
                id = kind + ":created:" + std::to_string(std::time(nullptr)) +
                     ":" + std::to_string(counter.fetch_add(1));
            } while (Composable::Find(doc, kind, id));
            Composable::Component part{id,Composable::UniqueComponentName(doc,kind,name),data,nameOrigin};
            if(generateName&&Composable::IsAutomaticName(nameOrigin))Composable::ApplyGeneratedName(doc,kind,part,LookupComponentDisplayName);
            doc.components[kind].push_back(std::move(part));
            resultId = id;
            return Composable::Validate(doc, error);
        },validateSkillEdit);
        if (ok && savedId) *savedId = resultId;
        return ok;
    }

    bool GW2API::DuplicateLoadoutComponent(const std::string& kind,
                                            const std::string& componentId,
                                            const std::string& name,std::string* savedId,uint64_t expectedRevision) {
        if (!Composable::IsKind(kind) || Composable::ComponentNameKey(name).empty()) return false;
        std::string resultId;
        const bool ok=CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");
            const auto* original = Composable::Find(doc, kind, componentId);
            if (!original) return Composable::Fail(error, "Component not found.");
            Composable::Component copy = *original;
            static std::atomic<uint64_t> counter{0};
            do {
                copy.id = kind + ":copy:" + std::to_string(std::time(nullptr)) +
                          ":" + std::to_string(counter.fetch_add(1));
            } while (Composable::Find(doc, kind, copy.id));
            copy.name = Composable::UniqueComponentName(doc, kind, name);
            copy.nameOrigin=Composable::NameOrigin::Manual;
            resultId=copy.id;
            doc.components[kind].push_back(std::move(copy));
            return true;
        });
        if(ok&&savedId)*savedId=resultId;
        return ok;
    }

    bool GW2API::RenameLoadoutComponent(const std::string& kind,
                                         const std::string& componentId,
                                         const std::string& name,uint64_t expectedRevision,Composable::NameOrigin nameOrigin) {
        if (!Composable::IsKind(kind) || name.empty()||!Composable::ValidNameOrigin(nameOrigin)) return false;
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");
            auto* component = Composable::Find(doc, kind, componentId);
            if (!component) return Composable::Fail(error, "Component not found.");
            if(Composable::IsAutomaticName(nameOrigin)){
                Composable::ApplyGeneratedName(doc,kind,*component,LookupComponentDisplayName);
                return true;
            }
            if (Composable::ComponentNameKey(name).empty() ||
                (Composable::ComponentNameKey(name) != Composable::ComponentNameKey(component->name) &&
                 !Composable::ComponentNameAvailable(doc, kind, name, componentId)))
                return Composable::Fail(error, "A component with this name already exists.");
            component->name = name;
            component->nameOrigin=nameOrigin;
            return true;
        });
    }

    bool GW2API::DeleteUnusedLoadoutComponent(const std::string& kind,
                                               const std::string& componentId,uint64_t expectedRevision) {
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");
            return Composable::RemoveUnreferenced(doc, kind, componentId, error);
        });
    }


    std::string GW2API::SuggestLibraryComponentName(const std::string& kind,
                                                      const nlohmann::json& data,bool requestMissing) {
        if(!requestMissing)return Composable::SuggestComponentName(kind,data,LookupComponentDisplayName);
        std::vector<uint32_t> specs,skills,items;
        auto name=Composable::SuggestComponentName(kind,data,[&](const std::string& category,uint32_t id){
            auto resolved=LookupComponentDisplayName(category,id);
            if(resolved.empty()){
                if(category=="spec"||category=="spec_class")specs.push_back(id);
                else if(category=="skill")skills.push_back(id);
                else if(category=="item")items.push_back(id);
            }
            return resolved;
        });
        auto dedup=[](auto& ids){std::sort(ids.begin(),ids.end());ids.erase(std::unique(ids.begin(),ids.end()),ids.end());};
        dedup(specs);dedup(skills);dedup(items);
        if(!specs.empty())FetchSpecDetailsAsync(specs);
        if(!skills.empty())FetchSkillDetailsAsync(skills);
        if(!items.empty())FetchItemDetailsAsync(items);
        return name;
    }

    void GW2API::RepairPendingLibraryNames(){
        // Called after cached metadata is loaded, before runtime callbacks.
        // The existing persistence owner revalidates the current durable graph.
        // A no-op does not publish a revision or write the database.
        CommitComposableEdit([&](Composable::Document& doc,std::string&){
            const bool skills=Composable::RepairSkillsProfessions(doc,GW2API::CachedSkillProfessions);
            const bool elite=Composable::RepairSkillsSpecializations(doc,GW2API::QualifiedEliteId,CachedSkillEliteRequirement);
            const bool names=Composable::RepairPendingNames(doc,LookupComponentDisplayName);
            const bool baseNames=Composable::RepairAutomaticBaseBuildNames(doc,LookupComponentDisplayName);
            return names||baseNames||skills||elite;
        });
    }

    std::string GW2API::SuggestCapturedComponentName(const SavedBuild& capture,
                                                      const std::string& kind) {
        const auto fields = Composable::Split(SerializeSavedBuild(capture),GW2API::QualifiedEliteId);
        auto selected = fields.find(kind);
        if (selected == fields.end()) return "Component";
        const auto proposed = SuggestLibraryComponentName(kind, selected->second);
        nlohmann::json snapshot;
        Composable::Document doc;
        std::string error;
        if (!GetComposableLoadouts(snapshot) || !Composable::FromJson(snapshot, doc, error))
            return proposed;
        const auto context=SerializeSavedBuild(capture);
        for(const auto& match:NativeLibrary::EditIndex(doc).Matches(kind,selected->second,capture.profession,true)){
            if(kind=="skills"){
                const auto* candidate=Composable::Find(doc,kind,match.id);
                if(!candidate||!Composable::CurrentSkillsReuseAllowed(doc,*candidate,context,
                    context.value("legend_codes",json::array()),GW2API::QualifiedEliteId))continue;
            }
            if(kind=="legends"){
                const auto* candidate=Composable::Find(doc,kind,match.id);
                if(!candidate||!Composable::CurrentStancesReuseAllowed(doc,*candidate,context))continue;
            }
            return match.name;
        }
        return Composable::UniqueComponentName(doc, kind, proposed);
    }

    bool GW2API::SaveCapturedLoadoutComponent(const SavedBuild& capture,
                                               const std::string& kind,
                                               const std::string& name,
                                               std::string* savedId, bool reuseExact) {
        if (!Composable::IsKind(kind) || name.empty()) return false;
        const auto fields = Composable::Split(SerializeSavedBuild(capture),GW2API::QualifiedEliteId);
        auto selected = fields.find(kind);
        if (selected == fields.end()||!Composable::KindApplies(kind,capture.profession)||
            (Composable::IsOptionalKind(kind)&&selected->second.empty())) return false;
        return CreateLoadoutComponent(kind,name,selected->second,savedId,reuseExact,capture.profession,
            reuseExact?Composable::NameOrigin::Automatic:Composable::NameOrigin::Manual,reuseExact,false,SerializeSavedBuild(capture));
    }

    bool GW2API::SaveCapturedEquipmentSet(const SavedBuild& capture,const std::string& name,std::string* savedId,const std::set<std::string>& kinds) {
        if(capture.gear.empty()||Composable::ComponentNameKey(name).empty())return false;
        std::string id;
        const bool ok=CommitComposableEdit([&](Composable::Document& doc,std::string& error) {
            const std::string prefix="equipment-set:"+std::to_string(std::time(nullptr))+":";
            unsigned n=0;
            do{id=prefix+std::to_string(n++);}while(Composable::FindEquipmentSet(doc,id));
            return NativeLibrary::PutEquipmentSet(doc,id,name,SerializeSavedBuild(capture),error,LookupComponentDisplayName,kinds);
        });
        if(ok&&savedId)*savedId=id;
        return ok;
    }
    bool GW2API::ApplyEquipmentSet(const std::string& loadoutId,const std::string& setId) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error) {
            return NativeLibrary::ApplyEquipmentSet(doc,loadoutId,setId,error);
        });
    }
    bool GW2API::DetachEquipmentSet(const std::string& loadoutId) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            return NativeLibrary::DetachEquipmentSet(doc,loadoutId,error);
        });
    }
    bool GW2API::SaveLoadoutAsEquipmentSet(const std::string& loadoutId,const std::string& name,std::string* savedId,const std::set<std::string>& kinds,std::optional<uint64_t> expectedRevision) {
        std::string id;
        const bool ok=CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(expectedRevision&&*expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");
            const std::string prefix="equipment-set:"+loadoutId+":";
            unsigned n=0;do{id=prefix+std::to_string(n++);}while(Composable::FindEquipmentSet(doc,id));
            return NativeLibrary::SaveSetFromLoadout(doc,loadoutId,id,name,error,kinds);
        });
        if(ok&&savedId)*savedId=id;
        return ok;
    }
    bool GW2API::DuplicateEquipmentSet(const std::string& setId,const std::string& name,std::string* savedId,uint64_t expectedRevision) {
        std::string id;
        const bool ok=CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");
            const auto* source=Composable::FindEquipmentSet(doc,setId);
            if(!source||Composable::ComponentNameKey(name).empty())return Composable::Fail(error,"Invalid equipment set.");
            auto copy=*source;
            unsigned n=0;do{id=setId+":copy:"+std::to_string(n++);}while(Composable::FindEquipmentSet(doc,id));
            copy.id=id;copy.name=name;doc.equipment_sets.push_back(std::move(copy));return true;
        });
        if(ok&&savedId)*savedId=id;
        return ok;
    }
    bool GW2API::CreateEquipmentSet(const std::string& name,const std::map<std::string,std::string>& refs,uint64_t revision,std::string* savedId) {
        std::string id;
        const bool ok=CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(revision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed while editing.");
            unsigned n=0;do{id="equipment-set:manual:"+std::to_string(n++);}while(Composable::FindEquipmentSet(doc,id));
            return NativeLibrary::CreateEquipmentSet(doc,id,name,refs,error);
        });
        if(ok&&savedId)*savedId=id;
        return ok;
    }
    bool GW2API::SaveEquipmentSetDraft(const std::string& id,const std::string& name,const std::map<std::string,std::string>& refs,uint64_t revision) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(revision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed while editing.");
            return NativeLibrary::SaveEquipmentSetDraft(doc,id,name,refs,error);
        });
    }
    bool GW2API::SaveLoadoutReferenceDraft(const std::string& id,const std::string& setId,const std::string& fashionId,const std::map<std::string,std::string>& refs,uint64_t revision) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(revision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed while editing.");
            const auto* original=Composable::FindLoadout(doc,id);
            const auto* originalBase=original?Composable::DirectComponent(doc,*original,"base_build"):nullptr;
            const auto previousThird=originalBase?SkillEdit::ThirdSpecialization(originalBase->data):0u;
            const bool stanceChanged=original&&refs.count("legends")&&original->refs.count("legends")&&
                original->refs.at("legends")!=refs.at("legends");
            const bool baseChanged=original&&refs.count("base_build")&&
                original->refs.at("base_build")!=refs.at("base_build");
            if(!NativeLibrary::SaveLoadoutReferenceDraft(doc,id,setId,fashionId,refs,error))return false;
            if(!baseChanged)return true;
            const auto* selected=Composable::FindLoadout(doc,id);
            json raw;SavedBuild draft;
            if(!selected||!Composable::Resolve(doc,*selected,raw,error)||!DeserializeSavedBuild(raw,draft))return false;
            const auto baseline=SerializeSavedBuild(draft);
            if(draft.profession=="Revenant"&&!stanceChanged&&
               !ReconcileDraftStanceSpecialization(draft,previousThird))
                return Composable::Fail(error,"The new Base Build stance context could not be qualified.");
            ReconcileDraftSkillSpecialization(draft,std::nullopt,true);
            // Use the same private replacement and exact round-trip policy as
            // the graphical editor; never rewrite the old shared Skills.
            return NativeLibrary::PutUnifiedLoadout(doc,
                NativeLibrary::PatchDraft(raw,baseline,SerializeSavedBuild(draft)),{},error,
                LookupComponentDisplayName,GW2API::QualifiedEliteId,true);
        },true);
    }
    bool GW2API::AssignEquipmentSetComponent(const std::string& setId,const std::string& kind,const std::string& componentId,uint64_t revision) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(revision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; reopen set editor.");
            return NativeLibrary::AssignSetComponent(doc,setId,kind,componentId,error);
        });
    }
    std::vector<std::pair<std::string,std::string>> GW2API::FindCapturedEquipmentSets(const SavedBuild& capture) {
        json raw;Composable::Document doc;std::string error;
        std::vector<std::pair<std::string,std::string>> result;
        if(GetComposableLoadouts(raw)&&Composable::FromJson(raw,doc,error))
            for(const auto& match:NativeLibrary::ExactEquipmentSets(doc,SerializeSavedBuild(capture)))
                result.emplace_back(match.id,match.name);
        return result;
    }
    bool GW2API::RenameEquipmentSet(const std::string& setId,const std::string& name,uint64_t expectedRevision) {
        if(Composable::ComponentNameKey(name).empty())return false;
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error) {
            if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");
            auto* set=Composable::FindEquipmentSet(doc,setId);
            if(!set)return false;
            set->name=name;return true;
        });
    }
    bool GW2API::RemoveEquipmentSet(const std::string& setId,uint64_t expectedRevision) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error) {
            if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");
            auto it=std::find_if(doc.equipment_sets.begin(),doc.equipment_sets.end(),
                [&](const auto& set){return set.id==setId;});
            if(it==doc.equipment_sets.end()||!Composable::EquipmentSetUsers(doc,setId).empty())return false;
            doc.equipment_sets.erase(it);return true;
        });
    }

    bool GW2API::ReplaceCapturedLoadoutComponent(const SavedBuild& capture,
                                                  const std::string& kind,
                                                  const std::string& componentId,std::string* editError) {
        if (!Composable::IsKind(kind) || componentId.empty()) return false;
        const auto parts = Composable::Split(SerializeSavedBuild(capture),GW2API::QualifiedEliteId);
        const auto selected = parts.find(kind);
        if (selected == parts.end()||!Composable::KindApplies(kind,capture.profession)||
            (Composable::IsCompanionKind(kind)&&selected->second.empty())) return false;
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            const auto* existing = Composable::Find(doc, kind, componentId);
            if (!existing) return Composable::Fail(error, "Component not found.");
            if (!Composable::CaptureProfessionCompatible(doc, kind, componentId,
                    capture.profession, error)) return false;
            if(kind=="skills"&&!Composable::ValidateCapturedSkillsReplacement(doc,componentId,selected->second,
                parts.at("base_build"),GW2API::QualifiedEliteId,error))return false;
            auto replacement=Composable::ReplaceCapturedFieldsPreservingExtensions(existing->data,selected->second);
            if(kind=="legends"){
                // Replace known source fields as one authoritative snapshot.
                // Do not relabel old inactive/active evidence as newly retrieved.
                for(const auto* field:{"rev_active_palettes","inactive_rev_skills","rev_inactive_context","rev_stance_archive","rev_unresolved","rev_second_skills","rev_second_aquatic_skills"})
                    if(!selected->second.contains(field))replacement.erase(field);
                if(!Composable::ValidateCapturedStancesReplacement(doc,componentId,selected->second,replacement,
                    parts.at("base_build"),error))return false;
            }
            // Ranger pair capture is likewise a snapshot, not a manual
            // selection or a merge with unrelated older companion slots.
            return Composable::UpdateShared(doc,kind,componentId,replacement,error);
        },kind=="base_build",nullptr,editError);
    }

    bool GW2API::ImportPortableComponent(const json& packet,std::string* savedId){
        std::string kind,error;
        Composable::Component imported;
        if(!Composable::ImportComponent(packet,kind,imported,error))return false;
        // A portable record is retained independently, without certifying
        // eligibility or assigning it to an existing owner. Manual editing
        // and future assignment still use their ordinary graph guards.
        return CreateLoadoutComponent(kind,imported.name,imported.data,savedId,false,{},
            imported.nameOrigin,false,false);
    }

    bool GW2API::ImportPortableLoadout(const nlohmann::json& packet) {
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            static std::atomic<uint64_t> counter{0};
            std::string id;
            do {
                id = "portable:" + std::to_string(std::time(nullptr)) + ":" +
                    std::to_string(counter.fetch_add(1));
            } while (Composable::FindLoadout(doc, id));
            if(!Composable::ImportPortableLoadout(doc,packet,id,error,GW2API::QualifiedEliteId))return false;
            auto* imported=Composable::FindLoadout(doc,id);
            if(imported)imported->fashion_id.clear(); // Portable single-loadout links do not carry Fashion data.
            return true;
        });
    }

    bool GW2API::ExportBuildLibraryToFile(const std::string& path) {
        std::string error;return Backup::Export(GetDataDirectory(),Backup::Builds,path,false,error);
    }
    bool GW2API::ImportBuildLibraryFromFile(const std::string& path,bool replaceAll,
                                            int& addedOut,int& skippedOut,std::string& errOut) {
        addedOut=skippedOut=0;
        Backup::Package p;Backup::Plan plan;std::string recovery;
        if(!Backup::ReadPackage(path,p,errOut)||!Backup::Prepare(GetDataDirectory(),p,Backup::Builds,replaceAll,plan,errOut)||
           !Backup::Apply(GetDataDirectory(),plan,recovery,errOut))return false;
        addedOut=static_cast<int>(plan.buildAdded);skippedOut=static_cast<int>(plan.buildSkipped);
        return LoadBuildLibrary();
    }

} // namespace AlterEgo
