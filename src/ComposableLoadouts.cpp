#include "SkillEditCore.h"
#include "ComposableLoadouts.h"
#include "BuildCompareCore.h"

namespace AlterEgo::Composable {
const std::array<std::string, 12>& Kinds() {
    static const std::array<std::string, 12> values = {{
        "base_build", "skills", "weapons", "sigils", "armor",
        "runes", "trinkets", "relic", "infusions", "aquatic", "pets", "legends"
    }};
    return values;
}

std::map<std::string,std::string> EffectiveRefs(const Document& doc,const Loadout& loadout) {
    auto refs=loadout.refs;
    if(const auto* set=FindEquipmentSet(doc,loadout.equipment_set_id))
        refs.insert(set->refs.begin(),set->refs.end());
    return refs;
}

std::vector<std::string> EffectiveComponentUsers(const Document& doc,const std::string& kind,const std::string& id) {
    std::vector<std::string> users;
    for(const auto& l:doc.loadouts) {
        const auto refs=EffectiveRefs(doc,l);auto ref=refs.find(kind);
        if(ref!=refs.end()&&ref->second==id)users.push_back(l.id);
    }
    return users;
}

const Component* Find(const Document& doc, const std::string& kind,
                              const std::string& id) {
    auto it = doc.components.find(kind);
    if (it == doc.components.end()) return nullptr;
    for (const auto& item : it->second) if (item.id == id) return &item;
    return nullptr;
}

Component* Find(Document& doc, const std::string& kind,
                       const std::string& id) {
    auto it = doc.components.find(kind);
    if (it == doc.components.end()) return nullptr;
    for (auto& item : it->second) if (item.id == id) return &item;
    return nullptr;
}

bool DuplicateLoadout(Document& doc,const std::string& sourceId,const std::string& newId,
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

std::map<std::string,std::string> FashionUsers(const Document& doc,const std::string& id){
    std::map<std::string,std::string> result;
    if(!id.empty())for(const auto& l:doc.loadouts)
        if(l.fashion_id==id)result.emplace(l.id,l.metadata.value("name",l.id));
    return result;
}

bool ValidateImportedBaseProfessions(const Document& doc,std::string& error) {
    const auto group=doc.components.find("base_build");
    if(group!=doc.components.end())for(const auto& part:group->second)
        if(!ValidateImportedBaseProfession(part.data,error))return false;
    return true;
}

bool Validate(const Document& doc, std::string& error) {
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

InfusionPresence InfusionPayloadPresence(const Json& data) {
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

InfusionMode InfusionReferenceMode(const Document& doc,const std::map<std::string,std::string>& refs) {
    InfusionPresence flags;
    for(const auto& [kind,id]:refs){
        if(kind!="infusions"&&kind!="aquatic")continue;
        const auto* part=Find(doc,kind,id);if(!part)continue;
        const auto partFlags=InfusionPayloadPresence(part->data);
        flags.totals|=partFlags.totals;flags.slots|=partFlags.slots;
    }
    return ResolveInfusionMode(flags.totals,flags.slots);
}

bool ValidateNoNewInfusionConflicts(const Document& before,const Document& after,std::string& error) {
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

std::string SlotKind(const std::string& slot) {
    if(EquipmentChoice::IsAquaticGearSlot(slot)) return "aquatic";
    if (slot.rfind("Weapon", 0) == 0 || slot.rfind("Aquatic", 0) == 0 ||
        slot.rfind("BreatherWeapon", 0) == 0) return "weapons";
    if (slot == "Helm" || slot == "Shoulders" || slot == "Coat" ||
        slot == "Gloves" || slot == "Leggings" || slot == "Boots") return "armor";
    return "trinkets";
}

std::string UpgradeKind(const std::string& key) {
    if (key == "rune" || key == "rune_id") return "runes";
    if (key == "sigil" || key == "sigil_id" || key == "sigil2" ||
        key == "sigil2_id") return "sigils";
    if (key == "infusion" || key == "infusion_ids" ||
        key == "infusion_attributes" || key == "infusion_snapshot")
        return "infusions";
    return {};
}

const std::map<std::string, std::string>& RootOwnership() {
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

std::string RootFieldOwner(const std::string& field,const Json& root) {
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

std::map<std::string, Json> Split(const Json& old,const SkillEliteContextLookup& context) {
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

Json Metadata(const Json& old) {
    Json meta = old;
    for (const auto& [field, kind] : RootOwnership()) {
        (void)kind;
        meta.erase(field);
    }
    meta.erase("gear");
    return meta;
}

const Component* ExactReusableComponent(const Document& doc, const std::string& kind,
                                               const Json& data) {
    // Skills are profession-sensitive; empty placeholders should remain private.
    if (kind == "skills" || (kind=="legends"&&HasContextualStanceConfiguration(data)) || data.empty()) return nullptr;
    auto group = doc.components.find(kind);
    if (group != doc.components.end())
        for (const auto& candidate : group->second)
            if (candidate.data == data) return &candidate;
    return nullptr;
}

Json NormalizeUtilityBar(Json bar) {
    if (!bar.is_object() || !bar.contains("utilities") || !bar["utilities"].is_array()) return bar;
    std::vector<uint32_t> ids;
    for(const auto& value:bar["utilities"]) {
        if(!value.is_number_integer() || value<0 || value>std::numeric_limits<uint32_t>::max())return bar;
        ids.push_back(value.get<uint32_t>());
    }
    bar["utilities"]=CanonicalUtilitySequence(std::move(ids));
    return bar;
}

Json ReuseKey(const std::string& kind, Json data) {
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

const Component* ReusableForLoadout(const Document& doc, const std::string& kind,
                                          const Json& data, const std::string& profession,
                                          const Json* base,const Json& legends,
                                          const SkillEliteContextLookup& context) {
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


bool Transaction(Document& doc,
    const std::function<bool(Document&,std::string&)>& operation, std::string& error) {
    error.clear();
    Document next = doc;
    if (!operation(next, error) || !Validate(next, error)) return false;
    doc = std::move(next);
    return true;
}

std::string ProfessionOf(const Document& doc, const Loadout& loadout) {
    const auto ref = loadout.refs.find("base_build");
    if (ref == loadout.refs.end()) return {};
    const auto* part = Find(doc, "base_build", ref->second);
    return part ? part->data.value("profession", std::string()) : std::string();
}

bool AssignCompatible(const Document& doc, const Loadout& target,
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

bool Assign(Document& doc, const std::string& loadoutId,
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

bool BaseProfessionEditAllowed(const Document& doc,const std::string& id,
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

bool UpdateShared(Document& doc, const std::string& kind,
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

bool UpdateSharedNamed(Document& doc, const std::string& kind,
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

bool CopyForLoadout(Document& doc, const std::string& loadoutId,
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

bool CopyEditedForLoadout(Document& doc, const std::string& loadoutId,
                                 const std::string& kind, const std::string& newId,
                                 const std::string& name, const Json& editedData,
                                 std::string& error,
                                 const std::string& expectedSourceId) {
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

bool LinkFashion(Document& doc, const std::string& loadoutId,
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

bool RemoveLoadout(Document& doc, const std::string& id, std::string& error) {
    return Transaction(doc, [&](Document& next, std::string& err) {
        auto it = std::find_if(next.loadouts.begin(), next.loadouts.end(),
            [&](const Loadout& value) { return value.id == id; });
        if (it == next.loadouts.end()) return Fail(err, "Loadout not found.");
        next.loadouts.erase(it); // Never delete reusable referenced components.
        return true;
    }, error);
}

bool RemoveUnreferenced(Document& doc, const std::vector<std::pair<std::string,std::string>>& targets,
                        std::string& error) {
    if(targets.empty())return Fail(error,"No components selected.");
    return Transaction(doc,[&](Document& next,std::string& err){
        const std::set<std::pair<std::string,std::string>> selected(targets.begin(),targets.end());
        if(selected.size()!=targets.size())return Fail(err,"Duplicate component target.");
        for(const auto& [kind,id]:selected){
            if(!IsKind(kind))return Fail(err,"Unknown component category.");
            if(!Find(next,kind,id))return Fail(err,"Component not found.");
        }
        for(const auto& item:next.loadouts)
            for(const auto& ref:item.refs)
                if(selected.count({ref.first,ref.second}))return Fail(err,"Cannot remove a component still in use.");
        for(const auto& set:next.equipment_sets)
            for(const auto& ref:set.refs)
                if(selected.count({ref.first,ref.second}))return Fail(err,"Cannot remove a component used by an equipment set.");
        for(auto& [kind,list]:next.components)
            list.erase(std::remove_if(list.begin(),list.end(),[&](const Component& component){
                return selected.count({kind,component.id})!=0;
            }),list.end());
        return true;
    },error);
}
bool RemoveUnreferenced(Document& doc,const std::string& kind,const std::string& id,std::string& error){
    return RemoveUnreferenced(doc,{{kind,id}},error);
}

bool Merge(const Document& current, const Document& incoming,
                  bool replace, Document& output,
                  size_t& added, size_t& skipped, std::string& error,
                  size_t* setsAdded,size_t* setsSkipped) {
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
}
