#include "SkillEditCore.h"
#include "ComposableLoadouts.h"

namespace AlterEgo::Composable {
bool SplitLegacy(const Json& legacy, Document& output, std::string& error) {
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

bool Resolve(const Document& doc, const Loadout& loadout,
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

bool ProjectComponentContext(const Document& doc,const Loadout& owner,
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

bool ValidateCurrentCompanionOwnership(const Document& doc,std::string& error){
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

bool ToLegacy(const Document& doc, Json& legacy, std::string& error) {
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

Json ToJson(const Document& doc) {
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

bool ValidateCurrentAquaticOwnership(const Document& doc,std::string& error) {
    for(const auto& [kind,parts]:doc.components)for(const auto& part:parts){
        const auto gear=part.data.find("gear");
        if(gear==part.data.end()||!gear->is_object())continue;
        for(auto slot=gear->begin();slot!=gear->end();++slot)
            if(EquipmentChoice::IsAquaticGearSlot(slot.key())!=(kind=="aquatic"))
                return Fail(error,"Equipment slot belongs to another component.");
    }
    return true;
}

bool FromJson(const Json& input, Document& output, std::string& error) {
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

bool ValidPortableGearField(const std::string& field, const Json& value) {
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

bool ValidatePortablePayload(const std::string& kind,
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

bool ImportComponent(const Json& input, std::string& kind,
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

bool ExportPortableLoadout(const Document& doc, const std::string& id,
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

bool ImportPortableLoadout(Document& doc, const Json& packet,
                                  const std::string& newId, std::string& error,
                                  const SkillEliteContextLookup& context) {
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

} // namespace AlterEgo::Composable
