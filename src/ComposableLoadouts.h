#pragma once
#include "CharacterProvenance.h"
#include "ComponentNameOrigin.h"
#include "UntrustedInput.h"
#include "EquipmentChoiceCore.h"
#include "InfusionTotalsCore.h"
#include "BuildCompareCore.h"
#include "SkillEditCore.h"
#include "ProfessionMetadataTypes.h"
// Alter Ego v3 composable Loadout model.
//
// This is a pure, platform-independent data layer. Build templates, physical
// equipment, and functional upgrade requirements are different concerns.
// The existing SavedBuild representation remains a compatibility view.
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cctype>
#include <limits>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace AlterEgo { namespace Composable {

using Json = nlohmann::json;
constexpr int kVersion = 3;
constexpr const char* kFormat = "alter_ego_component_graph";
inline constexpr const char* kStancesLabel = "Stances";

inline const std::array<std::string, 12>& Kinds() {
    static const std::array<std::string, 12> values = {{
        "base_build", "skills", "weapons", "sigils", "armor",
        "runes", "trinkets", "relic", "infusions", "aquatic", "pets", "legends"
    }};
    return values;
}
inline bool IsKind(const std::string& kind) {
    return std::find(Kinds().begin(), Kinds().end(), kind) != Kinds().end();
}
inline bool Fail(std::string& error, const std::string& what) {
    error = what;
    return false;
}

struct Component {
    std::string id, name;
    Json data = Json::object();
    NameOrigin nameOrigin=NameOrigin::Unknown;
};
inline bool DecodeNameOrigin(const Json& record,NameOrigin& result){
    result=NameOrigin::Unknown;
    const auto it=record.find("name_origin");
    if(it==record.end())return true;
    if(!it->is_string())return false;
    const auto& name=it->get_ref<const std::string&>();
    if(name=="unknown")return true;
    if(name=="manual")result=NameOrigin::Manual;
    else if(name=="automatic")result=NameOrigin::Automatic;
    else if(name=="automatic_pending")result=NameOrigin::AutomaticPending;
    else return false;
    return true;
}
inline void EncodeNameOrigin(Json& record,NameOrigin value){
    switch(value){
    case NameOrigin::Unknown:record.erase("name_origin");break;
    case NameOrigin::Manual:record["name_origin"]="manual";break;
    case NameOrigin::Automatic:record["name_origin"]="automatic";break;
    case NameOrigin::AutomaticPending:record["name_origin"]="automatic_pending";break;
    }
}
struct Loadout {
    std::string id;
    Json metadata = Json::object(); // Existing name, notes, modes, provenance, etc.
    std::map<std::string, std::string> refs; // Stable component IDs by category.
    std::string fashion_id;          // Optional reference to FashionLibrary::Look::id.
    std::string equipment_set_id;    // Linked set owns only its included categories.
};
struct EquipmentSet {
    std::string id, name;
    std::map<std::string, std::string> refs;
};
struct Document {
    std::map<std::string, std::vector<Component>> components;
    std::vector<Loadout> loadouts;
    std::vector<EquipmentSet> equipment_sets;
};
// Companion kinds have an intrinsic profession. Skills carry their own typed
// profession when known; legacy unqualified payloads remain readable.
inline std::string CompanionProfession(const std::string& kind) {
    return kind=="pets"?"Ranger":kind=="legends"?"Revenant":"";
}
inline const char* CompanionField(const std::string& kind) {
    return kind=="pets"?"pets":kind=="legends"?"legend_codes":"";
}
inline bool IsCompanionKind(const std::string& kind) {
    return !CompanionProfession(kind).empty();
}
inline bool KindApplies(const std::string& kind,const std::string& profession) {
    return (kind!="skills"||profession!="Revenant")&&(!IsCompanionKind(kind)||CompanionProfession(kind)==profession);
}
inline bool IsOptionalKind(const std::string& kind) {
    return kind=="aquatic"||IsCompanionKind(kind);
}
inline bool IncludeSplitKind(const std::string& kind,const Json& data,const std::string& profession) {
    return KindApplies(kind,profession)&&(!IsOptionalKind(kind)||!data.empty()||
        (kind=="legends"&&profession=="Revenant"));
}
inline bool IsEquipmentKind(const std::string& kind) {
    return IsKind(kind) && kind != "base_build" && kind != "skills" && !IsCompanionKind(kind);
}
inline EquipmentSet* FindEquipmentSet(Document& doc,const std::string& id) {
    for(auto& set:doc.equipment_sets) if(set.id==id)return &set;
    return nullptr;
}
inline const EquipmentSet* FindEquipmentSet(const Document& doc,const std::string& id) {
    for(const auto& set:doc.equipment_sets) if(set.id==id)return &set;
    return nullptr;
}

inline bool SetOwns(const Document& doc,const Loadout& loadout,const std::string& kind) {
    const auto* set=FindEquipmentSet(doc,loadout.equipment_set_id);
    return set&&set->refs.count(kind);
}
// Expand only at projection/edit boundaries; never persist this map.
inline std::map<std::string,std::string> EffectiveRefs(const Document& doc,const Loadout& loadout) {
    auto refs=loadout.refs;
    if(const auto* set=FindEquipmentSet(doc,loadout.equipment_set_id))
        refs.insert(set->refs.begin(),set->refs.end());
    return refs;
}
inline std::vector<std::string> EffectiveComponentUsers(const Document& doc,const std::string& kind,const std::string& id) {
    std::vector<std::string> users;
    for(const auto& l:doc.loadouts) {
        const auto refs=EffectiveRefs(doc,l);auto ref=refs.find(kind);
        if(ref!=refs.end()&&ref->second==id)users.push_back(l.id);
    }
    return users;
}
inline std::vector<std::string> EquipmentSetUsers(const Document& doc,const std::string& id) {
    std::vector<std::string> users;
    for(const auto& l:doc.loadouts)if(l.equipment_set_id==id)users.push_back(l.id);
    return users;
}
inline const Component* Find(const Document& doc, const std::string& kind,
                              const std::string& id) {
    auto it = doc.components.find(kind);
    if (it == doc.components.end()) return nullptr;
    for (const auto& item : it->second) if (item.id == id) return &item;
    return nullptr;
}
inline Component* Find(Document& doc, const std::string& kind,
                       const std::string& id) {
    auto it = doc.components.find(kind);
    if (it == doc.components.end()) return nullptr;
    for (auto& item : it->second) if (item.id == id) return &item;
    return nullptr;
}
inline Loadout* FindLoadout(Document& doc, const std::string& id) {
    for (auto& item : doc.loadouts) if (item.id == id) return &item;
    return nullptr;
}
inline const Loadout* FindLoadout(const Document& doc, const std::string& id) {
    for (const auto& loadout : doc.loadouts) if (loadout.id == id) return &loadout;
    return nullptr;
}


// Explicit record duplication preserves the native graph rather than projecting
// through the portable format (which intentionally omits some references).
inline bool DuplicateLoadout(Document& doc,const std::string& sourceId,const std::string& newId,
                             const std::string& name,int64_t created,std::string& error) {
    if(newId.empty()||name.find_first_not_of(" \t\r\n")==std::string::npos||FindLoadout(doc,newId))
        return Fail(error,"Invalid duplicate Loadout identity or name.");
    auto it=std::find_if(doc.loadouts.begin(),doc.loadouts.end(),[&](const auto& l){return l.id==sourceId;});
    if(it==doc.loadouts.end())return Fail(error,"Source Loadout no longer exists.");
    auto copy=*it;
    copy.id=newId;copy.metadata["id"]=newId;copy.metadata["name"]=name;copy.metadata["created"]=created;
    doc.loadouts.insert(it+1,std::move(copy));
    return true;
}
inline bool RenameLoadout(Document& doc,const std::string& id,const std::string& name,std::string& error){
    auto* l=FindLoadout(doc,id);
    if(!l||name.find_first_not_of(" \t\r\n")==std::string::npos)return Fail(error,"Invalid Loadout or name.");
    l->metadata["name"]=name;return true;
}
// IDs and displayed names are the reviewed detachment consequences.
inline std::map<std::string,std::string> FashionUsers(const Document& doc,const std::string& id){
    std::map<std::string,std::string> result;
    if(!id.empty())for(const auto& l:doc.loadouts)
        if(l.fashion_id==id)result.emplace(l.id,l.metadata.value("name",l.id));
    return result;
}
// Skills profession is native component identity, not another flat build field.
inline std::string StoredSkillsProfession(const Json& data) {
    if(!data.is_object())return {};
    const auto it=data.find("profession");
    if(it==data.end()||!it->is_string())return {};
    const auto p=it->get<std::string>();
    return ProfessionMetadata::Code(p)?p:std::string{};
}
inline bool ValidSkillsProfession(const Json& data) {
    return !data.contains("profession")||!StoredSkillsProfession(data).empty();
}
// Absent means unknown; zero is an explicitly qualified core build.
inline std::optional<uint32_t> StoredSkillsElite(const Json& data){
    if(!data.is_object())return std::nullopt;
    const auto it=data.find("skills_elite_id");
    if(it==data.end()||!it->is_number_integer()||*it<0||*it>UINT32_MAX)return std::nullopt;
    return it->get<uint32_t>();
}
inline bool SkillOwnershipField(const std::string& key){
    return key=="profession"||key=="skills_elite_id";
}
inline bool ValidSkillsIdentity(const Json& data){
    return ValidSkillsProfession(data)&&(!data.contains("skills_elite_id")||
        (StoredSkillsElite(data).has_value()&&!StoredSkillsProfession(data).empty()));
}
struct SkillProfessionEvidence {
    std::string profession;
    bool conflict=false, incomplete=false;
};
inline SkillProfessionEvidence SkillsOwnerEvidence(const Document& doc,const std::string& id) {
    SkillProfessionEvidence result;
    const auto* part=Find(doc,"skills",id);
    if(!part)return result;
    result.profession=StoredSkillsProfession(part->data);
    if(!ValidSkillsProfession(part->data))result.conflict=true;
    for(const auto& l:doc.loadouts){
        const auto ref=l.refs.find("skills");
        if(ref==l.refs.end()||ref->second!=id)continue;
        const auto base=l.refs.find("base_build");
        const auto* build=base==l.refs.end()?nullptr:Find(doc,"base_build",base->second);
        const auto p=build?build->data.value("profession",std::string()):std::string{};
        if(!ProfessionMetadata::Code(p)){result.incomplete=true;continue;}
        if(!result.profession.empty()&&result.profession!=p)result.conflict=true;
        else result.profession=p;
    }
    if(result.conflict||result.incomplete)result.profession.clear();
    return result;
}
inline std::string VerifiedSkillsProfession(const Document& doc,const std::string& id) {
    return SkillsOwnerEvidence(doc,id).profession;
}
using SkillProfessionLookup=std::function<std::optional<std::vector<std::string>>(uint32_t)>;
inline SkillProfessionEvidence InferSkillsProfession(const Json& data,const SkillProfessionLookup& lookup,
    const std::string& expected={}) {
    SkillProfessionEvidence result;
    std::set<std::string> candidates;
    if(ProfessionMetadata::Code(expected))candidates.insert(expected);
    else candidates.insert(ProfessionMetadata::Names().begin(),ProfessionMetadata::Names().end());
    bool qualified=!expected.empty()&&ProfessionMetadata::Code(expected);
    std::set<uint32_t> ids;
    for(const char* key:{"skills","aquatic_skills"}){
        const auto bar=data.find(key);
        if(bar==data.end())continue;
        for(const auto& slot:SkillEdit::JsonDisplayBar(*bar))if(slot.id)ids.insert(slot.id);
    }
    for(auto id:ids){
        const auto professions=lookup?lookup(id):std::nullopt;
        if(!professions){result.incomplete=true;continue;}
        if(professions->empty())continue; // racial skills are not profession evidence
        qualified=true;
        for(auto it=candidates.begin();it!=candidates.end();){
            if(std::find(professions->begin(),professions->end(),*it)==professions->end())it=candidates.erase(it);
            else ++it;
        }
    }
    result.conflict=qualified&&candidates.empty();
    // An independently verified owner is sufficient despite missing metadata;
    // metadata-only recovery requires complete positive recorded skill evidence.
    if(qualified&&candidates.size()==1&&(!result.incomplete||!expected.empty()))
        result.profession=*candidates.begin();
    return result;
}
inline bool RepairSkillsProfessions(Document& doc,const SkillProfessionLookup& lookup) {
    bool changed=false;
    auto group=doc.components.find("skills");
    if(group==doc.components.end())return false;
    for(auto& part:group->second){
        if(part.data.contains("profession"))continue;
        const auto owner=SkillsOwnerEvidence(doc,part.id);
        if(owner.conflict||owner.incomplete)continue;
        const auto inferred=InferSkillsProfession(part.data,lookup,owner.profession);
        if(!inferred.conflict&&!inferred.profession.empty()&&inferred.profession!="Revenant"){
            part.data["profession"]=inferred.profession;changed=true;
        }
    }
    return changed;
}
inline Json SkillSelectionPayload(Json data) {
    data.erase("profession");data.erase("skills_elite_id");return data;
}
inline bool PreserveSkillsProfession(const Json& prior,Json& draft,std::string& error) {
    const auto known=StoredSkillsProfession(prior);
    if(!ValidSkillsIdentity(draft))return Fail(error,"Invalid Skills identity.");
    const auto elite=StoredSkillsElite(prior);
    if(elite){
        if(draft.contains("skills_elite_id")&&StoredSkillsElite(draft)!=elite)
            return Fail(error,"Cannot change the specialization of a saved Skills component.");
        draft["skills_elite_id"]=*elite;
    }
    if(!known.empty()){
        if(draft.contains("profession")&&StoredSkillsProfession(draft)!=known)
            return Fail(error,"Cannot change the profession of a saved Skills component.");
        draft["profession"]=known;
    }
    return true;
}
// External imports require an explicit canonical profession, not a complete
// build or available public metadata. Do not apply this policy to live capture
// or to reading existing native records.
inline bool ValidateImportedProfession(const std::string& profession,std::string& error) {
    return ProfessionMetadata::Code(profession)!=0 ||
        Fail(error,"Imported Base Build requires a recognized profession.");
}
inline bool ValidateImportedBaseProfession(const Json& data,std::string& error) {
    if(!data.is_object()||!data.contains("profession")||!data.at("profession").is_string())
        return Fail(error,"Imported Base Build requires a recognized profession.");
    return ValidateImportedProfession(data.at("profession").get_ref<const std::string&>(),error);
}
inline bool ValidateImportedBaseProfessions(const Document& doc,std::string& error) {
    const auto group=doc.components.find("base_build");
    if(group!=doc.components.end())for(const auto& part:group->second)
        if(!ValidateImportedBaseProfession(part.data,error))return false;
    return true;
}

inline bool Validate(const Document& doc, std::string& error) {
    error.clear();
    for (const auto& [kind, list] : doc.components) {
        if (!IsKind(kind)) return Fail(error, "Unknown component kind: " + kind);
        std::set<std::string> ids;
        for (const auto& item : list) {
            if (item.id.empty() || !ids.insert(item.id).second ||
                !item.data.is_object() || !ValidNameOrigin(item.nameOrigin))
                return Fail(error, "Invalid or duplicate component: " + kind);
            if(kind=="skills"&&(!ValidSkillsIdentity(item.data)||StoredSkillsProfession(item.data)=="Revenant"))return Fail(error,"Invalid Skills identity; Revenant uses Stances.");
            if(kind!="skills"&&item.data.contains("skills_elite_id"))return Fail(error,"Skills identity belongs to another component.");
            if((item.data.contains("rev_stance_archive")||item.data.contains("rev_unresolved")||SkillEdit::HasManualSecondStance(item.data))&&
               (kind!="legends"||!SkillEdit::ValidStanceArchive(item.data)))return Fail(error,"Invalid contextual Stances evidence.");
        }
    }
    std::set<std::string> loadoutIds;
    for (const auto& item : doc.loadouts) {
        if (item.id.empty() || !loadoutIds.insert(item.id).second ||
            !item.metadata.is_object())
            return Fail(error, "Invalid or duplicate Loadout ID.");
        if (!item.metadata.contains("id") ||
            !item.metadata.at("id").is_string() ||
            item.metadata.at("id").get<std::string>() != item.id)
            return Fail(error, "Loadout metadata ID mismatch.");
        if(item.metadata.contains("source_identity")){
            const auto provenance=CharacterIdentity::DecodeProvenance(item.metadata.at("source_identity"));
            if(!provenance||!item.metadata.contains("source_character")||
               !item.metadata.at("source_character").is_string()||
               provenance->name!=item.metadata.at("source_character").get<std::string>())
                return Fail(error,"Invalid Loadout source identity.");
        }
        if(!item.equipment_set_id.empty()&&!FindEquipmentSet(doc,item.equipment_set_id))
            return Fail(error,"Unknown linked equipment set.");
        for (const auto& [kind, id] : item.refs) {
            if(SetOwns(doc,item,kind))
                return Fail(error,"Loadout and equipment set cannot both own a category.");
            if (!IsKind(kind) || id.empty() || !Find(doc, kind, id))
                return Fail(error, "Unresolved Loadout component: " + kind);
        }
        if (!item.refs.count("base_build"))
            return Fail(error, "Loadout lacks a Base Build.");
        const auto* base=Find(doc,"base_build",item.refs.at("base_build"));
        const auto profession=base?base->data.value("profession",std::string()):std::string();
        if(profession=="Revenant"){
            if(!item.refs.count("legends")||item.refs.count("skills"))
                return Fail(error,"Revenant Loadout requires Stances and must not reference ordinary Skills.");
        }else{
            if(!item.refs.count("skills"))return Fail(error,"Loadout lacks Skills.");
            const auto* skills=Find(doc,"skills",item.refs.at("skills"));
            const auto declared=skills?StoredSkillsProfession(skills->data):std::string{};
            if(!declared.empty()&&!profession.empty()&&declared!=profession)
                return Fail(error,"Skills component belongs to another profession.");
        }
        for(const auto& [kind,id]:item.refs)
            if(!KindApplies(kind,profession))return Fail(error,"Companion component belongs to another profession: "+kind);
    }
    std::set<std::string> setIds;
    for(const auto& set:doc.equipment_sets) {
        if(set.id.empty()||set.name.empty()||!setIds.insert(set.id).second||set.refs.empty())
            return Fail(error,"Invalid equipment set.");
        for(const auto& [kind,id]:set.refs)
            if(!IsEquipmentKind(kind)||!Find(doc,kind,id))
                return Fail(error,"Unresolved equipment set component: "+kind);
    }
    return true;
}

// Derive the mode from exact typed stored data without changing old payloads.
struct InfusionPresence { bool totals=false, slots=false; };
inline InfusionPresence InfusionPayloadPresence(const Json& data) {
    InfusionPresence flags;
    if(!data.is_object())return flags;
    const auto summary=data.find("infusion_summary_present");
    flags.totals=summary!=data.end()&&(!summary->is_boolean()||*summary==true);
    const auto aggregate=data.find("infusion_totals");
    if(aggregate!=data.end()&&(!aggregate->is_array()||!aggregate->empty()))flags.totals=true;
    const auto gear=data.find("gear");
    if(gear!=data.end()&&gear->is_object())for(auto slot=gear->begin();slot!=gear->end();++slot){
        if(!InfusionSlotEligible(slot.key())||!slot->is_object())continue;
        const auto snapshot=slot->find("infusion_snapshot");
        if(snapshot!=slot->end()&&(!snapshot->is_boolean()||*snapshot==true))flags.slots=true;
        const auto legacy=slot->find("infusion");
        if(legacy!=slot->end()&&(!legacy->is_string()||*legacy!=""))flags.slots=true;
        const auto ids=slot->find("infusion_ids");
        if(ids!=slot->end()&&(!ids->is_array()||std::any_of(ids->begin(),ids->end(),[](const auto& v){return !v.is_number_integer()||v!=0;})))flags.slots=true;
        const auto attrs=slot->find("infusion_attributes");
        if(attrs!=slot->end()&&(!attrs->is_array()||std::any_of(attrs->begin(),attrs->end(),[](const auto& v){return !v.is_string()||v!="";})))flags.slots=true;
    }
    return flags;
}
inline InfusionMode InfusionPayloadMode(const Json& data) {
    const auto flags=InfusionPayloadPresence(data);return ResolveInfusionMode(flags.totals,flags.slots);
}
inline InfusionMode InfusionReferenceMode(const Document& doc,const std::map<std::string,std::string>& refs) {
    InfusionPresence flags;
    for(const auto& [kind,id]:refs){
        if(kind!="infusions"&&kind!="aquatic")continue;
        const auto* part=Find(doc,kind,id);if(!part)continue;
        const auto partFlags=InfusionPayloadPresence(part->data);
        flags.totals|=partFlags.totals;flags.slots|=partFlags.slots;
    }
    return ResolveInfusionMode(flags.totals,flags.slots);
}
// New conflicts caused by shared edits/references are prohibited. Existing
// legacy mixed records may still be read, renamed, imported, or duplicated;
// their data is never discarded just to satisfy a new invariant.
inline bool ValidateNoNewInfusionConflicts(const Document& before,const Document& after,std::string& error) {
    for(const auto& l:after.loadouts){
        const auto* old=FindLoadout(before,l.id);
        if(old&&InfusionReferenceMode(before,EffectiveRefs(before,*old))!=InfusionMode::Conflict&&
            InfusionReferenceMode(after,EffectiveRefs(after,l))==InfusionMode::Conflict)
            return Fail(error,"Loadout '"+l.metadata.value("name",l.id)+"' would mix aggregate and slot infusions. Resolve together in Loadout Edit.");
    }
    for(const auto& set:after.equipment_sets){
        const auto* old=FindEquipmentSet(before,set.id);
        if(old&&InfusionReferenceMode(before,old->refs)!=InfusionMode::Conflict&&
            InfusionReferenceMode(after,set.refs)==InfusionMode::Conflict)
            return Fail(error,"Equipment Set '"+set.name+"' would mix aggregate and slot infusions. Choose compatible Infusions and Aquatic components.");
    }
    return true;
}

// Cache-independent edit admission. The adapter supplies positive cached
// eligibility; no lookup occurs for unchanged historical selections.
using SkillEliteContextLookup=std::function<std::optional<uint32_t>(const std::string&,const std::array<uint32_t,3>&)>;
using SkillEliteRequirementLookup=std::function<std::optional<uint32_t>(const std::string&,uint32_t)>;
inline std::optional<uint32_t> BaseElite(const Json& base,const SkillEliteContextLookup& lookup){
    return lookup?lookup(base.value("profession",std::string()),SkillEdit::ContextSpecializations(base)):std::nullopt;
}
// Current recorded capture/reuse must not certify merely matching flat
// bars. For Revenant, compare exact ordered wire contexts in environments
// with positive typed or raw palette evidence; an absent bar is irrelevant.
inline bool RecordedRevenantContextsMatch(const Json& skills,const Json& aBase,const Json& aLegends,
    const Json& bBase,const Json& bLegends){
    const auto a=SkillEdit::JsonCompanionSlots(aLegends,255);
    const auto b=SkillEdit::JsonCompanionSlots(bLegends,255);
    const auto active=SkillEdit::ReadPaletteEvidence(skills);
    const auto inactive=SkillEdit::ReadInactivePalettes(skills);
    const auto aThird=SkillEdit::ThirdSpecialization(aBase),bThird=SkillEdit::ThirdSpecialization(bBase);
    if(skills.contains("rev_stance_archive")||skills.contains("rev_unresolved"))
        if(!aThird||aThird!=bThird||aLegends!=bLegends)return false;
    if(!SkillEdit::RecordedPaletteContextIssues(skills,aLegends,aThird).empty()||
       !SkillEdit::RecordedPaletteContextIssues(skills,bLegends,bThird).empty())return false;
    for(size_t env=0;env<2;++env){
        const auto bar=SkillEdit::JsonDisplayBar(skills.value(env?"aquatic_skills":"skills",Json::object()));
        bool positive=std::any_of(bar.begin(),bar.end(),[](const auto& slot){return slot.id!=0;});
        if(active)for(size_t i=0;i<5;++i)positive=positive||(*active)[env*5+i][0]!=0;
        positive=positive||(inactive&&HasInactivePaletteGroup(*inactive,env));
        if(skills.contains(SkillEdit::StanceBarKey(env,1))){
            const auto typed=SkillEdit::ManualSecondStanceContext(skills.at(SkillEdit::StanceBarKey(env,1)));
            if(!typed||*typed!=LegendPaletteContext{a.values[env*2],a.values[env*2+1],aThird}||
               *typed!=LegendPaletteContext{b.values[env*2],b.values[env*2+1],bThird})return false;
            positive=true;
        }
        if(!positive)continue;
        const LegendPaletteContext left={a.values[env*2],a.values[env*2+1],aThird};
        const LegendPaletteContext right={b.values[env*2],b.values[env*2+1],bThird};
        if(!KnownLegendPaletteContext(left)||!KnownLegendPaletteContext(right)||left!=right)return false;
    }
    return true;
}
inline const Component* DirectComponent(const Document& doc,const Loadout& owner,const std::string& kind){
    const auto ref=owner.refs.find(kind);
    return ref==owner.refs.end()?nullptr:Find(doc,kind,ref->second);
}
inline Json RecordedLegendCodes(const Document& doc,const Loadout& owner){
    const auto* legends=DirectComponent(doc,owner,"legends");
    return legends?legends->data.value("legend_codes",Json::array()):Json::array();
}
// A current-format merge has no metadata adapter. It can still avoid
// combining distinct recorded Revenant owner contexts without changing
// either imported payload or repairing historical records.
inline bool RecordedRevenantOwnerGraphsMatch(const Document& left,const Document& right,
    const Component& a,const Component& b){
    bool compared=false;
    for(const auto& l:left.loadouts){
        if(DirectComponent(left,l,"legends")!=&a)continue;
        const auto* lBase=DirectComponent(left,l,"base_build");
        if(!lBase)return false;
        for(const auto& r:right.loadouts){
            if(DirectComponent(right,r,"legends")!=&b)continue;
            const auto* rBase=DirectComponent(right,r,"base_build");
            if(!rBase||!RecordedRevenantContextsMatch(a.data,lBase->data,RecordedLegendCodes(left,l),
                rBase->data,RecordedLegendCodes(right,r)))return false;
            compared=true;
        }
    }
    return compared;
}
inline bool HasRecordedStanceSkills(const Json& data){
    for(const auto* key:{"skills","aquatic_skills","rev_second_skills","rev_second_aquatic_skills"}){
        const auto bar=SkillEdit::JsonDisplayBar(data.value(key,Json::object()));
        if(std::any_of(bar.begin(),bar.end(),[](const auto& slot){return slot.id!=0;}))return true;
    }
    const auto active=SkillEdit::ReadPaletteEvidence(data);
    if(active&&std::any_of(active->begin(),active->end(),[](const auto& row){return row[0]!=0;}))return true;
    const auto inactive=SkillEdit::ReadInactivePalettes(data);
    return inactive&&(HasInactivePaletteGroup(*inactive,0)||HasInactivePaletteGroup(*inactive,1));
}
inline bool HasContextualStanceConfiguration(const Json& data){
    return HasRecordedStanceSkills(data)||data.contains("rev_stance_archive")||data.contains("rev_unresolved");
}
inline bool CurrentStancesReuseAllowed(const Document& doc,const Component& candidate,const Json& base){
    if(base.value("profession",std::string())!="Revenant")return false;
    if(!HasContextualStanceConfiguration(candidate.data))return true;
    const auto legends=candidate.data.value("legend_codes",Json::array());
    if(!RecordedRevenantContextsMatch(candidate.data,base,legends,base,legends))return false;
    bool owned=false;
    for(const auto& owner:doc.loadouts){
        if(DirectComponent(doc,owner,"legends")!=&candidate)continue;
        owned=true;
        const auto* ownerBase=DirectComponent(doc,owner,"base_build");
        if(!ownerBase||!RecordedRevenantContextsMatch(candidate.data,base,legends,ownerBase->data,legends))return false;
    }
    return owned;
}
inline bool CurrentSkillsReuseAllowed(const Document& doc,const Component& candidate,const Json& base,
    const Json&,const SkillEliteContextLookup& context){
    const auto profession=base.value("profession",std::string());
    const auto elite=BaseElite(base,context);
    if(profession=="Revenant"||!elite||StoredSkillsElite(candidate.data)!=elite||StoredSkillsProfession(candidate.data)!=profession||
        VerifiedSkillsProfession(doc,candidate.id)!=profession)return false;
    for(const auto& owner:doc.loadouts){
        if(DirectComponent(doc,owner,"skills")!=&candidate)continue;
        const auto* ownerBase=DirectComponent(doc,owner,"base_build");
        if(!ownerBase||BaseElite(ownerBase->data,context)!=elite)return false;
    }
    return true;
}
inline void QualifySkillsFromBase(Json& skills,const Json& base,const SkillEliteContextLookup& lookup){
    if(!StoredSkillsElite(skills)&&!StoredSkillsProfession(skills).empty())
        if(const auto elite=BaseElite(base,lookup))skills["skills_elite_id"]=*elite;
}
// Consistent owners establish even core-only bars. Unused bars require
// complete metadata and a positive elite-only skill; core skills alone
// cannot distinguish core from elite ownership.
inline bool RepairSkillsSpecializations(Document& doc,const SkillEliteContextLookup& context,
    const SkillEliteRequirementLookup& requirement){
    bool changed=false;
    auto group=doc.components.find("skills");
    if(group==doc.components.end())return false;
    for(auto& part:group->second){
        if(part.data.contains("skills_elite_id"))continue;
        const auto profession=StoredSkillsProfession(part.data);
        if(profession.empty())continue;
        bool owned=false,conflict=false,incomplete=false;
        std::optional<uint32_t> ownerElite,exclusive;
        for(const auto& l:doc.loadouts){
            const auto ref=l.refs.find("skills");
            if(ref==l.refs.end()||ref->second!=part.id)continue;
            owned=true;
            const auto b=l.refs.find("base_build");
            const auto* base=b==l.refs.end()?nullptr:Find(doc,"base_build",b->second);
            const auto elite=base?BaseElite(base->data,context):std::nullopt;
            if(!elite||base->data.value("profession",std::string())!=profession){conflict=true;break;}
            if(ownerElite&&*ownerElite!=*elite){conflict=true;break;}
            ownerElite=elite;
        }
        if(conflict)continue;
        for(const char* key:{"skills","aquatic_skills"}){
            const auto bar=part.data.find(key);
            if(bar==part.data.end())continue;
            for(const auto& slot:SkillEdit::JsonDisplayBar(*bar)){
                if(!slot.id)continue;
                const auto required=requirement?requirement(profession,slot.id):std::nullopt;
                if(!required){incomplete=true;continue;}
                if(*required){
                    if(exclusive&&*exclusive!=*required)conflict=true;
                    exclusive=required;
                }
            }
        }
        if(conflict||(ownerElite&&exclusive&&*ownerElite!=*exclusive))continue;
        const auto resolved=owned?ownerElite:(!incomplete?exclusive:std::nullopt);
        if(resolved){part.data["skills_elite_id"]=*resolved;changed=true;}
    }
    return changed;
}
// Compare the final ownership graph. Same-bar reference replacements still
// require qualified ownership; unchanged old anomalies remain inspectable.
inline bool ValidateEditedSkillsOwnership(const Document& before,const Document& after,
    const SkillEliteContextLookup& context,std::string& error){
    for(const auto& l:after.loadouts){
        const auto* old=FindLoadout(before,l.id);
        if(!old)continue; // imported/captured evidence has independent admission
        const auto* base=Find(after,"base_build",l.refs.at("base_build"));
        const auto* part=DirectComponent(after,l,"skills");
        const auto* oldBase=Find(before,"base_build",old->refs.at("base_build"));
        const auto* oldPart=DirectComponent(before,*old,"skills");
        if(!base||!part||!oldBase||!oldPart)continue;
        const auto elite=BaseElite(base->data,context);
        const auto oldElite=BaseElite(oldBase->data,context);
        const auto declared=StoredSkillsElite(part->data);
        const bool changed=part->id!=oldPart->id||base->id!=oldBase->id||declared!=StoredSkillsElite(oldPart->data)||
            elite!=oldElite||((!elite||!oldElite)&&
            SkillEdit::ContextSpecializations(base->data)!=SkillEdit::ContextSpecializations(oldBase->data));
        if(changed&&(!declared||!elite||*declared!=*elite))
            return Fail(error,"Loadout '"+l.metadata.value("name",l.id)+"' requires Skills owned by its verified specialization. Choose a compatible Skills component.");
    }
    return true;
}
using OrdinarySkillAdmission=std::function<SkillEdit::ContextVerdict(const std::string&,const char*,std::optional<uint32_t>,bool,uint32_t)>;
inline bool ValidateOrdinarySkillTransition(const Json& before,const Json& after,
    const std::string& profession,std::optional<uint32_t> elite,bool requalify,
    const OrdinarySkillAdmission& allowed,std::string& error,const Json* sourceEvidence=nullptr){
    if(profession=="Revenant")return true; // separate contextual palette policy
    for(bool aquatic:{false,true}){
        const char* key=aquatic?"aquatic_skills":"skills";
        const auto old=SkillEdit::JsonDisplayBar(before.value(key,Json::object()));
        const auto next=SkillEdit::JsonDisplayBar(after.value(key,Json::object()));
        const auto recorded=sourceEvidence?SkillEdit::JsonDisplayBar(sourceEvidence->value(key,Json::object())):
            std::array<SkillEdit::DisplaySlot,5>{};
        for(size_t i=0;i<next.size();++i){
            const auto id=next[i].id;
            if(!id||(!requalify&&id==old[i].id))continue;
            const auto verdict=allowed?allowed(profession,SkillEdit::SlotRole(i),elite,aquatic,id):SkillEdit::ContextVerdict::Unknown;
            // An unchanged physical slot is recorded evidence, not a new choice.
            if(verdict==SkillEdit::ContextVerdict::Unknown&&(id==old[i].id||id==recorded[i].id))continue;
            if(verdict!=SkillEdit::ContextVerdict::Compatible)
                return Fail(error,std::string(aquatic?"Aquatic ":"Terrestrial ")+SkillEdit::SlotLabel(i)+
                    " is incompatible or eligibility is unverified.");
        }
    }
    return true;
}
// Validate the final graph, not intermediate reference selections. A private
// Base Build/Skills replacement may be staged together. Every existing owner
// is checked, including other Loadouts affected by a shared payload edit.
// Exact unchanged evidence (including old anomalies) survives unrelated saves.
inline bool ValidateEditedOrdinarySkills(const Document& before,const Document& after,
    const SkillEliteContextLookup& context,const OrdinarySkillAdmission& allowed,std::string& error,
    const Json* sourceEvidence=nullptr){
    auto baseOf=[](const Document& d,const Loadout& l)->const Component*{
        const auto ref=l.refs.find("base_build");
        return ref==l.refs.end()?nullptr:Find(d,"base_build",ref->second);
    };
    auto skillsOf=[](const Document& d,const Loadout& l)->const Component*{
        const auto ref=l.refs.find("skills");
        return ref==l.refs.end()?nullptr:Find(d,"skills",ref->second);
    };
    std::set<std::string> used;
    for(const auto& l:after.loadouts){
        const auto* part=skillsOf(after,l);
        const auto* base=baseOf(after,l);
        if(!part||!base)continue;
        used.insert(part->id);
        const auto* prior=FindLoadout(before,l.id);
        if(!prior)continue; // capture/import has its own recorded-evidence path
        const auto* oldPart=skillsOf(before,*prior);
        const auto* oldBase=baseOf(before,*prior);
        if(!oldPart||!oldBase)continue;
        const auto profession=base->data.value("profession",std::string());
        const auto oldProfession=oldBase->data.value("profession",std::string());
        if(profession=="Revenant")continue;
        const auto ids=SkillEdit::ContextSpecializations(base->data);
        const auto oldIds=SkillEdit::ContextSpecializations(oldBase->data);
        const auto elite=context?context(profession,ids):std::nullopt;
        const auto oldElite=context?context(oldProfession,oldIds):std::nullopt;
        const bool contextChanged=base->id!=oldBase->id||profession!=oldProfession||elite!=oldElite||
            ((!elite||!oldElite)&&ids!=oldIds);
        const bool reassigned=part->id!=oldPart->id&&
            SkillSelectionPayload(part->data)!=SkillSelectionPayload(oldPart->data);
        if(!contextChanged&&!reassigned&&part->data==oldPart->data)continue;
        // Only the private source draft's exact physical slots may retain
        // unknown newly recorded IDs. Other effective owners are not exempt.
        const Json* recorded=nullptr;
        if(sourceEvidence&&sourceEvidence->value("id",std::string())==l.id&&
            sourceEvidence->value("profession",std::string())==profession&&
            SkillEdit::ContextSpecializations(*sourceEvidence)==ids)
            recorded=sourceEvidence;
        if(!ValidateOrdinarySkillTransition(oldPart->data,part->data,profession,elite,
                contextChanged||reassigned,allowed,error,recorded))
            return Fail(error,"Loadout '"+l.metadata.value("name",l.id)+"': "+error);
    }
    // An unused Skills component has no verified elite context until the
    // explicit specialization-ownership field is introduced. Core choices
    // are allowed; existing recorded elite skills remain inspectable.
    const auto group=after.components.find("skills");
    if(group!=after.components.end())for(const auto& part:group->second){
        if(used.count(part.id))continue;
        const auto* prior=Find(before,"skills",part.id);
        if(prior&&prior->data==part.data)continue;
        const auto profession=StoredSkillsProfession(part.data);
        if(!ValidateOrdinarySkillTransition(prior?prior->data:Json::object(),part.data,
                profession,StoredSkillsElite(part.data),prior&&StoredSkillsElite(prior->data)!=StoredSkillsElite(part.data),allowed,error))
            return Fail(error,"Skills '"+part.name+"': "+error);
    }
    return true;
}

// Manual Revenant transactions may retain/copy recorded Skills but cannot
// synthesize arbitrary selections or wire palette evidence.
using LegendCanonical=std::function<uint32_t(uint32_t)>;
using LegendEliteContextLookup=std::function<SkillEdit::EliteContext(const std::array<uint32_t,3>&)>;
inline bool ValidateEditedRevenantContext(const Document& before,const Document& after,
    const LegendEliteContextLookup& context,const LegendCanonical& canonical,std::string& error,
    const SkillEdit::StanceUtilityResolver& resolve={},const SkillEdit::StanceUtilityReverse& reverse={}){
    // Manual changes may preserve existing records or permute a positively
    // qualified utility group. Other membership/variant edits remain barred.
    std::map<std::string,std::vector<LegendPaletteContext>> reordered;
    const auto recorded=[](const Json& data){
        Json result=Json::object();
        for(const auto* field:{"skills","aquatic_skills","rev_second_skills","rev_second_aquatic_skills","inactive_rev_skills","rev_inactive_context","rev_active_palettes","rev_stance_archive","rev_unresolved"})
            if(data.contains(field))result[field]=data.at(field);
        return result;
    };
    const auto permutationPayload=[&](const Json& data){
        auto result=recorded(data);
        if(data.contains("legend_codes"))result["legend_codes"]=data.at("legend_codes");
        return result;
    };
    // Without original palette context, only a unanimous verified source
    // owner establishes the specialization of the captured configuration.
    const auto ownerThird=[&](const Document& graph,const std::string& id)->std::optional<uint32_t>{
        std::optional<uint32_t> third;
        for(const auto& owner:graph.loadouts){
            const auto* stance=DirectComponent(graph,owner,"legends");
            if(!stance||stance->id!=id)continue;
            const auto* base=DirectComponent(graph,owner,"base_build");
            if(!base||base->data.value("profession",std::string())!="Revenant")return std::nullopt;
            const auto specs=SkillEdit::ContextSpecializations(base->data);
            if(!context||!context(specs)||!specs[2]||(third&&*third!=specs[2]))return std::nullopt;
            third=specs[2];
        }
        return third;
    };
    const auto sourceThird=[&](const std::string& id){return ownerThird(before,id);};
    std::set<std::string> transitioned;
    const auto transitionMatches=[&](const Component& prior,const Component& part){
        const auto oldThird=sourceThird(prior.id),newThird=ownerThird(after,part.id);
        if(!newThird||(!oldThird&&HasContextualStanceConfiguration(prior.data)))return false;
        for(const auto& owner:after.loadouts){
            if(DirectComponent(after,owner,"legends")!=&part)continue;
            const auto* oldOwner=FindLoadout(before,owner.id);
            if(oldOwner&&DirectComponent(before,*oldOwner,"legends")!=&prior)return false;
        }
        const auto source=permutationPayload(prior.data);
        auto expected=source;
        const auto pairs=part.data.value("legend_codes",Json::array());
        const auto edited=permutationPayload(part.data);
        if(expected==edited&&oldThird==newThird)return false;
        const bool contextChanged=expected.value("legend_codes",Json::array())!=pairs||oldThird!=newThird;
        if(contextChanged){
            if(oldThird){
                if(!SkillEdit::TransitionStanceContext(expected,pairs,*oldThird,*newThird))return false;
            }else expected["legend_codes"]=pairs;
        }
        const auto archiveElite=[&](uint32_t third)->SkillEdit::EliteContext{
            SkillEdit::EliteContext agreed;
            if(!context||!third)return std::nullopt;
            for(const auto& owner:after.loadouts){
                if(DirectComponent(after,owner,"legends")!=&part)continue;
                const auto* base=DirectComponent(after,owner,"base_build");
                if(!base)return std::nullopt;
                auto specs=SkillEdit::ContextSpecializations(base->data);specs[2]=third;
                auto qualified=context(specs);
                if(!qualified){
                    const auto* oldOwner=FindLoadout(before,owner.id);
                    const auto* oldBase=oldOwner?DirectComponent(before,*oldOwner,"base_build"):nullptr;
                    if(oldBase){specs=SkillEdit::ContextSpecializations(oldBase->data);specs[2]=third;qualified=context(specs);}
                }
                if(!qualified||(agreed&&*agreed!=*qualified))return std::nullopt;
                agreed=qualified;
            }
            return agreed;
        };
        if(expected!=edited&&!SkillEdit::ReplayStanceDraftTransitions(expected,source,edited,resolve,canonical,reverse,
            oldThird.value_or(0),*newThird,contextChanged,archiveElite))return false;
        transitioned.insert(part.id);return true;
    };
    const auto group=after.components.find("legends");
    if(group!=after.components.end())for(const auto& part:group->second){
        const auto payload=recorded(part.data);
        const auto* prior=Find(before,"legends",part.id);
        if(prior){
            if(recorded(prior->data)!=payload&&!transitionMatches(*prior,part)&&
                !SkillEdit::RecordedStanceUtilityPermutation(permutationPayload(prior->data),permutationPayload(part.data),
                    resolve,canonical,reordered[part.id],reverse,sourceThird(prior->id)))
                return Fail(error,"Recorded Stances allow only verified utility permutations; other skill configuration edits are not qualified.");
            continue;
        }
        if(payload.empty()||(!HasRecordedStanceSkills(part.data)&&!part.data.contains("rev_stance_archive")&&!part.data.contains("rev_unresolved")))continue;
        const auto old=before.components.find("legends");
        if(old==before.components.end()||std::none_of(old->second.begin(),old->second.end(),[&](const auto& candidate){
            if(recorded(candidate.data)==payload&&candidate.data.value("legend_codes",Json::array())==part.data.value("legend_codes",Json::array()))return true;
            if(transitionMatches(candidate,part))return true;
            std::vector<LegendPaletteContext> qualified;
            if(!SkillEdit::RecordedStanceUtilityPermutation(permutationPayload(candidate.data),permutationPayload(part.data),resolve,canonical,qualified,reverse,sourceThird(candidate.id)))return false;
            reordered[part.id]=std::move(qualified);return true;
        }))return Fail(error,"Cannot create arbitrary stance skill or palette evidence.");
    }
    auto projection=[](const Component* part){
        return part?SkillEdit::JsonCompanionSlots(part->data.value("legend_codes",Json::array()),255):SkillEdit::CompanionProjection{};
    };
    auto findRef=[](const Document& doc,const Loadout& l,const char* kind)->const Component*{
        const auto ref=l.refs.find(kind);return ref==l.refs.end()?nullptr:Find(doc,kind,ref->second);
    };
    std::set<std::string> used;
    for(const auto& l:after.loadouts){
        const auto* base=findRef(after,l,"base_build");
        if(!base||base->data.value("profession",std::string())!="Revenant")continue;
        const auto* part=findRef(after,l,"legends");
        if(part)used.insert(part->id);
        const auto* old=FindLoadout(before,l.id);
        if(!part)continue;
        // New manual owners must qualify the same final graph as changed owners.
        // Recorded capture/import paths retain their distinct admission policy.
        const auto* prior=old?findRef(before,*old,"legends"):nullptr;
        const auto* oldBase=old?findRef(before,*old,"base_build"):nullptr;
        const auto ids=SkillEdit::ContextSpecializations(base->data);
        const auto oldIds=oldBase?SkillEdit::ContextSpecializations(oldBase->data):std::array<uint32_t,3>{};
        const auto elite=context?context(ids):std::nullopt;
        const auto oldElite=context?context(oldIds):std::nullopt;
        const bool contextChanged=elite!=oldElite||ids[2]!=oldIds[2]||((!elite||!oldElite)&&ids!=oldIds);
        const bool assigned=!prior||prior->id!=part->id;
        const auto order=reordered.find(part->id);
        if(order!=reordered.end()&&(!elite||std::any_of(order->second.begin(),order->second.end(),
            [&](const auto& qualified){return qualified[2]!=ids[2];})))
            return Fail(error,"Loadout '"+l.metadata.value("name",l.id)+"': reordered utility context is incompatible or unverified.");
        if(!contextChanged&&!assigned&&prior->data==part->data)continue;
        const auto pairs=part->data.value("legend_codes",Json::array());
        if(assigned&&SkillEdit::HasDifferentRecordedPaletteContext(part->data,pairs,SkillEdit::ThirdSpecialization(base->data)))
            return Fail(error,"Recorded Stances belong to a different palette context.");
        if(prior&&HasContextualStanceConfiguration(prior->data)&&!transitioned.count(part->id)&&
           (!assigned||!Find(before,"legends",part->id))&&
           (contextChanged||prior->data.value("legend_codes",Json::array())!=pairs)&&
           !transitionMatches(*prior,*part))
            return Fail(error,"Stance selection or specialization requires a qualified contextual transition.");
        if(HasContextualStanceConfiguration(part->data)){
            const auto* original=Find(before,"legends",part->id);
            const bool existingReplacement=assigned&&original;
            // Never certify stale recorded skills after changing the owner
            // specialization or either stance. Full contextual regeneration
            // is a separate editing policy, not a storage inference.
            if(!transitioned.count(part->id)&&!existingReplacement&&prior&&prior->data.value("legend_codes",Json::array())!=pairs&&recorded(prior->data)==recorded(part->data))
                return Fail(error,"Changing a recorded stance pair requires requalification of its skill configuration.");
            if(!transitioned.count(part->id)&&!existingReplacement&&contextChanged&&prior&&recorded(prior->data)==recorded(part->data))
                return Fail(error,"Changing specialization requires requalification of recorded Stances.");
            if(assigned){
                if(original&&!transitioned.count(part->id)&&!CurrentStancesReuseAllowed(before,*original,base->data))
                    return Fail(error,"Recorded Stances have an incompatible or unverified owner context.");
            }
        }
        const auto slots=projection(part),previous=projection(prior);
        if(SkillEdit::QualifyLegends(slots,canonical).conflict)
            return Fail(error,"Loadout '"+l.metadata.value("name",l.id)+"' has conflicting Legends.");
        for(size_t i=0;i<slots.values.size();++i){
            if(!slots.values[i])continue;
            // Reordering is a new qualified edit even when the original
            // recorded stance IDs are unchanged. Historical incompatible
            // imports may be retained, not certified by a new edit.
            if(contextChanged||assigned||order!=reordered.end()||transitioned.count(part->id)||slots.values[i]!=previous.values[i]){
                if(!SkillEdit::LegendSlotChoiceAllowed(slots,i,slots.values[i],{elite},canonical))
                    return Fail(error,"Loadout '"+l.metadata.value("name",l.id)+"' has incompatible or unverified Legends. Choose a compatible component.");
            }
        }
        if(assigned&&!transitioned.count(part->id)&&Find(before,"legends",part->id)&&!SkillEdit::QualifyLegends(slots,canonical).required)
            return Fail(error,"Cannot assign unresolved Legends to a Loadout.");
    }
    const auto legends=after.components.find("legends");
    if(legends!=after.components.end())for(const auto& part:legends->second){
        if(used.count(part.id))continue;
        if(reordered.count(part.id))return Fail(error,"Utility reorder requires a verified Loadout owner context.");
        const auto* prior=Find(before,"legends",part.id);
        if(prior&&prior->data==part.data)continue;
        if(prior&&HasContextualStanceConfiguration(part.data)&&prior->data.value("legend_codes",Json::array())!=part.data.value("legend_codes",Json::array()))
            return Fail(error,"Changing a recorded stance pair requires requalification of its skill configuration.");
        const auto slots=projection(&part),previous=projection(prior);
        if(SkillEdit::QualifyLegends(slots,canonical).conflict)
            return Fail(error,"Legends have conflicting elite requirements or duplicate selections.");
        for(size_t i=0;i<slots.values.size();++i)
            if(slots.values[i]!=previous.values[i]&&!SkillEdit::LegendSlotChoiceAllowed(slots,i,slots.values[i],{},canonical))
                return Fail(error,"Legend selection is incompatible or unverified.");
    }
    return true;
}

// New saved reference choices share the same destination-context predicate
// as source staging. Existing historical references remain inspectable.
inline bool StancesReferenceAllowed(const Document& doc,const Component& stance,const Json& base,
    const LegendEliteContextLookup& context,const LegendCanonical& canonical){
    if(base.value("profession",std::string())!="Revenant"||!context||!canonical)return false;
    const auto elite=context(SkillEdit::ContextSpecializations(base));
    if(!elite)return false;
    const auto slots=SkillEdit::JsonCompanionSlots(stance.data.value("legend_codes",Json::array()),255);
    if(!SkillEdit::QualifyLegends(slots,canonical).required)return false;
    for(size_t i=0;i<slots.values.size();++i)
        if(!SkillEdit::LegendSlotChoiceAllowed(slots,i,slots.values[i],{elite},canonical))return false;
    return CurrentStancesReuseAllowed(doc,stance,base);
}
// A selected Stances reference is a real source, not the old Loadout's
// payload. Qualify the assignment independently before replaying any edits.
// Only the selected owner's two references may differ in this transient
// baseline; all components and other owners remain the durable originals.
struct StagedRevenantReference {
    std::string owner,base,stances;
    std::optional<std::array<uint32_t,3>> specs;
    Json Token()const{
        if(owner.empty())return Json();
        Json token={{"owner",owner},{"base",base},{"stances",stances}};
        if(specs)token["specs"]=*specs;
        return token;
    }
};
inline StagedRevenantReference StagedRevenantSource(const Document& doc,const std::string& ownerId,
    const std::map<std::string,std::string>& refs,const std::optional<SkillEdit::StanceReferenceContext>& selection=std::nullopt){
    const auto* owner=FindLoadout(doc,ownerId);
    const auto* old=owner?DirectComponent(doc,*owner,"legends"):nullptr;
    const auto base=refs.find("base_build"),stance=refs.find("legends");
    if(!old||base==refs.end()||stance==refs.end()||stance->second==old->id)return {};
    if(selection){
        // A different selected identity cannot inherit another source's
        // specialization evidence. Force qualification to fail.
        if(selection->stances!=stance->second)return {ownerId,{},stance->second,selection->specs};
        return {ownerId,selection->base,selection->stances,selection->specs};
    }
    return {ownerId,base->second,stance->second,std::nullopt};
}
inline bool QualifyStagedRevenantReference(const Document& before,const StagedRevenantReference& source,
    Document& staged,const LegendEliteContextLookup& context,const LegendCanonical& canonical,std::string& error,
    const SkillEdit::StanceUtilityResolver& resolve={},const SkillEdit::StanceUtilityReverse& reverse={}){
    staged=before;
    auto* owner=FindLoadout(staged,source.owner);
    const auto* base=Find(staged,"base_build",source.base);
    const auto* stance=Find(staged,"legends",source.stances);
    const auto* oldBase=owner?DirectComponent(staged,*owner,"base_build"):nullptr;
    const auto* oldStance=owner?DirectComponent(staged,*owner,"legends"):nullptr;
    if(!owner||!base||!stance||!oldBase||!oldStance||
       oldBase->data.value("profession",std::string())!="Revenant"||base->data.value("profession",std::string())!="Revenant"||
       !context)
        return Fail(error,"The selected Stances reference source or specialization is unverified.");
    const auto sourceSpecs=source.specs.value_or(SkillEdit::ContextSpecializations(base->data));
    if(!context(sourceSpecs)||!canonical)return Fail(error,"The selected Stances specialization is unverified.");
    // Only a private, disposable projection may represent an unsaved
    // specialization. Never edit the shared durable Base Build here.
    auto baseId=source.base;
    if(sourceSpecs!=SkillEdit::ContextSpecializations(base->data)){
        auto copy=*base;
        baseId="base_build:staged-stance-source:"+source.owner;
        while(Find(staged,"base_build",baseId))baseId+=":";
        copy.id=baseId;
        copy.data["specializations"]=Json::array();
        for(auto spec:sourceSpecs)copy.data["specializations"].push_back({{"id",spec}});
        staged.components["base_build"].push_back(std::move(copy));
    }
    const auto* qualifiedBase=Find(staged,"base_build",baseId);
    const auto* durableStance=Find(before,"legends",source.stances);
    if(!qualifiedBase||!durableStance||!StancesReferenceAllowed(before,*durableStance,qualifiedBase->data,context,canonical))
        return Fail(error,"The selected Stances have an incompatible or unverified recorded owner context.");
    owner->refs["base_build"]=baseId;
    owner->refs["legends"]=source.stances;
    return ValidateEditedRevenantContext(before,staged,context,canonical,error,resolve,reverse);
}
inline bool ValidateEditedRevenantWithStagedReference(const Document& before,const Document& after,
    const StagedRevenantReference& source,const LegendEliteContextLookup& context,const LegendCanonical& canonical,
    std::string& error,const SkillEdit::StanceUtilityResolver& resolve={},const SkillEdit::StanceUtilityReverse& reverse={}){
    if(source.owner.empty())return ValidateEditedRevenantContext(before,after,context,canonical,error,resolve,reverse);
    if(!FindLoadout(after,source.owner))return Fail(error,"The selected Stances owner no longer exists.");
    Document staged;
    return QualifyStagedRevenantReference(before,source,staged,context,canonical,error,resolve,reverse)&&
        ValidateEditedRevenantContext(staged,after,context,canonical,error,resolve,reverse);
}

// Slot groups are based on current SavedBuild serialization, not player
// preferences. Unknown future slots remain in trinkets for round-trip safety.
inline std::string SlotKind(const std::string& slot) {
    if(EquipmentChoice::IsAquaticGearSlot(slot)) return "aquatic";
    if (slot.rfind("Weapon", 0) == 0 || slot.rfind("Aquatic", 0) == 0 ||
        slot.rfind("BreatherWeapon", 0) == 0) return "weapons";
    if (slot == "Helm" || slot == "Shoulders" || slot == "Coat" ||
        slot == "Gloves" || slot == "Leggings" || slot == "Boots") return "armor";
    return "trinkets";
}
inline std::string UpgradeKind(const std::string& key) {
    if (key == "rune" || key == "rune_id") return "runes";
    if (key == "sigil" || key == "sigil_id" || key == "sigil2" ||
        key == "sigil2_id") return "sigils";
    if (key == "infusion" || key == "infusion_ids" ||
        key == "infusion_attributes" || key == "infusion_snapshot")
        return "infusions";
    return {};
}
inline const std::map<std::string, std::string>& RootOwnership() {
    static const std::map<std::string, std::string> owners = {
        {"profession","base_build"}, {"specializations","base_build"},
        {"pets","pets"}, {"legend_codes","legends"},
        {"weapons","base_build"}, // In-game Build Template weapon skills, NOT equipped items.
        {"skills","skills"}, {"aquatic_skills","skills"}, {"inactive_rev_skills","skills"}, {"rev_inactive_context","skills"}, {"rev_active_palettes","skills"}, {"rev_stance_archive","legends"}, {"rev_unresolved","legends"}, {"rev_second_skills","legends"}, {"rev_second_aquatic_skills","legends"},
        {"rune_name","runes"}, {"rune_id","runes"},
        {"relic_name","relic"}, {"relic_id","relic"},
        {"infusion_totals","infusions"},
        {"infusion_summary_present","infusions"},
        {"infusion_ar_total","infusions"},
        {"infusion_stat_totals","infusions"}
    };
    return owners;
}

// Flat legacy formats may explicitly store the unused profession's pair
// (usually zeroes). Preserve those exact fields in Base Build for round-trip,
// without creating an inapplicable component or treating them as selections.
inline std::string RootFieldOwner(const std::string& field,const Json& root) {
    const auto it=RootOwnership().find(field);
    if(it==RootOwnership().end())return {};
    if(it->second=="skills"&&StoredSkillsProfession(root)=="Revenant")return "legends";
    if(IsCompanionKind(it->second)){
        const auto profession=root.find("profession");
        if(profession!=root.end()&&profession->is_string()&&
           KindApplies(it->second,profession->get<std::string>()))return it->second;
        return "base_build";
    }
    return it->second;
}
// A legacy SavedBuild is split without discarding unknown root/slot fields.
// Per-slot upgrades retain their exact physical position for inspection and
// export; comparisons use independently derived functional requirements.
inline std::map<std::string, Json> Split(const Json& old,const SkillEliteContextLookup& context={}) {
    std::map<std::string, Json> parts;
    for (const auto& kind : Kinds()) parts[kind] = Json::object();
    for (const auto& [field, kind] : RootOwnership())
        if (old.contains(field)) parts[RootFieldOwner(field,old)][field] = old.at(field);
    const auto profession=StoredSkillsProfession(old);
    if(profession!="Revenant"){
        if(!profession.empty())parts["skills"]["profession"]=profession;
        QualifySkillsFromBase(parts["skills"],parts["base_build"],context);
    }
    if (old.contains("gear") && old.at("gear").is_object()) {
        for (auto it = old["gear"].begin(); it != old["gear"].end(); ++it) {
            const auto& slot = it.key();
            const Json& item = it.value();
            // Aquatic owns all underwater per-slot fields, including upgrades.
            if (EquipmentChoice::IsAquaticGearSlot(slot)) {
                parts["aquatic"]["gear"][slot] = item;
                continue;
            }
            if (!item.is_object()) {
                parts[SlotKind(slot)]["gear"][slot] = item;
                continue;
            }
            // Preserve even an empty slot object, and keep all unknown fields.
            Json base = Json::object();
            for (auto field = item.begin(); field != item.end(); ++field) {
                const auto owner = UpgradeKind(field.key());
                if (owner.empty()) base[field.key()] = field.value();
                else parts[owner]["gear"][slot][field.key()] = field.value();
            }
            parts[SlotKind(slot)]["gear"][slot] = std::move(base);
        }
        if (old.at("gear").empty()) parts["trinkets"]["gear"] = Json::object();
    }
    return parts;
}
inline Json Metadata(const Json& old) {
    Json meta = old;
    for (const auto& [field, kind] : RootOwnership()) {
        (void)kind;
        meta.erase(field);
    }
    meta.erase("gear");
    return meta;
}
// Names describe reusable contents, not the source Loadout.
using ComponentNameLookup = std::function<std::string(const std::string&, uint32_t)>;
inline std::string SuggestComponentName(const std::string& kind, const Json& data,
                                        const ComponentNameLookup& lookup = {},bool* missing=nullptr) {
    bool incomplete=false;
    if(missing)*missing=false;
    auto finish=[&](std::string name){if(missing)*missing=incomplete;return incomplete?name+" (metadata pending)":name;};
    std::map<std::string, int> names;
    auto add = [&](std::string value) {
        for (const std::string prefix : {"Superior Sigil of the ", "Superior Rune of the ", "Superior Sigil of ", "Superior Rune of ", "Sigil of the ", "Rune of the ", "Sigil of ", "Rune of "}) {
            if (value.rfind(prefix, 0) == 0) { value.erase(0, prefix.size()); break; }
        }
        if (!value.empty()) ++names[value];
    };
    auto field = [&](const Json& obj, const char* key, const char* id = nullptr,
                     const std::string& category = "item") -> std::string {
        if (!obj.is_object()) return {};
        auto it = obj.find(key);
        if (it != obj.end() && it->is_string() && !it->get<std::string>().empty())
            return it->get<std::string>();
        if (id) {
            it = obj.find(id);
            if (it != obj.end() && it->is_number_integer() && *it != 0) {
                const auto validId=it->is_number_unsigned()?it->get<uint64_t>()<=UINT32_MAX:
                    it->get<int64_t>()>0&&static_cast<uint64_t>(it->get<int64_t>())<=UINT32_MAX;
                if (lookup&&validId) {
                    auto resolved = lookup(category, it->get<uint32_t>());
                    if (!resolved.empty()) return resolved;
                }
                incomplete=true;
                return {};
            }
        }
        return {};
    };
    if (kind == "relic") add(field(data, "relic_name", "relic_id"));
    if (data.contains("gear") && data["gear"].is_object()) {
        for (const auto& slot : data["gear"]) {
            if (kind == "armor" || kind == "trinkets" || kind == "weapons" || kind == "aquatic") {
                std::string stat = field(slot, "stat_name", "stat_id", "stat");
                std::string weapon = kind == "weapons" || kind == "aquatic" ? field(slot, "weapon_type") : "";
                add(stat.empty() ? weapon : weapon.empty() ? stat : stat + " " + weapon);
            } else if (kind == "runes") add(field(slot, "rune", "rune_id"));
            else if (kind == "sigils") {
                add(field(slot, "sigil", "sigil_id"));
                add(field(slot, "sigil2", "sigil2_id"));
            }
        }
    }
    if (kind == "runes" && names.empty()) add(field(data, "rune_name", "rune_id"));
    if (kind == "infusions") {
        if (data.contains("infusion_stat_totals") && data["infusion_stat_totals"].is_object())
            for (auto it = data["infusion_stat_totals"].begin(); it != data["infusion_stat_totals"].end(); ++it)
                if (it.value().is_number_integer() && it.value().get<int>() > 0)
                    add(it.key() + " +" + it.value().dump());
        if (data.contains("infusion_ar_total") && data["infusion_ar_total"].is_number_integer() &&
            data["infusion_ar_total"].get<int>() > 0)
            add(data["infusion_ar_total"].dump() + " AR");
        if (names.empty() && data.contains("infusion_totals") && data["infusion_totals"].is_array())
            for (const auto& item : data["infusion_totals"])
                add(field(item, "attribute", "item_id"));
        if(names.empty()&&data.contains("gear")&&data["gear"].is_object()){
            for(const auto& slot:data["gear"]){
                if(!slot.is_object())continue;
                const auto ids=slot.find("infusion_ids");
                const auto attrs=slot.find("infusion_attributes");
                if(ids!=slot.end()&&ids->is_array()&&!ids->empty()){
                    for(const auto& id:*ids)if(id.is_number_integer()&&id!=0)
                        add(field(Json{{"id",id}},"name","id"));
                }else if(attrs!=slot.end()&&attrs->is_array()){
                    for(const auto& attr:*attrs)if(attr.is_string())add(attr.get<std::string>());
                }else add(field(slot,"infusion"));
            }
        }
    }
    if (kind == "base_build") {
        const auto profession=field(data,"profession");
        const auto ids=SkillEdit::ContextSpecializations(data);
        const auto elite=SkillEdit::ResolveEliteContext(ids,[&](uint32_t id)->SkillEdit::EliteContext{
            if(!lookup||profession.empty())return std::nullopt;
            const auto type=lookup("spec_class",id);
            if(type==profession+":core")return std::string{};
            if(type!=profession+":elite")return std::nullopt;
            const auto name=lookup("spec",id);
            return name.empty()?std::nullopt:SkillEdit::EliteContext(name);
        });
        // Unknown/invalid specialization placement is never named as an elite.
        // Partial intentional builds may still get a useful profession name.
        if(!elite&&ids[0]&&ids[1]&&ids[2])incomplete=true;
        const bool qualifiedElite=elite&&!elite->empty();
        std::string name="["+(qualifiedElite?*elite:profession.empty()?std::string("Base Build"):profession)+"]";
        std::string lines;
        if(data.contains("specializations")&&data["specializations"].is_array()){
            size_t i=0;
            for(const auto& spec:data["specializations"]){
                if(!(qualifiedElite&&i==2)){
                    auto label=field(spec,"name","id","spec");
                    if(!label.empty()){if(!lines.empty())lines+=", ";lines+=label;}
                }
                ++i;
            }
        }
        if(!lines.empty())name+=" "+lines;
        return finish(name);
    }
    if(IsCompanionKind(kind)){
        const auto values=data.find(CompanionField(kind));
        std::string name;
        if(values!=data.end()&&values->is_array())for(const auto& id:*values){
            if(!id.is_number_integer()||id==0)continue;
            auto label=field(Json{{"id",id}},"name","id",kind=="pets"?"pet":"legend");
            if(label.empty())continue;
            if(!name.empty())name+=" / ";
            name+=label;
        }
        return finish(name.empty()?(kind=="pets"?"Pets":kStancesLabel):name);
    }
    if (kind == "skills") {
        const auto describe=[&](const Json& bar){
            std::string result;
            auto append=[&](const std::string& value){if(!value.empty()){if(!result.empty())result+=" / ";result+=value;}};
            append(field(bar,"heal_name","heal","skill"));
            if(bar.contains("utilities")&&bar["utilities"].is_array())
                for(const auto& id:bar["utilities"])
                    if(id.is_number_integer()&&id!=0)append(field(Json{{"id",id}},"name","id","skill"));
            append(field(bar,"elite_name","elite","skill"));
            return result;
        };
        std::string name=data.contains("skills")&&data["skills"].is_object()?describe(data["skills"]):"";
        if(data.contains("aquatic_skills")&&data["aquatic_skills"].is_object()){
            const auto water=describe(data["aquatic_skills"]);
            if(!water.empty()&&water!=name){if(!name.empty())name+=" | ";name+="Aquatic: "+water;}
        }
        return finish(name.empty()?"Skills":name);
    }
    std::string name;
    for (const auto& entry : names) {
        if (!name.empty()) name += " / ";
        name += entry.first;
        if (entry.second > 1 && (names.size() > 1 || kind == "runes" || kind == "infusions") && kind != "sigils")
            name += " x" + std::to_string(entry.second);
    }
    if (!name.empty()){
        if(kind=="armor")name+=" Armor";
        else if(kind=="trinkets")name+=" Trinkets";
        return finish(name);
    }
    if(incomplete){std::string label=kind;label[0]=static_cast<char>(std::toupper(static_cast<unsigned char>(label[0])));return finish(label);}
    if (kind == "aquatic") return "Aquatic";
    if (kind == "armor") return "Armor (unspecified)";
    if (kind == "trinkets") return "Trinkets (unspecified)";
    if (kind == "weapons") return "Weapons (unspecified)";
    if (kind == "sigils") return "Sigils (none specified)";
    if (kind == "runes") return "Runes (none specified)";
    if (kind == "relic") return "Relic (none specified)";
    return "Infusions (none specified)";
}

inline const Component* ExactReusableComponent(const Document& doc, const std::string& kind,
                                               const Json& data) {
    // Skills are profession-sensitive; empty placeholders should remain private.
    if (kind == "skills" || (kind=="legends"&&HasContextualStanceConfiguration(data)) || data.empty()) return nullptr;
    auto group = doc.components.find(kind);
    if (group != doc.components.end())
        for (const auto& candidate : group->second)
            if (candidate.data == data) return &candidate;
    return nullptr;
}
// Normalize only valid numeric utility IDs, preserving unknown/malformed
// payloads and multiplicity. This is never an exact storage key.
inline Json NormalizeUtilityBar(Json bar) {
    if (!bar.is_object() || !bar.contains("utilities") || !bar["utilities"].is_array()) return bar;
    std::vector<uint32_t> ids;
    for(const auto& value:bar["utilities"]) {
        if(!value.is_number_integer() || value<0 || value>std::numeric_limits<uint32_t>::max())return bar;
        ids.push_back(value.get<uint32_t>());
    }
    bar["utilities"]=CanonicalUtilitySequence(std::move(ids));
    return bar;
}
// Compare only transformations that cannot change equipment compatibility.
// Utility order and complete rune permutations are functionally interchangeable.
// Preserve unknown fields, exact IDs, and physical weapon/infusion capacity.
inline Json ReuseKey(const std::string& kind, Json data) {
    if (kind == "skills" || kind=="legends") {
        for (const char* key : {"skills", "aquatic_skills"}) {
            if (!data.contains(key) || !data[key].is_object()) continue;
            data[key] = NormalizeUtilityBar(data[key]);
        }
    }
    if (kind == "runes" && data.contains("gear") && data["gear"].is_object() &&
        data["gear"].size() == 6) {
        static const std::array<std::string,6> slots = {
            "Helm","Shoulders","Coat","Gloves","Leggings","Boots"};
        std::vector<Json> entries;
        for (const auto& slot : slots) {
            if (!data["gear"].contains(slot)) return data;
            const auto& part = data["gear"][slot];
            if (!part.is_object() || !part.contains("rune_id") ||
                !part["rune_id"].is_number_integer() || part["rune_id"] <= 0)
                return data;
            for (auto it = part.begin(); it != part.end(); ++it)
                if (it.key() != "rune_id" && it.key() != "rune") return data;
            entries.push_back(part);
        }
        std::sort(entries.begin(), entries.end());
        for (size_t i = 0; i < slots.size(); ++i) data["gear"][slots[i]] = entries[i];
    }
    if (kind == "sigils" && data.contains("gear") && data["gear"].is_object()) {
        // Swapping two sigils on the same two-slot weapon changes no effect
        // or capacity. Different physical weapon layouts remain separate.
        for (auto& entry : data["gear"]) {
            if (!entry.is_object() || !entry.contains("sigil_id") || !entry.contains("sigil2_id") ||
                !entry["sigil_id"].is_number_integer() || !entry["sigil2_id"].is_number_integer() ||
                entry["sigil_id"] <= 0 || entry["sigil2_id"] <= 0) continue;
            bool unknown = false;
            for (auto it = entry.begin(); it != entry.end(); ++it)
                if (it.key() != "sigil_id" && it.key() != "sigil" &&
                    it.key() != "sigil2_id" && it.key() != "sigil2") unknown = true;
            if (unknown) continue;
            Json a = {{"id",entry["sigil_id"]}}, b = {{"id",entry["sigil2_id"]}};
            if (entry.contains("sigil")) a["name"] = entry["sigil"];
            if (entry.contains("sigil2")) b["name"] = entry["sigil2"];
            if (b < a) std::swap(a,b);
            entry = {{"sigil_id",a["id"]},{"sigil2_id",b["id"]}};
            if (a.contains("name")) entry["sigil"] = a["name"];
            if (b.contains("name")) entry["sigil2"] = b["name"];
        }
    }
    if (kind == "infusions" && data.contains("gear") && data["gear"].is_object()) {
        for (auto& entry : data["gear"]) {
            if (!entry.is_object() || !entry.contains("infusion_ids") ||
                !entry["infusion_ids"].is_array()) continue;
            const auto& ids = entry["infusion_ids"];
            const auto attrs = entry.value("infusion_attributes", Json::array());
            if (!attrs.is_array() || attrs.size() > ids.size()) continue;
            std::vector<std::pair<Json,Json>> pairs;
            bool valid = true;
            for (size_t i = 0; i < ids.size(); ++i) {
                if (!ids[i].is_number_integer() ||
                    (i < attrs.size() && !attrs[i].is_string())) { valid = false; break; }
                pairs.push_back({ids[i],i < attrs.size() ? attrs[i] : Json("")});
            }
            if (!valid) continue;
            std::sort(pairs.begin(),pairs.end());
            entry["infusion_ids"] = Json::array();
            entry.erase("infusion_attributes");
            Json normalized = Json::array();
            bool any = false;
            for (const auto& pair : pairs) {
                entry["infusion_ids"].push_back(pair.first);
                normalized.push_back(pair.second);
                any = any || pair.second != "";
            }
            if (any) entry["infusion_attributes"] = std::move(normalized);
        }
    }
    return data;
}
inline const Component* ReusableForLoadout(const Document& doc, const std::string& kind,
                                          const Json& data, const std::string& profession,
                                          const Json* base=nullptr,const Json& legends=Json::array(),
                                          const SkillEliteContextLookup& context={}) {
    if (data.empty()) return nullptr;
    auto group = doc.components.find(kind);
    if (group == doc.components.end()) return nullptr;
    const auto key = data.dump();
    for (const auto& candidate : group->second) {
        if (candidate.data.dump() != key) continue;
        if(kind=="legends"&&HasContextualStanceConfiguration(data)&&(!base||!CurrentStancesReuseAllowed(doc,candidate,*base)))continue;
        if (kind == "skills" && (profession.empty()||VerifiedSkillsProfession(doc,candidate.id)!=profession||
            (context&&(!base||!CurrentSkillsReuseAllowed(doc,candidate,*base,legends,context))))) continue;
        return &candidate;
    }
    return nullptr;
}
inline Json ReuseComparableBuild(const Json& raw) {
    auto parts = Split(raw);
    for (const auto& kind : {std::string("skills"), std::string("legends"), std::string("runes"), std::string("sigils"), std::string("infusions")})
        parts[kind] = ReuseKey(kind, parts.at(kind));
    return Json{{"metadata", Metadata(raw)}, {"components", parts}};
}
inline std::string ComponentNameKey(std::string name) {
    auto space = [](unsigned char c) { return std::isspace(c) != 0; };
    while (!name.empty() && space(name.front())) name.erase(name.begin());
    while (!name.empty() && space(name.back())) name.pop_back();
    for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return name;
}
inline bool ComponentNameAvailable(const Document& doc, const std::string& kind,
                                   const std::string& name, const std::string& exceptId = {}) {
    auto group = doc.components.find(kind);
    if (group == doc.components.end()) return true;
    const auto key = ComponentNameKey(name);
    for (const auto& part : group->second)
        if (part.id != exceptId && ComponentNameKey(part.name) == key) return false;
    return true;
}
inline std::string UniqueComponentName(const Document& doc, const std::string& kind,
                                       const std::string& proposed,const std::string& exceptId={}) {
    auto group = doc.components.find(kind);
    if (group == doc.components.end()) return proposed;
    std::string name = proposed;
    for (unsigned suffix = 2; ; ++suffix) {
        if (ComponentNameAvailable(doc, kind, name,exceptId)) return name;
        name = proposed + " (" + std::to_string(suffix) + ")";
    }
}

// Only a known generation action creates automatic provenance. Existing
// saved names are never classified from their spelling or placeholder suffix.
inline bool ApplyGeneratedName(const Document& doc,const std::string& kind,Component& part,
    const ComponentNameLookup& lookup={},bool pendingOnly=false){
    bool incomplete=false;
    const auto proposed=SuggestComponentName(kind,part.data,lookup,&incomplete);
    if(pendingOnly&&incomplete)return false;
    const auto name=UniqueComponentName(doc,kind,proposed,part.id);
    if(!Untrusted::DisplayText(name))return false;
    const auto origin=incomplete?NameOrigin::AutomaticPending:NameOrigin::Automatic;
    const bool changed=part.name!=name||part.nameOrigin!=origin;
    part.name=name;part.nameOrigin=origin;return changed;
}
inline Component GeneratedComponent(const Document& doc,const std::string& kind,const std::string& id,
    const Json& data,const ComponentNameLookup& lookup={}){
    Component part{id,UniqueComponentName(doc,kind,SuggestComponentName(kind,data,lookup)),data};
    ApplyGeneratedName(doc,kind,part,lookup);
    return part;
}
// Run only at a safe library transaction/startup boundary. The lookup is
// cache-only; no request, waiting, or render-time maintenance is introduced.
inline bool RepairPendingNames(Document& doc,const ComponentNameLookup& lookup){
    bool changed=false;
    for(auto& [kind,parts]:doc.components)for(auto& part:parts)
        if(part.nameOrigin==NameOrigin::AutomaticPending)
            changed=ApplyGeneratedName(doc,kind,part,lookup,true)||changed;
    return changed;
}
inline bool RepairAutomaticBaseBuildNames(Document& doc,const ComponentNameLookup& lookup){
    bool changed=false;
    const auto group=doc.components.find("base_build");
    if(group!=doc.components.end())for(auto& part:group->second)
        if(IsAutomaticName(part.nameOrigin))
            changed=ApplyGeneratedName(doc,"base_build",part,lookup,true)||changed;
    return changed;
}
inline void RefreshEditedAutomaticNames(const Document& before,Document& after,const ComponentNameLookup& lookup){
    for(auto& [kind,parts]:after.components)for(auto& part:parts){
        if(!IsAutomaticName(part.nameOrigin))continue;
        const auto* prior=Find(before,kind,part.id);
        if(prior&&prior->data.dump()!=part.data.dump())
            ApplyGeneratedName(after,kind,part,lookup);
    }
}
inline bool SplitLegacy(const Json& legacy, Document& output, std::string& error) {
    error.clear();
    if (!legacy.is_object() || !legacy.contains("builds") ||
        !legacy.at("builds").is_array())
        return Fail(error, "Legacy build library requires a builds array.");
    Document next;
    for (const auto& old : legacy.at("builds")) {
        if (!old.is_object() || !old.contains("id") || !old.at("id").is_string() ||
            old.at("id").get<std::string>().empty())
            return Fail(error, "Legacy build has an invalid ID.");
        Loadout loadout;
        loadout.id = old.at("id").get<std::string>();
        loadout.metadata = Metadata(old);
        const auto parts = Split(old);
        for (const auto& [kind, data] : parts) {
            if(!IncludeSplitKind(kind,data,old.value("profession",std::string())))continue;
            Component part;
            part.id = kind + ":" + loadout.id;
            part.name = UniqueComponentName(next, kind, SuggestComponentName(kind, data));
            part.data = data;
            next.components[kind].push_back(std::move(part));
            loadout.refs[kind] = kind + ":" + loadout.id;
        }
        next.loadouts.push_back(std::move(loadout));
    }
    if (!Validate(next, error)) return false;
    output = std::move(next);
    return true;
}

// Compose the complete legacy view, including exact positions of runes,
// sigils and infusions. No item identifiers or imported partials are invented.
inline bool Resolve(const Document& doc, const Loadout& loadout,
                    Json& legacy, std::string& error) {
    Json result = loadout.metadata;
    Json gear = Json::object();
    bool hadGear = false;
    if(!loadout.equipment_set_id.empty()&&!FindEquipmentSet(doc,loadout.equipment_set_id))
        return Fail(error,"Missing linked equipment set.");
    for (const auto& [kind, id] : EffectiveRefs(doc,loadout)) {
        const auto* part = Find(doc, kind, id);
        if (!part) return Fail(error, "Missing component during Resolve: " + kind);
        for (auto it = part->data.begin(); it != part->data.end(); ++it) {
            if(kind=="skills"&&SkillOwnershipField(it.key()))continue;
            if (it.key() != "gear") {
                if (result.contains(it.key()))
                    return Fail(error, "Conflicting root ownership: " + it.key());
                result[it.key()] = it.value();
            } else {
                if (!it.value().is_object())
                    return Fail(error, "Gear component must use a slot object.");
                hadGear = true;
                for (auto slot = it.value().begin(); slot != it.value().end(); ++slot) {
                    if (!gear.contains(slot.key())) gear[slot.key()] = Json::object();
                    if (!gear[slot.key()].is_object() || !slot.value().is_object()) {
                        if (gear[slot.key()] != Json::object() && gear[slot.key()] != slot.value())
                            return Fail(error, "Conflicting gear slot representation.");
                        gear[slot.key()] = slot.value();
                    } else {
                        for (auto field = slot.value().begin(); field != slot.value().end(); ++field) {
                            if (gear[slot.key()].contains(field.key()))
                                return Fail(error, "Duplicate gear field ownership: " + field.key());
                            gear[slot.key()][field.key()] = field.value();
                        }
                    }
                }
            }
        }
    }
    if (hadGear) result["gear"] = std::move(gear);
    legacy = std::move(result);
    return true;
}

// A prospective edit affects the same canonical resolved Build projection
// without changing references, exact identity, or committing another component.
inline bool IsRevenantContextKind(const std::string& kind){
    return kind=="base_build"||kind=="skills"||kind=="legends";
}
inline bool ProjectComponentContext(const Document& doc,const Loadout& owner,
    const std::string& kind,const Json& candidate,Json& projection,std::string& error){
    if(!Resolve(doc,owner,projection,error))return false;
    if(!IsRevenantContextKind(kind))return true;
    const auto refs=EffectiveRefs(doc,owner);
    const auto ref=refs.find(kind);
    if(ref!=refs.end()){
        const auto* prior=Find(doc,kind,ref->second);
        if(!prior)return Fail(error,"Missing component context.");
        for(auto i=prior->data.begin();i!=prior->data.end();++i)
            if(kind!="skills"||!SkillOwnershipField(i.key()))projection.erase(i.key());
    }
    for(auto i=candidate.begin();i!=candidate.end();++i)
        if(kind!="skills"||!SkillOwnershipField(i.key()))projection[i.key()]=i.value();
    return true;
}
// Preserve resolved projections, original terrestrial IDs and independent
// source identities. Mixed partial sets retain aquatic data directly on
// their Loadouts; unused aquatic fragments remain available in the library.
inline bool NormalizeAquatic(Document& doc,std::string& error) {
    using Key=std::pair<std::string,std::string>;
    using Keys=std::vector<Key>;
    std::map<Key,Json> fragments;
    for(const auto& [kind,list]:doc.components) {
        if(kind=="aquatic")continue;
        for(const auto& part:list) {
            const auto gear=part.data.find("gear");
            if(gear==part.data.end()||!gear->is_object())continue;
            Json water=Json::object();
            for(auto s=gear->begin();s!=gear->end();++s)
                if(EquipmentChoice::IsAquaticGearSlot(s.key()))water[s.key()]=s.value();
            if(!water.empty())fragments[{kind,part.id}]=std::move(water);
        }
    }
    if(fragments.empty())return true;
    Document next=doc;
    for(const auto& [key,water]:fragments) {
        auto* part=Find(next,key.first,key.second);
        if(!part)return Fail(error,"Missing legacy aquatic source.");
        auto& gear=part->data["gear"];
        for(auto s=water.begin();s!=water.end();++s)gear.erase(s.key());
        if(gear.empty())part->data.erase("gear");
    }
    std::map<Keys,std::string> combined;
    std::set<Key> used;
    auto keysFor=[&](const std::map<std::string,std::string>& refs){
        Keys keys;for(const auto& [kind,id]:refs)if(fragments.count({kind,id}))keys.push_back({kind,id});
        return keys;
    };
    auto make=[&](const Keys& keys,std::string& id)->bool{
        id.clear();
        if(keys.empty())return true;
        if(auto it=combined.find(keys);it!=combined.end()){id=it->second;return true;}
        Json water=Json::object();
        for(const auto& key:keys) {
            used.insert(key);
            const auto& slots=fragments.at(key);
            for(auto s=slots.begin();s!=slots.end();++s) {
                if(!water.contains(s.key())){water[s.key()]=s.value();continue;}
                auto& dest=water[s.key()];
                if(!dest.is_object()||!s.value().is_object()){
                    if(dest==Json::object())dest=s.value();
                    else if(dest!=s.value())return Fail(error,"Conflicting imported aquatic slot.");
                    continue;
                }
                for(auto field=s.value().begin();field!=s.value().end();++field){
                    if(dest.contains(field.key()))return Fail(error,"Duplicate imported aquatic field.");
                    dest[field.key()]=field.value();
                }
            }
        }
        Json data={{"gear",std::move(water)}};
        unsigned n=1;do{id="aquatic:migrated:"+std::to_string(n++);}while(Find(next,"aquatic",id));
        next.components["aquatic"].push_back({id,UniqueComponentName(next,"aquatic",
            SuggestComponentName("aquatic",data)),std::move(data)});
        combined.emplace(keys,id);return true;
    };
    for(auto& set:next.equipment_sets) {
        const auto keys=keysFor(set.refs);
        if(keys.empty())continue;
        if(set.refs.count("aquatic"))return Fail(error,"Mixed old and new aquatic set fields.");
        std::string id;if(!make(keys,id))return false;
        bool mixed=false;
        for(const auto& l:doc.loadouts)
            if(l.equipment_set_id==set.id&&(!keysFor(l.refs).empty()||l.refs.count("aquatic"))){mixed=true;break;}
        if(!mixed)set.refs["aquatic"]=id;
    }
    for(auto& l:next.loadouts) {
        const auto* old=FindLoadout(doc,l.id);
        if(!old)return Fail(error,"Missing legacy Loadout.");
        const auto keys=keysFor(EffectiveRefs(doc,*old));
        if(keys.empty()||SetOwns(next,l,"aquatic"))continue;
        if(EffectiveRefs(doc,*old).count("aquatic"))return Fail(error,"Mixed old and new aquatic Loadout fields.");
        std::string id;if(!make(keys,id))return false;
        l.refs["aquatic"]=id;
    }
    for(const auto& [key,water]:fragments)if(!used.count(key)){
        std::string id;if(!make(Keys{key},id))return false;
    }
    if(!Validate(next,error))return false;
    for(size_t i=0;i<doc.loadouts.size();++i){
        Json before,after;
        if(!Resolve(doc,doc.loadouts[i],before,error)||!Resolve(next,next.loadouts[i],after,error)||
            before.dump()!=after.dump())return Fail(error,"Aquatic migration would change a Loadout projection.");
    }
    doc=std::move(next);return true;
}
// Extract each old Base Build's applicable pair exactly once, retaining the
// original identity and sharing relationships, including unused Base Builds.
// The projection comparison prevents accidental field loss or duplicate ownership.
inline bool NormalizeCompanions(Document& doc,std::string& error) {
    const auto group=doc.components.find("base_build");
    if(group==doc.components.end())return true;
    bool needed=false;
    for(const auto& base:group->second)
        for(const auto& kind:{std::string("pets"),std::string("legends")})
            if(KindApplies(kind,base.data.value("profession",std::string()))&&
               base.data.contains(CompanionField(kind)))needed=true;
    if(!needed)return true;
    Document next=doc;
    for(auto& base:next.components.at("base_build")){
        const auto profession=base.data.value("profession",std::string());
        for(const auto& kind:{std::string("pets"),std::string("legends")}){
            const auto field=CompanionField(kind);
            if(!KindApplies(kind,profession)||!base.data.contains(field))continue;
            std::string id=kind+":migrated:"+base.id;
            for(unsigned n=1;Find(next,kind,id);++n)id=kind+":migrated:"+base.id+":"+std::to_string(n);
            Json data={{field,base.data.at(field)}};
            const auto name=UniqueComponentName(next,kind,base.name+" - "+(kind=="pets"?"Pets":kStancesLabel));
            next.components[kind].push_back({id,name,std::move(data)});
            base.data.erase(field);
            for(auto& l:next.loadouts){
                const auto source=l.refs.find("base_build");
                if(source==l.refs.end()||source->second!=base.id)continue;
                if(l.refs.count(kind))return Fail(error,"Conflicting old and new companion fields.");
                l.refs[kind]=id;
            }
        }
    }
    if(!Validate(next,error))return false;
    for(size_t i=0;i<doc.loadouts.size();++i){
        Json before,after;
        if(!Resolve(doc,doc.loadouts[i],before,error)||!Resolve(next,next.loadouts[i],after,error)||
            before.dump()!=after.dump())return Fail(error,"Companion migration would change a Loadout projection.");
    }
    doc=std::move(next);return true;
}
inline bool ValidateCurrentCompanionOwnership(const Document& doc,std::string& error){
    const auto group=doc.components.find("base_build");
    if(group!=doc.components.end())for(const auto& base:group->second)
        for(const auto& kind:{std::string("pets"),std::string("legends")})
            if(KindApplies(kind,base.data.value("profession",std::string()))&&
               base.data.contains(CompanionField(kind)))
                return Fail(error,"Applicable companion fields belong to their independent component.");
    for(const auto& owner:doc.loadouts){
        const auto* base=DirectComponent(doc,owner,"base_build");
        const auto* stances=DirectComponent(doc,owner,"legends");
        if(!stances)continue;
        for(size_t env=0;env<2;++env){
            const auto key=SkillEdit::StanceBarKey(env,1);
            if(!stances->data.contains(key))continue;
            const auto context=SkillEdit::ManualSecondStanceContext(stances->data.at(key));
            if(!base||!context||(*context)[2]!=SkillEdit::ContextSpecializations(base->data)[2])
                return Fail(error,"Configured second stance requires its exact Base Build context.");
        }
    }
    return true;
}
inline bool ToLegacy(const Document& doc, Json& legacy, std::string& error) {
    if (!Validate(doc, error)) return false;
    Json next = Json::object();
    next["builds"] = Json::array();
    for (const auto& loadout : doc.loadouts) {
        Json assembled;
        if (!Resolve(doc, loadout, assembled, error)) return false;
        next["builds"].push_back(std::move(assembled));
    }
    legacy = std::move(next);
    return true;
}
inline Json ToJson(const Document& doc) {
    Json output = {
        {"format", kFormat}, {"version", kVersion},
        {"components", Json::object()}, {"loadouts", Json::array()}
    };
    for (const auto& [kind, list] : doc.components) {
        Json& entries = output["components"][kind] = Json::array();
        for (const auto& item : list){
            Json entry={{"id",item.id},{"name",item.name},{"data",item.data}};
            EncodeNameOrigin(entry,item.nameOrigin);entries.push_back(std::move(entry));
        }
    }
    for (const auto& item : doc.loadouts)
        output["loadouts"].push_back({
            {"id", item.id}, {"metadata", item.metadata}, {"refs", item.refs},
            {"fashion_id", item.fashion_id}, {"equipment_set_id", item.equipment_set_id}
        });
    if(!doc.equipment_sets.empty()) {
        output["equipment_sets"]=Json::array();
        for(const auto& set:doc.equipment_sets)
            output["equipment_sets"].push_back({{"id",set.id},{"name",set.name},{"refs",set.refs}});
    }
    return output;
}
// Portable graphs are current-format interchange, not database migrations.
inline bool ValidateCurrentAquaticOwnership(const Document& doc,std::string& error) {
    for(const auto& [kind,parts]:doc.components)for(const auto& part:parts){
        const auto gear=part.data.find("gear");
        if(gear==part.data.end()||!gear->is_object())continue;
        for(auto slot=gear->begin();slot!=gear->end();++slot)
            if(EquipmentChoice::IsAquaticGearSlot(slot.key())!=(kind=="aquatic"))
                return Fail(error,"Equipment slot belongs to another component.");
    }
    return true;
}
inline bool FromJson(const Json& input, Document& output, std::string& error) {
    error.clear();
    if (!input.is_object() || !input.contains("format") ||
        !input.at("format").is_string() ||
        input.at("format").get<std::string>() != kFormat ||
        !input.contains("version") || !input.at("version").is_number_integer() ||
        input.at("version").get<int>() != kVersion ||
        !input.contains("components") || !input.at("components").is_object() ||
        !input.contains("loadouts") || !input.at("loadouts").is_array())
        return Fail(error, "Unsupported or corrupt composable Loadout document.");
    Document next;
    try {
        for (auto it = input["components"].begin(); it != input["components"].end(); ++it) {
            if (!it.value().is_array())
                return Fail(error, "Component collection must be an array.");
            for (const auto& raw : it.value()){
                Component part{raw.at("id").get<std::string>(),raw.at("name").get<std::string>(),raw.at("data")};
                if(!DecodeNameOrigin(raw,part.nameOrigin))return Fail(error,"Invalid component name provenance.");
                next.components[it.key()].push_back(std::move(part));
            }
        }
        for (const auto& raw : input["loadouts"]) {
            Loadout item;
            item.id = raw.at("id").get<std::string>();
            item.metadata = raw.at("metadata");
            item.refs = raw.at("refs").get<std::map<std::string,std::string>>();
            item.fashion_id = raw.value("fashion_id", std::string());
            item.equipment_set_id = raw.value("equipment_set_id", std::string());
            next.loadouts.push_back(std::move(item));
        }
        if(input.contains("equipment_sets")) {
            if(!input.at("equipment_sets").is_array())return Fail(error,"Invalid equipment sets.");
            for(const auto& raw:input.at("equipment_sets"))
                next.equipment_sets.push_back({raw.at("id").get<std::string>(),
                    raw.at("name").get<std::string>(),raw.at("refs").get<std::map<std::string,std::string>>()});
        }
    } catch (const std::exception& e) {
        return Fail(error, std::string("Invalid Loadout fields: ") + e.what());
    }
    if (!Validate(next, error)||!ValidateCurrentAquaticOwnership(next,error)||!ValidateCurrentCompanionOwnership(next,error)) return false;
    output = std::move(next);
    return true;
}

// A portable, single-component interchange format. The original upstream
// monolithic Build format remains the compatibility interface; this v3-only
// format never uses an existing component ID as its import identity.
constexpr const char* kComponentFormat = "alter_ego_loadout_component";
constexpr int kComponentVersion = 2;
inline Json ExportComponent(const std::string& kind, const Component& component) {
    Json packet={{"format", kComponentFormat}, {"version", kComponentVersion},
                {"kind", kind}, {"name", component.name}, {"data", component.data}};
    EncodeNameOrigin(packet,component.nameOrigin);return packet;
}
// Validate only fields understood by upstream SavedBuild. Extension fields
// remain intentionally unrestricted/lossless. This prevents malformed pasted
// JSON from entering native ImGui editors or unsigned GW2 ID conversions.
inline bool NonNegativeInteger(const Json& value) {
    if (value.is_number_unsigned()) return value.get<uint64_t>() <= std::numeric_limits<uint32_t>::max();
    return value.is_number_integer() &&
           value.get<int64_t>() >= 0 && value.get<int64_t>() <= std::numeric_limits<uint32_t>::max();
}
// SQLite returns signed integers even for valid unsigned GW2 item IDs.
inline bool ReadItemId(const Json& value,uint32_t& id) {
    if(!NonNegativeInteger(value))return false;
    id=value.get<uint32_t>();return true;
}
// Project only representable IDs. The native graph retains partial and
// foreign arrays exactly; a typed UI view never wraps a foreign ID.
inline std::array<uint32_t,4> ProjectCompanionSlots(const Json& value,uint32_t maximum) {
    return SkillEdit::JsonCompanionSlots(value,maximum).values;
}
inline bool HasCompanionSelection(const std::array<uint32_t,4>& slots) {
    return std::any_of(slots.begin(),slots.end(),[](uint32_t id){return id!=0;});
}
// Positive selections and explicitly qualified API empties may replace
// saved positions; legacy zeros, gaps and unresolved observations cannot
// clear them. Keep trailing fields and reject newly introduced duplicates.
inline bool MergeCapturedCompanion(const std::string& kind,const Json& previous,
                                   const Json& captured,Json& result,std::string& error,uint8_t explicitEmpties=0) {
    if(!IsCompanionKind(kind))return Fail(error,"Not a companion component.");
    const auto field=CompanionField(kind);
    const auto max=kind=="legends"?255u:std::numeric_limits<uint32_t>::max();
    const auto observed=SkillEdit::JsonCompanionSlots(captured.value(field,Json()),max);
    const auto& next=observed.values;
    explicitEmpties&=observed.recorded;
    if(!HasCompanionSelection(next)&&!explicitEmpties)return Fail(error,"No verified companion selections to capture.");
    Json merged=previous;
    if(!merged.contains(field))merged[field]=Json::array();
    if(!merged[field].is_array())return Fail(error,"Saved companion data requires manual review.");
    const auto before=ProjectCompanionSlots(merged[field],max);
    for(size_t i=0;i<next.size();++i)if(next[i]||(explicitEmpties&(1u<<i))){
        SkillEdit::SetCompanionPayloadSlot(merged[field],i,next[i]);
    }
    const auto after=ProjectCompanionSlots(merged[field],max);
    for(size_t i=0;i<4;i+=2)
        if(after[i]&&after[i]==after[i+1]&&(after[i]!=before[i]||after[i+1]!=before[i+1]))
            return Fail(error,"Captured companion conflicts with a retained slot; edit manually.");
    result=std::move(merged);return true;
}
inline bool ValidPortableGearField(const std::string& field, const Json& value) {
    if (field == "item_id" || field == "stat_id" ||
        field == "rune_id" || field == "sigil_id" || field == "sigil2_id")
        return NonNegativeInteger(value);
    if (field == "infusion_snapshot") return value.is_boolean();
    if (field == "stat_name" || field == "rune" || field == "sigil" ||
        field == "sigil2" || field == "infusion" || field == "weapon_type")
        return value.is_string() && Untrusted::DisplayText(value.get_ref<const std::string&>());
    if (field == "infusion_ids") {
        if (!value.is_array() || value.size()>256) return false;
        for (const auto& id : value) if (!NonNegativeInteger(id)) return false;
    }
    if (field == "infusion_attributes") {
        if (!value.is_array() || value.size()>256) return false;
        for (const auto& name : value) if (!name.is_string() || !Untrusted::DisplayText(name.get_ref<const std::string&>())) return false;
    }
    return true;
}
inline bool ValidatePortablePayload(const std::string& kind,
                                    const Json& data, std::string& error) {
    if (!data.is_object()) return Fail(error, "Component data must be an object.");
    if(kind!="skills"&&data.contains("skills_elite_id"))return Fail(error,"Skills identity belongs to another component.");
    if(kind=="skills"&&(!ValidSkillsIdentity(data)||StoredSkillsProfession(data)=="Revenant"))return Fail(error,"Invalid Skills identity; Revenant uses Stances.");
    for (auto it = data.begin(); it != data.end(); ++it) {
        const auto& field = it.key();
        const auto& value = it.value();
        if (field == "gear") {
            if (!value.is_object() || value.size()>256) return Fail(error, "Gear must be a bounded slot object.");
            for (auto slot = value.begin(); slot != value.end(); ++slot) {
                if (!slot.value().is_object() || !Untrusted::DisplayText(slot.key()))
                    return Fail(error, "Invalid gear slot payload.");
                for (auto part = slot.value().begin(); part != slot.value().end(); ++part)
                    if (!ValidPortableGearField(part.key(), part.value()))
                        return Fail(error, "Invalid gear field: " + part.key());
            }
        } else if (field == "profession" || field == "rune_name" ||
                   field == "relic_name") {
            if (!value.is_string() || !Untrusted::DisplayText(value.get_ref<const std::string&>())) return Fail(error, "Invalid text field: " + field);
        } else if (field == "rune_id" || field == "relic_id" ||
                   field == "infusion_ar_total") {
            if (!NonNegativeInteger(value))
                return Fail(error, "Invalid numeric field: " + field);
        } else if (field == "infusion_summary_present") {
            if (!value.is_boolean())
                return Fail(error, "Invalid infusion-summary flag.");
        } else if (field == "weapons" || field == "pets" ||
                   field == "legend_codes") {
            if (!value.is_array() || value.size()>256)
                return Fail(error, "Invalid build array: " + field);
            for (size_t i=0;i<value.size();++i){
                const auto& number=value[i];
                if(NonNegativeInteger(number))continue;
                if(field!="weapons"&&i<4&&number.is_null())continue;
                if(field=="legend_codes"&&i<4&&number.is_string()){
                    const auto& id=number.get_ref<const std::string&>();
                    if(!id.empty()&&id.size()<=256&&Untrusted::DisplayText(id))continue;
                }
                return Fail(error, "Invalid build array entry: " + field);
            }
        } else if (field == "specializations") {
            if (!value.is_array() || value.size()>16)
                return Fail(error, "Invalid specialization array.");
            for (const auto& spec : value) {
                if (!spec.is_object()) return Fail(error, "Invalid specialization.");
                if (spec.contains("id") && !NonNegativeInteger(spec["id"]))
                    return Fail(error, "Invalid specialization ID.");
                if (spec.contains("traits")) {
                    if (!spec["traits"].is_array() || spec["traits"].size()>16)
                        return Fail(error, "Traits must be an array.");
                    for (const auto& trait : spec["traits"])
                        if (!trait.is_number_integer())
                            return Fail(error, "Invalid trait selection.");
                }
            }
        } else if (field == "rev_stance_archive" || field == "rev_unresolved" || field == "rev_second_skills" || field == "rev_second_aquatic_skills") {
            if(kind!="legends"||!SkillEdit::ValidStanceArchive(data))return Fail(error,"Invalid contextual Stances evidence.");
        } else if (field == "rev_active_palettes") {
            if(!value.is_array()||value.size()!=10)return Fail(error,"Invalid active legend palette evidence.");
            for(const auto& row:value){
                if(!row.is_array()||row.size()!=5)return Fail(error,"Invalid active legend palette evidence row.");
                for(const auto& entry:row)if(!NonNegativeInteger(entry))return Fail(error,"Invalid active legend palette evidence value.");
                if(row[0].get<uint64_t>()>UINT16_MAX||row[2].get<uint64_t>()>256||
                   row[3].get<uint64_t>()>256||row[4].get<uint64_t>()>UINT8_MAX||
                   (row[0]==0&&row[1]!=0)||((row[2]==256||row[3]==256)&&row[1]!=0))return Fail(error,"Invalid active legend palette evidence range.");
            }
        } else if (field == "rev_inactive_context") {
            if(!SkillEdit::ParseInactiveLegendContext(value))return Fail(error,"Invalid inactive legend context.");
        } else if (field == "inactive_rev_skills") {
            if(!value.is_array()||value.size()!=6)return Fail(error,"Invalid inactive legend palette array.");
            for(const auto& palette:value){
                uint32_t id=0;
                if(!ReadItemId(palette,id)||id>UINT16_MAX)return Fail(error,"Invalid inactive legend palette ID.");
            }
        } else if (field == "skills" || field == "aquatic_skills") {
            if (!value.is_object()) return Fail(error, "Skill bar must be an object.");
            for (const auto& skillType : {"heal", "elite"})
                if (value.contains(skillType) && !NonNegativeInteger(value[skillType]))
                    return Fail(error, "Invalid skill ID.");
            if (value.contains("utilities")) {
                if (!value["utilities"].is_array() || value["utilities"].size()>32)
                    return Fail(error, "Utilities must be an array.");
                for (const auto& skill : value["utilities"])
                    if (!NonNegativeInteger(skill)&&!(kind=="legends"&&skill.is_null()))
                        return Fail(error, "Invalid utility skill ID.");
            }
        } else if (field == "infusion_totals") {
            if (!value.is_array() || value.size()>256) return Fail(error, "Invalid infusion totals array.");
            for (const auto& req : value) {
                if (!req.is_object()) return Fail(error, "Invalid infusion requirement.");
                if (req.contains("item_id") && !NonNegativeInteger(req["item_id"]))
                    return Fail(error, "Invalid infusion requirement ID.");
                if (req.contains("count") && (!NonNegativeInteger(req["count"]) || req["count"].get<uint64_t>()>1024))
                    return Fail(error, "Invalid infusion count.");
                if (req.contains("attribute") && !req["attribute"].is_string())
                    return Fail(error, "Invalid infusion attribute.");
            }
        } else if (field == "infusion_stat_totals") {
            if (!value.is_object()) return Fail(error, "Infusion stats must be an object.");
            for (auto attr = value.begin(); attr != value.end(); ++attr)
                if (!NonNegativeInteger(attr.value()))
                    return Fail(error, "Invalid infusion stat total.");
        }
    }
    return true;
}

inline bool ImportComponent(const Json& input, std::string& kind,
                            Component& component, std::string& error) {
    error.clear();
    if (!input.is_object() || !input.contains("format") ||
        !input.at("format").is_string() ||
        input.at("format").get<std::string>() != kComponentFormat ||
        !input.contains("version") || !input.at("version").is_number_integer() ||
        input.at("version").get<int>() != kComponentVersion ||
        !input.contains("kind") || !input.at("kind").is_string() ||
        !input.contains("name") || !input.at("name").is_string() ||
        !input.contains("data") || !input.at("data").is_object())
        return Fail(error, "Not a supported component export.");
    const std::string parsedKind = input.at("kind").get<std::string>();
    if (!IsKind(parsedKind) || input.at("name").get<std::string>().empty() ||
        !Untrusted::DisplayText(input.at("name").get_ref<const std::string&>()))
        return Fail(error, "Invalid component type or name.");
    const Json& data = input.at("data");
    if(parsedKind=="base_build"&&!ValidateImportedBaseProfession(data,error))return false;
    // A v3 component owns only its root fields. This makes exported pieces
    // assignable without causing duplicate root ownership during Resolve().
    for (auto it = data.begin(); it != data.end(); ++it) {
        if (it.key() == "gear") {
            if (!it.value().is_object())
                return Fail(error, "Gear fields must form a slot object.");
            for (auto slot = it.value().begin(); slot != it.value().end(); ++slot) {
                const bool water=EquipmentChoice::IsAquaticGearSlot(slot.key());
                if(water!=(parsedKind=="aquatic"))
                    return Fail(error,"Equipment slot belongs to another component.");
                if (parsedKind != "runes" && parsedKind != "sigils" &&
                    parsedKind != "infusions" && SlotKind(slot.key()) != parsedKind)
                    return Fail(error, "Equipment slot belongs to another component.");
                if (!slot.value().is_object())
                    return Fail(error, "Gear slot must contain named fields.");
                for (auto field = slot.value().begin(); field != slot.value().end(); ++field) {
                    const std::string upgrade = UpgradeKind(field.key());
                    if (upgrade.empty()) {
                        if (parsedKind == "runes" || parsedKind == "sigils" ||
                            parsedKind == "infusions")
                            return Fail(error, "Physical equipment field in upgrade component.");
                    } else if (upgrade != parsedKind && parsedKind!="aquatic")
                        return Fail(error, "Upgrade field belongs to another component.");
                }
            }
        } else {
            auto owner = RootOwnership().find(it.key());
            const auto expected=owner==RootOwnership().end()?std::string{}:
                (parsedKind=="base_build"?RootFieldOwner(it.key(),data):
                  parsedKind=="legends"&&owner->second=="skills"?"legends":owner->second);
            if (!expected.empty() && expected != parsedKind && !(parsedKind=="skills"&&it.key()=="profession"))
                return Fail(error, "Field belongs to another component: " + it.key());
        }
    }
    if (!ValidatePortablePayload(parsedKind, data, error)) return false;
    kind = parsedKind;
    Component parsed{"",input.at("name").get<std::string>(),data};
    if(!DecodeNameOrigin(input,parsed.nameOrigin))return Fail(error,"Invalid component name provenance.");
    component=std::move(parsed);
    return true;
}

// Single-Loadout portable interchange. Embedded components have no library
// identity; importing always creates new independent component IDs, preventing
// accidental edits to an unrelated existing shared component.
constexpr const char* kPortableLoadoutFormat = "alter_ego_portable_loadout";
constexpr int kPortableLoadoutVersion = 4;
inline bool ExportPortableLoadout(const Document& doc, const std::string& id,
                                  Json& packet, std::string& error) {
    if (!Validate(doc, error)) return false;
    const auto it = std::find_if(doc.loadouts.begin(), doc.loadouts.end(),
        [&](const Loadout& item){ return item.id == id; });
    if (it == doc.loadouts.end()) return Fail(error, "Loadout not found.");
    Json components = Json::object();
    for (const auto& [kind, ref] : EffectiveRefs(doc,*it)) {
        const Component* part = Find(doc, kind, ref);
        if (!part) return Fail(error, "Loadout references an unavailable component.");
        components[kind] = {{"name", part->name}, {"data", part->data}};
        EncodeNameOrigin(components[kind],part->nameOrigin);
    }
    packet = Json{{"format", kPortableLoadoutFormat},
                  {"version", kPortableLoadoutVersion},
                  {"metadata", it->metadata},
                  {"components", components},
                  {"fashion_id", it->fashion_id}};
    if(const auto* set=FindEquipmentSet(doc,it->equipment_set_id)) {
        packet["equipment_set_name"]=set->name;
        packet["equipment_set_kinds"]=Json::array();
        for(const auto& [kind,id]:set->refs)packet["equipment_set_kinds"].push_back(kind);
    }
    return true;
}

// Transactional mutation utilities, shared by the future UI and the
// compatibility adapter. Existing component updates are intentionally shared.
inline bool Transaction(Document& doc,
    const std::function<bool(Document&,std::string&)>& operation, std::string& error) {
    error.clear();
    Document next = doc;
    if (!operation(next, error) || !Validate(next, error)) return false;
    doc = std::move(next);
    return true;
}
inline bool ImportPortableLoadout(Document& doc, const Json& packet,
                                  const std::string& newId, std::string& error,
                                  const SkillEliteContextLookup& context={}) {
    if (!packet.is_object() || !packet.contains("format") ||
        !packet["format"].is_string() ||
        packet["format"].get<std::string>() != kPortableLoadoutFormat ||
        !packet.contains("version") || !packet["version"].is_number_integer() ||
        packet["version"].get<int>() != kPortableLoadoutVersion ||
        !packet.contains("metadata") || !packet["metadata"].is_object() ||
        !packet.contains("components") || !packet["components"].is_object() ||
        newId.empty())
        return Fail(error, "Unsupported or incomplete portable Loadout.");
    if(!Untrusted::LoadoutMetadata(packet.at("metadata")))
        return Fail(error,"Invalid portable Loadout metadata.");
    // Parse completely before transaction. A malformed component must leave
    // both references and source library untouched.
    std::map<std::string, Component> imported;
    for (auto it = packet["components"].begin();
         it != packet["components"].end(); ++it) {
        if (!IsKind(it.key()) || !it.value().is_object() ||
            !it.value().contains("name") ||
            !it.value().contains("data"))
            return Fail(error, "Invalid embedded component.");
        std::string kind;
        Component part;
        Json embedded={{"format",kComponentFormat},{"version",kComponentVersion},
            {"kind",it.key()},{"name",it.value()["name"]},{"data",it.value()["data"]}};
        if(it.value().contains("name_origin"))embedded["name_origin"]=it.value()["name_origin"];
        if(!ImportComponent(embedded,kind,part,error))return false;
        imported[kind] = std::move(part);
    }
    if (!imported.count("base_build"))
        return Fail(error,"Portable Loadout requires Base Build.");
    const auto importedProfession=imported.at("base_build").data.value("profession",std::string());
    if(importedProfession=="Revenant"?(!imported.count("legends")||imported.count("skills")):!imported.count("skills"))
        return Fail(error,"Portable Loadout requires the profession's skill-selection component.");
    const auto fashion = packet.find("fashion_id");
    if (fashion != packet.end() && !fashion->is_string())
        return Fail(error, "Invalid optional Fashion reference.");
    return Transaction(doc, [&](Document& next, std::string& err) {
        if (FindLoadout(next, newId))
            return Fail(err, "New Loadout ID is already in use.");
        Loadout loadout;
        loadout.id = newId;
        loadout.metadata = packet["metadata"];
        loadout.metadata["id"] = newId;
        loadout.fashion_id = fashion == packet.end()
            ? std::string() : fashion->get<std::string>();
        const auto profession = imported.at("base_build").data.value("profession", std::string());
        const auto base=imported.at("base_build").data;
        const auto legends=imported.count("legends")?imported.at("legends").data.value("legend_codes",Json::array()):Json::array();
        if(imported.count("skills")){
            auto& skillData=imported.at("skills").data;
            if(!skillData.contains("profession")&&ProfessionMetadata::Code(profession))skillData["profession"]=profession;
            QualifySkillsFromBase(skillData,base,context);
        }
        const auto elite=BaseElite(base,context);
        for (auto& [kind, part] : imported) {
            // Preserve anomalous or incomplete imported evidence privately;
            // neither missing nor contradictory ownership authorizes reuse.
            const bool mayReuse=kind!="skills"||!context||
                (elite&&StoredSkillsElite(part.data)==elite);
            if (const auto* match = mayReuse?ReusableForLoadout(next, kind, part.data, profession,&base,legends,context):nullptr) {
                loadout.refs[kind] = match->id;
                continue;
            }
            std::string componentId = kind + ":" + newId;
            unsigned sequence = 1;
            while (Find(next, kind, componentId))
                componentId = kind + ":" + newId + ":" +
                              std::to_string(sequence++);
            part.id = componentId;
            part.name = UniqueComponentName(next, kind, part.name);
            next.components[kind].push_back(std::move(part));
            loadout.refs[kind] = componentId;
        }
        if(packet.contains("equipment_set_name")) {
            if(!packet.at("equipment_set_name").is_string()||packet.at("equipment_set_name").get<std::string>().empty()||
               !Untrusted::DisplayText(packet.at("equipment_set_name").get_ref<const std::string&>()))
                return Fail(err,"Invalid portable equipment set name.");
            EquipmentSet set{"equipment-set:"+newId,packet.at("equipment_set_name").get<std::string>(),{}};
            for(unsigned n=1;FindEquipmentSet(next,set.id);++n)set.id="equipment-set:"+newId+":"+std::to_string(n);
            if(!packet.contains("equipment_set_kinds")||!packet.at("equipment_set_kinds").is_array())
                return Fail(err,"Missing portable equipment set membership.");
            for(const auto& value:packet.at("equipment_set_kinds")) {
                if(!value.is_string())return Fail(err,"Invalid portable set category.");
                const auto kind=value.get<std::string>();
                auto ref=loadout.refs.find(kind);
                if(!IsEquipmentKind(kind)||ref==loadout.refs.end())return Fail(err,"Invalid or duplicate portable set category.");
                set.refs.insert(*ref);loadout.refs.erase(ref);
            }
            loadout.equipment_set_id=set.id;
            next.equipment_sets.push_back(std::move(set));
        }
        next.loadouts.push_back(std::move(loadout));
        return true;
    }, error);
}

inline std::string ProfessionOf(const Document& doc, const Loadout& loadout) {
    const auto ref = loadout.refs.find("base_build");
    if (ref == loadout.refs.end()) return {};
    const auto* part = Find(doc, "base_build", ref->second);
    return part ? part->data.value("profession", std::string()) : std::string();
}

inline bool AssignCompatible(const Document& doc, const Loadout& target,
                             const std::string& kind, const std::string& id,
                             std::string& error) {
    if(!KindApplies(kind,ProfessionOf(doc,target)))return Fail(error,"Component belongs to another profession.");
    if(IsCompanionKind(kind))return true;
    if (kind != "base_build" && kind != "skills") return true;
    const auto* incoming = Find(doc, kind, id);
    if (!incoming) return Fail(error, "Component does not exist.");
    const std::string targetProfession = ProfessionOf(doc, target);
    if (kind == "base_build") {
        const std::string incomingProfession =
            incoming->data.value("profession", std::string());
        if (!targetProfession.empty() &&
            incomingProfession != targetProfession)
            return Fail(error, "Cannot assign a Base Build from another profession.");
    } else if (!targetProfession.empty()) {
        const auto context=SkillsOwnerEvidence(doc,id);
        if(context.conflict||context.incomplete||context.profession.empty())
            return Fail(error,"Resolve the Skills profession before assignment.");
        if(context.profession!=targetProfession)
            return Fail(error,"Skills component belongs to another profession.");
    }
    return true;
}

inline bool Assign(Document& doc, const std::string& loadoutId,
                   const std::string& kind, const std::string& id,
                   std::string& error) {
    return Transaction(doc, [&](Document& next, std::string& err) {
        auto* item = FindLoadout(next, loadoutId);
        if (!item || !IsKind(kind) || !Find(next, kind, id))
            return Fail(err, "Loadout or component not found.");
        if(SetOwns(next,*item,kind))return Fail(err,"Edit the linked equipment set to assign this category.");
        if (!AssignCompatible(next, *item, kind, id, err)) return false;
        item->refs[kind] = id;
        return true;
    }, error);
}
inline bool BaseProfessionEditAllowed(const Document& doc,const std::string& id,
        const Json& previous,const Json& draft,std::string& error){
    const auto before=previous.find("profession"),after=draft.find("profession");
    if(before!=previous.end()&&!before->is_string())
        return after!=draft.end()&&*after==*before ? true : Fail(error,"Unresolved Base Build profession cannot change without verified recovery.");
    const auto old=previous.value("profession",std::string());
    if(after!=draft.end()&&!after->is_string())return Fail(error,"Invalid Base Build profession.");
    const auto next=draft.value("profession",std::string());
    if(old==next)return true;
    if(!old.empty())return Fail(error,"Cannot change saved Base Build profession.");
    if(!ProfessionMetadata::Code(next))return Fail(error,"Choose a canonical Base Build profession.");
    for(const auto& loadout:doc.loadouts){
        const auto ref=loadout.refs.find("base_build");
        if(ref!=loadout.refs.end()&&ref->second==id)return Fail(error,"Cannot change profession of a referenced Base Build.");
    }
    return true;
}
inline bool UpdateShared(Document& doc, const std::string& kind,
                         const std::string& id, const Json& data,
                         std::string& error) {
    return Transaction(doc, [&](Document& next, std::string& err) {
        auto* item = Find(next, kind, id);
        if (!item || !data.is_object()) return Fail(err, "Invalid shared component.");
        if(kind=="base_build"&&!BaseProfessionEditAllowed(next,id,item->data,data,err))return false;
        Json replacement=data;
        if(kind=="skills"&&!PreserveSkillsProfession(item->data,replacement,err))return false;
        item->data = std::move(replacement);
        return true;
    }, error);
}
// A captured skill bar is profession-specific. Verify stored identity and ALL current users before
// replacing an existing shared component from live character data.
inline bool CaptureProfessionCompatible(const Document& doc,
                                         const std::string& kind,
                                         const std::string& id,
                                         const std::string& profession,
                                         std::string& error) {
    if(!KindApplies(kind,profession))return Fail(error,"Captured profession is not compatible with this component.");
    if(IsCompanionKind(kind))return true;
    if (kind != "base_build" && kind != "skills") return true;
    if (profession.empty()) return Fail(error, "Captured profession is unknown.");
    const auto* target = Find(doc, kind, id);
    if (!target) return Fail(error, "Target component does not exist.");
    if (kind == "base_build" || kind=="skills") {
        const std::string prior = target->data.value("profession", std::string());
        if (!prior.empty() && prior != profession)
            return Fail(error, "Captured profession differs from saved component profession.");
    }
    for (const auto& loadout : doc.loadouts) {
        const auto ref = loadout.refs.find(kind);
        if (ref == loadout.refs.end() || ref->second != id) continue;
        const auto baseRef = loadout.refs.find("base_build");
        if (baseRef == loadout.refs.end()) continue;
        const auto* base = Find(doc, "base_build", baseRef->second);
        if (!base) continue;
        const std::string expected = base->data.value("profession", std::string());
        if (!expected.empty() && expected != profession)
            return Fail(error,
                "Captured profession differs from a Loadout using this component.");
    }
    return true;
}

// Live data is authoritative. Only the *destination* saved owner is
// checked here; do not query catalog eligibility for reported skill IDs.
// Exact third-spec identity also works when public specialization metadata
// is unavailable. Verified equivalent core contexts can share ordinary Skills.
inline bool CapturedOwnerContextMatches(const Json& captureBase,const Json& savedBase,
    const SkillEliteContextLookup& context={}){
    const auto profession=captureBase.value("profession",std::string());
    if(profession.empty()||savedBase.value("profession",std::string())!=profession)return false;
    const auto a=SkillEdit::ThirdSpecialization(captureBase),b=SkillEdit::ThirdSpecialization(savedBase);
    if(a&&a==b)return true;
    const auto left=BaseElite(captureBase,context),right=BaseElite(savedBase,context);
    return left&&right&&*left==*right;
}
inline bool ValidateCapturedSkillsReplacement(const Document& doc,const std::string& id,const Json& captured,
    const Json& captureBase,const SkillEliteContextLookup& context,std::string& error){
    const auto* previous=Find(doc,"skills",id);
    if(!previous)return Fail(error,"Skills component not found.");
    const auto profession=StoredSkillsProfession(captured);
    const auto elite=StoredSkillsElite(captured),priorElite=StoredSkillsElite(previous->data);
    if(profession.empty()||StoredSkillsProfession(previous->data)!=profession||
        (elite&&priorElite&&*elite!=*priorElite))
        return Fail(error,"Captured Skills belong to a different saved component context.");
    for(const auto& owner:doc.loadouts){
        if(DirectComponent(doc,owner,"skills")!=previous)continue;
        const auto* base=DirectComponent(doc,owner,"base_build");
        if(!base||!CapturedOwnerContextMatches(captureBase,base->data,context))
            return Fail(error,"Loadout '"+owner.metadata.value("name",owner.id)+"': captured Skills belong to a different owner context.");
    }
    return true;
}
inline bool ValidateCapturedStancesReplacement(const Document& doc,const std::string& id,
    const Json& captured,const Json& replacement,const Json& captureBase,std::string& error){
    const auto* previous=Find(doc,"legends",id);
    if(!previous)return Fail(error,"Stances component not found.");
    // Never splice old pair choices into a newly retrieved bar.
    if(SkillEdit::StancePayload(captured)!=SkillEdit::StancePayload(replacement))
        return Fail(error,"Captured Stances must retain their reported configuration.");
    const auto third=SkillEdit::ThirdSpecialization(captureBase);
    for(const auto& owner:doc.loadouts){
        if(DirectComponent(doc,owner,"legends")!=previous)continue;
        const auto* base=DirectComponent(doc,owner,"base_build");
        if(!base||base->data.value("profession",std::string())!="Revenant"||
            SkillEdit::ThirdSpecialization(base->data)!=third)
            return Fail(error,"Loadout '"+owner.metadata.value("name",owner.id)+"': captured Stances belong to a different owner context.");
    }
    return true;
}

// A live character snapshot may not know third-party/custom component fields.
// Replace recorded fields, but retain only *unknown* root/gear extensions.
// Known equipment or upgrade fields omitted by a new capture are intentionally
// removed; they must not masquerade as current installed items.
inline Json ReplaceCapturedFieldsPreservingExtensions(const Json& previous,
                                                      const Json& captured) {
    if (!previous.is_object() || !captured.is_object()) return captured;
    Json result = captured;
    for (auto it = previous.begin(); it != previous.end(); ++it) {
        if (it.key() == "gear" && it.value().is_object()) {
            for (auto slot = it.value().begin(); slot != it.value().end(); ++slot) {
                if (!slot.value().is_object()) continue;
                for (auto field = slot.value().begin();
                     field != slot.value().end(); ++field) {
                    static const std::set<std::string> knownFields = {
                        "item_id", "infusion_snapshot", "infusion_ids",
                        "infusion_attributes", "stat_id", "stat_name",
                        "rune", "rune_id", "sigil", "sigil_id",
                        "sigil2", "sigil2_id", "infusion", "weapon_type"
                    };
                    if (knownFields.count(field.key())) continue;
                    if (!result.contains("gear")) result["gear"] = Json::object();
                    if (!result["gear"].contains(slot.key()))
                        result["gear"][slot.key()] = Json::object();
                    if (result["gear"][slot.key()].is_object() &&
                        !result["gear"][slot.key()].contains(field.key()))
                        result["gear"][slot.key()][field.key()] = field.value();
                }
            }
        } else if ((!RootOwnership().count(it.key())||it.key()=="inactive_rev_skills"||it.key()=="rev_inactive_context"||it.key()=="rev_active_palettes") &&
                   !result.contains(it.key())) {
            result[it.key()] = it.value();
        }
    }
    return result;
}

// Retire old evidence on changed typed slots and confirmed clears. A
// captured unresolved API role is positive evidence, not an omission:
// replace only its physical row with the new qualified evidence.
inline void MergeCapturedRevenantSkillEvidence(const Json& previous,Json& replacement,
    uint8_t landEmpty,uint8_t waterEmpty,
    const std::optional<RevenantActivePaletteEvidence>& captured=std::nullopt){
    auto evidence=SkillEdit::ReadPaletteEvidence(previous);
    if(!evidence&&!captured)return;
    if(!evidence)evidence=RevenantActivePaletteEvidence{};
    for(int env=0;env<2;++env){
        const char* key=env?"aquatic_skills":"skills";
        const auto before=SkillEdit::JsonDisplayBar(previous.value(key,Json::object()));
        const auto after=SkillEdit::JsonDisplayBar(replacement.value(key,Json::object()));
        SkillEdit::RetirePaletteEdits(evidence,env!=0,before,after,env?waterEmpty:landEmpty);
        if(captured)for(size_t i=0;i<5;++i){
            const auto& row=(*captured)[env*5+i];
            if(row[0]&&row[1]==after[i].id)(*evidence)[env*5+i]=row;
        }
    }
    replacement["rev_active_palettes"]=*evidence;
}

// Rename and edit together, with one validation/commit. A failure cannot
// leave the component's name and payload at different revisions.
inline bool UpdateSharedNamed(Document& doc, const std::string& kind,
                              const std::string& id, const std::string& name,
                              const Json& data, std::string& error) {
    return Transaction(doc, [&](Document& next, std::string& err) {
        auto* item = Find(next, kind, id);
        if (!item || name.empty() || !data.is_object())
            return Fail(err, "Invalid shared component name or payload.");
        if(kind=="base_build"&&!BaseProfessionEditAllowed(next,id,item->data,data,err))return false;
        if (ComponentNameKey(name) != ComponentNameKey(item->name) &&
            !ComponentNameAvailable(next, kind, name, id))
            return Fail(err, "A component with this name already exists.");
        if(item->name!=name)item->nameOrigin=NameOrigin::Manual;
        item->name = name;
        Json replacement=data;
        if(kind=="skills"&&!PreserveSkillsProfession(item->data,replacement,err))return false;
        item->data = std::move(replacement);
        return true;
    }, error);
}
inline bool CopyForLoadout(Document& doc, const std::string& loadoutId,
                          const std::string& kind, const std::string& id,
                          const std::string& name, std::string& error) {
    return Transaction(doc, [&](Document& next, std::string& err) {
        auto* item = FindLoadout(next, loadoutId);
        if (!item || !IsKind(kind) || !item->refs.count(kind) ||
            id.empty() || Find(next, kind, id))
            return Fail(err, "Cannot copy component for this Loadout.");
        const auto* source = Find(next, kind, item->refs.at(kind));
        if (!source) return Fail(err, "Original component missing.");
        Component copied = *source;
        copied.id = id;
        copied.name = UniqueComponentName(next, kind, name);
        copied.nameOrigin=NameOrigin::Manual;
        next.components[kind].push_back(std::move(copied));
        item->refs[kind] = id;
        return true;
    }, error);
}
// Copy & Edit is a single, cancellable action. The UI prepares the draft
// without changing the original graph, and only this transaction creates the
// new component and switches the one Loadout's reference.
inline bool CopyEditedForLoadout(Document& doc, const std::string& loadoutId,
                                 const std::string& kind, const std::string& newId,
                                 const std::string& name, const Json& editedData,
                                 std::string& error,
                                 const std::string& expectedSourceId = {}) {
    return Transaction(doc, [&](Document& next, std::string& err) {
        auto* loadout = FindLoadout(next, loadoutId);
        if (!loadout || !IsKind(kind) || !loadout->refs.count(kind) ||
            newId.empty() || name.empty() || !editedData.is_object() ||
            Find(next, kind, newId))
            return Fail(err, "Invalid private component request.");
        if (!expectedSourceId.empty() &&
            loadout->refs.at(kind) != expectedSourceId)
            return Fail(err, "The Loadout component changed while the private editor was open.");
        const auto* source = Find(next, kind, loadout->refs.at(kind));
        if (!source) return Fail(err, "Original component no longer exists.");
        // Do not change the owning Loadout's profession behind the
        // existing Skills reference, even in a private component copy.
        if (kind == "base_build" &&
            source->data.value("profession", std::string()) !=
            editedData.value("profession", std::string()))
            return Fail(err, "Cannot change profession of a referenced Base Build.");
        Component copy = *source;
        copy.id = newId;
        copy.name = UniqueComponentName(next, kind, name);
        copy.nameOrigin=NameOrigin::Manual;
        copy.data = editedData;
        if(kind=="skills"&&!PreserveSkillsProfession(source->data,copy.data,err))return false;
        next.components[kind].push_back(std::move(copy));
        loadout->refs[kind] = newId;
        return true;
    }, error);
}

inline bool LinkFashion(Document& doc, const std::string& loadoutId,
                        const std::string& fashionId, std::string& error) {
    return Transaction(doc, [&](Document& next, std::string& err) {
        auto* item = FindLoadout(next, loadoutId);
        if (!item) return Fail(err, "Loadout not found.");
        // Fashion Library is a separate store. Missing appearance is handled
        // in UI as an unresolved optional reference; don't erase a user ID.
        item->fashion_id = fashionId;
        return true;
    }, error);
}
inline bool RemoveLoadout(Document& doc, const std::string& id, std::string& error) {
    return Transaction(doc, [&](Document& next, std::string& err) {
        auto it = std::find_if(next.loadouts.begin(), next.loadouts.end(),
            [&](const Loadout& value) { return value.id == id; });
        if (it == next.loadouts.end()) return Fail(err, "Loadout not found.");
        next.loadouts.erase(it); // Never delete reusable referenced components.
        return true;
    }, error);
}
inline bool RemoveUnreferenced(Document& doc, const std::string& kind,
                              const std::string& id, std::string& error) {
    return Transaction(doc, [&](Document& next, std::string& err) {
        if (!IsKind(kind)) return Fail(err, "Unknown component category.");
        for (const auto& item : next.loadouts)
            if (item.refs.count(kind) && item.refs.at(kind) == id)
                return Fail(err, "Cannot remove a component still in use.");
        for(const auto& set:next.equipment_sets)
            if(set.refs.count(kind)&&set.refs.at(kind)==id)
                return Fail(err,"Cannot remove a component used by an equipment set.");
        auto& list = next.components[kind];
        auto it = std::find_if(list.begin(), list.end(),
            [&](const Component& component) { return component.id == id; });
        if (it == list.end()) return Fail(err, "Component not found.");
        list.erase(it);
        return true;
    }, error);
}

// Reconcile a legacy UI view into a detached v3 document. Unmodified shared
// references remain shared. An old monolithic editor changing only one Loadout
// creates a private component automatically rather than changing its peers.
// Keep unrecognized fields from newer/foreign legacy formats when an older
// UI changes an otherwise supported SavedBuild. Known optional keys may be
// intentionally removed, so only unknown keys are inherited.
inline const std::set<std::string>& KnownLegacyKeys() {
    static const std::set<std::string> keys = {
        "id", "name", "source_character", "source_identity", "source_url", "import_warning",
        "chat_link", "ae2_code", "profession", "game_mode", "game_modes",
        "notes", "created", "specializations", "skills", "aquatic_skills",
        "pets", "legend_codes", "inactive_rev_skills", "rev_inactive_context", "rev_active_palettes", "rev_stance_archive", "rev_unresolved", "rev_second_skills", "rev_second_aquatic_skills", "weapons", "gear", "infusion_totals",
        "infusion_summary_present", "infusion_ar_total", "infusion_stat_totals",
        "rune_name", "rune_id", "relic_name", "relic_id"
    };
    return keys;
}
inline Json PreserveUnknown(const Json& prior, const Json& edited) {
    Json result = edited;
    for (auto it = prior.begin(); it != prior.end(); ++it) {
        if (!KnownLegacyKeys().count(it.key()) && !result.contains(it.key()))
            result[it.key()] = it.value();
    }
    if (prior.contains("gear") && prior.at("gear").is_object() &&
        result.contains("gear") && result.at("gear").is_object()) {
        for (auto slot = result["gear"].begin(); slot != result["gear"].end(); ++slot) {
            if (!slot.value().is_object() ||
                !prior.at("gear").contains(slot.key()) ||
                !prior.at("gear")[slot.key()].is_object()) continue;
            for (auto field = prior.at("gear")[slot.key()].begin();
                 field != prior.at("gear")[slot.key()].end(); ++field) {
                const std::string& key = field.key();
                static const std::set<std::string> gearFields = {
                    "item_id", "infusion_snapshot", "infusion_ids",
                    "infusion_attributes", "stat_id", "stat_name",
                    "rune", "rune_id", "sigil", "sigil_id",
                    "sigil2", "sigil2_id", "infusion", "weapon_type"
                };
                if (!gearFields.count(key) && !slot.value().contains(key))
                    slot.value()[key] = field.value();
            }
        }
    }
    return result;
}

inline bool Reconcile(const Document& original, const Json& legacy,
                      Document& output, std::string& error,
                      const ComponentNameLookup& lookup = {}) {
    if (!Validate(original, error)) return false;
    Document next = original;
    if (!legacy.is_object() || !legacy.contains("builds") ||
        !legacy.at("builds").is_array())
        return Fail(error, "Reconcile requires a builds array.");
    std::set<std::string> seen;
    std::vector<Loadout> order;
    Json expected = Json::array();
    for (const auto& raw : legacy.at("builds")) {
        const auto* preceding = (raw.is_object() && raw.contains("id") && raw.at("id").is_string())
            ? FindLoadout(next, raw.at("id").get<std::string>()) : nullptr;
        Json previous;
        if (preceding && !Resolve(next, *preceding, previous, error)) return false;
        const Json item = preceding ? PreserveUnknown(previous, raw) : raw;
        expected.push_back(item);
        if (!item.is_object() || !item.contains("id") ||
            !item.at("id").is_string() || item.at("id").get<std::string>().empty())
            return Fail(error, "Legacy view has a missing ID.");
        const std::string id = item.at("id").get<std::string>();
        if (!seen.insert(id).second) return Fail(error, "Duplicate Loadout ID.");
        Loadout* existing = FindLoadout(next, id);
        if (!existing) {
            Loadout created;
            created.id = id;
            created.metadata = Metadata(item);
            const auto parts = Split(item);
            for (const auto& [kind, data] : parts) {
                if(!IncludeSplitKind(kind,data,item.value("profession",std::string())))continue;
                std::string componentId = kind + ":" + id;
                unsigned sequence = 1;
                while (Find(next, kind, componentId))
                    componentId = kind + ":" + id + ":" + std::to_string(sequence++);
                if (const auto* match = ReusableForLoadout(next, kind, data,
                        item.value("profession", std::string()))) {
                    created.refs[kind] = match->id;
                    continue;
                }
                next.components[kind].push_back(GeneratedComponent(next,kind,componentId,data,lookup));
                created.refs[kind] = componentId;
            }
            order.push_back(std::move(created));
            continue;
        }
        Loadout updated = *existing;
        updated.metadata = Metadata(item);
        const auto parts = Split(item);
        if(!updated.equipment_set_id.empty()) {
            const auto oldParts=Split(previous);
            for(const auto& [kind,data]:parts)if(SetOwns(next,updated,kind)&&oldParts.at(kind).dump()!=data.dump())
                return Fail(error,"Edit the included category in the equipment set, or detach it first.");
            for(const auto& [kind,ref]:EffectiveRefs(next,updated))if(IsEquipmentKind(kind)) {
                const auto* part=Find(next,kind,ref);
                if(part)for(auto it=part->data.begin();it!=part->data.end();++it)
                    if(it.key()!="gear")updated.metadata.erase(it.key());
            }
        }
        for (const auto& [kind, data] : parts) {
            if(SetOwns(next,updated,kind)||!KindApplies(kind,item.value("profession",std::string())))continue;
            const auto oldRef = updated.refs.find(kind);
            if (oldRef == updated.refs.end()) {
                if(!IncludeSplitKind(kind,data,item.value("profession",std::string())))continue;
                if (const auto* match = ReusableForLoadout(next, kind, data,
                        item.value("profession", std::string()))) {
                    updated.refs[kind] = match->id;
                } else {
                    std::string newId = kind + ":" + id;
                    unsigned sequence = 1;
                    while (Find(next,kind,newId))
                        newId = kind + ":" + id + ":" + std::to_string(sequence++);
                    next.components[kind].push_back(GeneratedComponent(next,kind,newId,data,lookup));
                    updated.refs[kind] = newId;
                }
                continue;
            }
            const std::string ref = oldRef->second;
            Component* previous = Find(next, kind, ref);
            if (!previous) return Fail(error, "Missing component during reconciliation.");
            if (previous->data == data) continue;
            if (const auto* match = ReusableForLoadout(next, kind, data,
                    item.value("profession", std::string()))) {
                updated.refs[kind] = match->id;
                continue;
            }

            unsigned users = 0;
            for (const auto& use : original.loadouts)
                if (use.refs.count(kind) && use.refs.at(kind) == ref) ++users;
            // A newly created Loadout earlier in this reconciliation may
            // already reference this component. Never mutate its snapshot.
            for (const auto& use : order)
                if (use.refs.count(kind) && use.refs.at(kind) == ref &&
                    std::none_of(original.loadouts.begin(), original.loadouts.end(),
                        [&](const Loadout& old) {
                            return old.id == use.id && old.refs.count(kind) &&
                                   old.refs.at(kind) == ref;
                        })) ++users;
            for(const auto& set:original.equipment_sets)
                if(set.refs.count(kind)&&set.refs.at(kind)==ref)++users;
            if (users > 1) {
                std::string privateId = kind + ":" + id;
                unsigned sequence = 1;
                while (Find(next, kind, privateId))
                    privateId = kind + ":" + id + ":" + std::to_string(sequence++);
                next.components[kind].push_back(GeneratedComponent(next,kind,privateId,data,lookup));
                updated.refs[kind] = privateId;
            } else previous->data = data;
        }
        order.push_back(std::move(updated));
    }
    next.loadouts = std::move(order); // User's existing order; leave orphan components.
    if (!Validate(next, error)) return false;
    Json assembled;
    if (!ToLegacy(next, assembled, error) || assembled.at("builds").size() != expected.size())
        return Fail(error, "Compatibility view round-trip mismatch.");
    for (size_t i = 0; i < expected.size(); ++i)
        if (assembled.at("builds")[i].dump() != expected[i].dump())
            return Fail(error, "Compatibility view round-trip mismatch.");
    output = std::move(next);
    return true;
}

// Selective backup import. Replace retains the full imported graph; Merge
// retains existing Loadout IDs, imports new ones, and remaps colliding component
// IDs so an imported item cannot overwrite a user's existing shared component.
inline bool Merge(const Document& current, const Document& incoming,
                  bool replace, Document& output,
                  size_t& added, size_t& skipped, std::string& error,
                  size_t* setsAdded=nullptr,size_t* setsSkipped=nullptr) {
    added = skipped = 0;
    if(setsAdded)*setsAdded=0;
    if(setsSkipped)*setsSkipped=0;
    if (!Validate(current, error) || !Validate(incoming, error)) return false;
    if (replace) {
        added = incoming.loadouts.size();
        if(setsAdded)*setsAdded=incoming.equipment_sets.size();
        output = incoming;
        return true;
    }
    Document merged = current;
    // Same ID/name/content does not establish cross-library Skills ownership.
    // Unresolved specialization records remain independent; explicit core (0)
    // is resolved, not the missing-ownership sentinel.
    std::map<std::string, std::map<std::string,std::string>> remap;
    for (const auto& [kind, list] : incoming.components) {
        for (const auto& incomingPart : list) {
            std::string targetId = incomingPart.id;
            if (const Component* existing = Find(merged, kind, targetId)) {
                bool same=existing->name==incomingPart.name &&
                    existing->data.dump()==incomingPart.data.dump();
                if(same&&kind=="skills") {
                    const auto local=VerifiedSkillsProfession(current,targetId);
                    const auto remote=VerifiedSkillsProfession(incoming,incomingPart.id);
                    const auto elite=StoredSkillsElite(existing->data);
                    same=!local.empty()&&local==remote&&elite&&elite==StoredSkillsElite(incomingPart.data);
                                    }
                if(same&&kind=="legends"&&HasContextualStanceConfiguration(existing->data)){
                    const auto* original=Find(current,kind,targetId);
                    same=original&&RecordedRevenantOwnerGraphsMatch(current,incoming,*original,incomingPart);
                }
                if (!same) {
                    unsigned n = 1;
                    targetId = incomingPart.id + ":import:" + std::to_string(n++);
                    // Reserve every original incoming ID, including those
                    // not processed yet. Distinct imported records must
                    // never collapse into an allocated collision suffix.
                    while (Find(merged, kind, targetId)||Find(incoming,kind,targetId))
                        targetId = incomingPart.id + ":import:" + std::to_string(n++);
                }
            }
            remap[kind][incomingPart.id] = targetId;
            if (!Find(merged, kind, targetId)) {
                Component copy = incomingPart;
                copy.id = targetId;
                merged.components[kind].push_back(std::move(copy));
            }
        }
    }
    std::map<std::string,std::string> setRemap;
    for(auto set:incoming.equipment_sets) {
        for(auto& [kind,id]:set.refs)id=remap.at(kind).at(id);
        const auto original=set.id;
        const auto* existing=FindEquipmentSet(merged,set.id);
        if(existing&&existing->name==set.name&&existing->refs==set.refs) {
            setRemap[original]=set.id;
            if(setsSkipped)++*setsSkipped;
            continue;
        }
        for(unsigned i=1;FindEquipmentSet(merged,set.id)|| (set.id!=original&&FindEquipmentSet(incoming,set.id));++i)
            set.id=original+":import:"+std::to_string(i);
        setRemap[original]=set.id;
        merged.equipment_sets.push_back(std::move(set));
        if(setsAdded)++*setsAdded;
    }
    for (const auto& incomingLoadout : incoming.loadouts) {
        if (FindLoadout(merged, incomingLoadout.id)) {++skipped;continue;}
        Loadout copy = incomingLoadout;
        for (auto& [kind, id] : copy.refs)id = remap.at(kind).at(id);
        if(!copy.equipment_set_id.empty())copy.equipment_set_id=setRemap.at(copy.equipment_set_id);
        merged.loadouts.push_back(std::move(copy));
        ++added;
    }
    if (!Validate(merged, error)) return false;
    output = std::move(merged);
    return true;
}

} } // namespace AlterEgo::Composable
