#include "SkillEditCore.h"
#include "ComposableLoadouts.h"

namespace AlterEgo::Composable {
bool DecodeNameOrigin(const Json& record,NameOrigin& result){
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

void EncodeNameOrigin(Json& record,NameOrigin value){
    switch(value){
    case NameOrigin::Unknown:record.erase("name_origin");break;
    case NameOrigin::Manual:record["name_origin"]="manual";break;
    case NameOrigin::Automatic:record["name_origin"]="automatic";break;
    case NameOrigin::AutomaticPending:record["name_origin"]="automatic_pending";break;
    }
}

std::string SuggestComponentName(const std::string& kind, const Json& data,
                                        const ComponentNameLookup& lookup,bool* missing) {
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
    // Keep common weapon stats once, rather than repeating the same prefix
    // for each distinct weapon. Mixed or unqualified stats retain their labels.
    std::set<std::string> weaponStats;
    bool weaponStatUnspecified=false;
    if (kind == "relic") add(field(data, "relic_name", "relic_id"));
    if (data.contains("gear") && data["gear"].is_object()) {
        for (const auto& slot : data["gear"]) {
            if (kind == "armor" || kind == "trinkets" || kind == "weapons" || kind == "aquatic") {
                std::string stat = field(slot, "stat_name", "stat_id", "stat");
                std::string weapon = kind == "weapons" || kind == "aquatic" ? field(slot, "weapon_type") : "";
                if(kind=="weapons"||kind=="aquatic"){
                    if(!weapon.empty()||!stat.empty()){
                        if(stat.empty()||weapon.empty())weaponStatUnspecified=true;
                        else weaponStats.insert(stat);
                    }
                }
                add(stat.empty() ? weapon : weapon.empty() ? stat : stat + " " + weapon);
            } else if (kind == "runes") add(field(slot, "rune", "rune_id"));
            else if (kind == "sigils") {
                add(field(slot, "sigil", "sigil_id"));
                add(field(slot, "sigil2", "sigil2_id"));
            }
        }
    }
    if (kind == "runes" && names.empty()) add(field(data, "rune_name", "rune_id"));
    if(kind=="infusions"){
        const auto mode=InfusionPayloadMode(data);
        if(mode==InfusionMode::Conflict)return finish("Infusions (mixed requirements)");
        InfusionSummary summary;
        bool flexible=false;
        const auto addItem=[&](InfusionSummary& target,uint32_t id,int count){
            if(!id||count<=0)return;
            const auto value=lookup.infusion?lookup.infusion(id):std::nullopt;
            if(!value||!value->complete){target.complete=false;incomplete=true;return;}
            AccumulateInfusionSummary(target,*value,count);
        };
        const auto numeric=data.find("infusion_stat_totals");
        const auto ar=data.find("infusion_ar_total");
        if((numeric!=data.end()&&numeric->is_object())||(ar!=data.end()&&ar->is_number_integer())){
            if(numeric!=data.end()&&numeric->is_object())for(auto it=numeric->begin();it!=numeric->end();++it)
                if(it.value().is_number_integer()&&it.value()>0&&it.value()<=INT32_MAX)summary.stats[it.key()]=it.value().get<int>();
            if(ar!=data.end()&&ar->is_number_integer()&&*ar>0&&*ar<=INT32_MAX)summary.agonyResistance=ar->get<int>();
        }else if(mode==InfusionMode::Totals){
            const auto entries=data.find("infusion_totals");
            if(entries!=data.end()&&entries->is_array())for(const auto& item:*entries){
                if(!item.is_object()){flexible=true;continue;}
                const auto count=item.find("count"),id=item.find("item_id");
                if(count==item.end()||!count->is_number_integer()||*count<=0||*count>25){flexible=true;continue;}
                const auto attr=item.find("attribute");
                uint32_t value=0;
                if((attr!=item.end()&&(!attr->is_string()||*attr!=""))||id==item.end()||!ReadItemId(*id,value)||!value){flexible=true;continue;}
                addItem(summary,value,count->get<int>());
            }
        }else{
            const auto gear=data.find("gear");
            if(gear!=data.end()&&gear->is_object()){
                const auto configs=InfusionConfigurations([&](const char* key){
                    const auto slot=gear->find(key);
                    return slot!=gear->end()&&slot->is_object()&&InfusionPayloadPresence(Json{{"gear",{{key,*slot}}}}).slots;
                });
                bool first=true;
                for(const auto config:configs){
                    if(config!=InfusionConfiguration::LandA&&config!=InfusionConfiguration::LandB)continue;
                    InfusionSummary current;
                    for(auto slot=gear->begin();slot!=gear->end();++slot){
                        if(!InfusionSlotInConfiguration(slot.key(),config))continue;
                        if(!slot->is_object()){flexible=true;continue;}
                        const auto ids=slot->find("infusion_ids"),attrs=slot->find("infusion_attributes"),legacy=slot->find("infusion");
                        if((ids!=slot->end()&&!ids->is_array())||(attrs!=slot->end()&&!attrs->is_array())){flexible=true;continue;}
                        const size_t n=ids==slot->end()?0:ids->size(),m=attrs==slot->end()?0:attrs->size();
                        if(!n&&!m&&legacy!=slot->end()&&(!legacy->is_string()||*legacy!=""))flexible=true;
                        for(size_t i=0;i<std::max(n,m);++i){
                            if(i<m&&(!(*attrs)[i].is_string()||(*attrs)[i]!="")){flexible=true;continue;}
                            uint32_t id=0;
                            if(i<n&&!ReadItemId((*ids)[i],id)){flexible=true;continue;}
                            if(id)addItem(current,id,1);
                        }
                    }
                    summary=first?current:MinimumInfusionSummary(std::move(summary),current);
                    first=false;
                }
            }
        }
        if(incomplete)return finish("Infusions");
        if(flexible||!summary.complete)return finish("Infusions (requirements)");
        std::string label;
        if(summary.agonyResistance>0)label=std::to_string(summary.agonyResistance)+" AR";
        for(const auto& [stat,value]:summary.stats)if(value>0){
            if(!label.empty())label+=" / ";
            label+=stat+" +"+std::to_string(value);
        }
        return finish(label.empty()?(summary.present?"Infusions (requirements)":"Infusions (none specified)"):label);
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
        struct NamedBar {
            std::string heal,elite;
            std::vector<std::string> utilities;
            std::vector<std::string> Full()const{
                std::vector<std::string> result{heal};
                result.insert(result.end(),utilities.begin(),utilities.end());
                result.push_back(elite);
                return result;
            }
        };
        const auto resolve=[&](const Json& bar){
            NamedBar result;
            result.heal=field(bar,"heal_name","heal","skill");
            if(bar.contains("utilities")&&bar["utilities"].is_array())
                for(const auto& id:bar["utilities"])
                    result.utilities.push_back(id.is_number_integer()&&id!=0?
                        field(Json{{"id",id}},"name","id","skill"):std::string{});
            result.elite=field(bar,"elite_name","elite","skill");
            return result;
        };
        const auto describe=[](const NamedBar& bar){
            const auto full=bar.Full();
            const auto count=static_cast<size_t>(std::count_if(full.begin(),full.end(),[](const auto& v){return !v.empty();}));
            std::vector<std::string> selected;
            if(count<=3){
                for(const auto& value:full)if(!value.empty())selected.push_back(value);
            }else{
                // Prioritize utility identity and the elite; do not concatenate
                // both complete bars into an unbounded selector label.
                for(const auto& value:bar.utilities)
                    if(!value.empty()&&selected.size()<(bar.elite.empty()?3u:2u))selected.push_back(value);
                if(!bar.elite.empty())selected.push_back(bar.elite);
                if(selected.size()<3&&!bar.heal.empty())selected.push_back(bar.heal);
            }
            std::string name;
            for(const auto& value:selected){if(!name.empty())name+=" / ";name+=value;}
            if(count>selected.size())name+=" +"+std::to_string(count-selected.size());
            return name;
        };
        const auto land=data.contains("skills")&&data["skills"].is_object()?resolve(data["skills"]):NamedBar{};
        std::string name=describe(land);
        if(data.contains("aquatic_skills")&&data["aquatic_skills"].is_object()){
            const auto water=resolve(data["aquatic_skills"]);
            const auto waterFull=water.Full(),landFull=land.Full();
            if(waterFull!=landFull){
                auto waterName=describe(water);
                if(!waterName.empty()){
                    if(!name.empty()){
                        // A differing aquatic bar gets a short, meaningful
                        // qualifier; all actual skills remain in the payload.
                        auto first=std::find_if(waterFull.begin(),waterFull.end(),[&](const auto& v){
                            return !v.empty()&&std::find(landFull.begin(),landFull.end(),v)==landFull.end();
                        });
                        if(first!=waterFull.end()){
                            const auto count=std::count_if(waterFull.begin(),waterFull.end(),[](const auto& v){return !v.empty();});
                            waterName=*first;
                            if(count>1)waterName+=" +"+std::to_string(count-1);
                        }
                        name+=" | ";
                    }
                    name+="Aquatic: "+waterName;
                }
            }
        }
        return finish(name.empty()?"Skills":name);
    }
    std::string name;
    std::string sharedStat=(names.size()>1&&!weaponStatUnspecified&&weaponStats.size()==1)?*weaponStats.begin()+" ":std::string{};
    if(!sharedStat.empty()&&std::any_of(names.begin(),names.end(),[&](const auto& entry){return entry.first.compare(0,sharedStat.size(),sharedStat)!=0;}))sharedStat.clear();
    for (const auto& entry : names) {
        if (!name.empty()) name += " / ";
        name += sharedStat.empty()?entry.first:entry.first.substr(sharedStat.size());
        if (entry.second > 1 && (names.size() > 1 || kind == "runes" || kind == "infusions") && kind != "sigils")
            name += " x" + std::to_string(entry.second);
    }
    if (!name.empty()){
        if(!sharedStat.empty())name=sharedStat+name;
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

std::string ComponentNameKey(std::string name) {
    auto space = [](unsigned char c) { return std::isspace(c) != 0; };
    while (!name.empty() && space(name.front())) name.erase(name.begin());
    while (!name.empty() && space(name.back())) name.pop_back();
    for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return name;
}

bool ComponentNameAvailable(const Document& doc, const std::string& kind,
                                   const std::string& name, const std::string& exceptId) {
    auto group = doc.components.find(kind);
    if (group == doc.components.end()) return true;
    const auto key = ComponentNameKey(name);
    for (const auto& part : group->second)
        if (part.id != exceptId && ComponentNameKey(part.name) == key) return false;
    return true;
}

std::string UniqueComponentName(const Document& doc, const std::string& kind,
                                       const std::string& proposed,const std::string& exceptId) {
    auto group = doc.components.find(kind);
    if (group == doc.components.end()) return proposed;
    std::string name = proposed;
    for (unsigned suffix = 2; ; ++suffix) {
        if (ComponentNameAvailable(doc, kind, name,exceptId)) return name;
        name = proposed + " (" + std::to_string(suffix) + ")";
    }
}

bool ApplyGeneratedName(const Document& doc,const std::string& kind,Component& part,
    const ComponentNameLookup& lookup,bool pendingOnly){
    bool incomplete=false;
    const auto proposed=SuggestComponentName(kind,part.data,lookup,&incomplete);
    if(pendingOnly&&incomplete)return false;
    const auto name=UniqueComponentName(doc,kind,proposed,part.id);
    if(!Untrusted::DisplayText(name))return false;
    const auto origin=incomplete?NameOrigin::AutomaticPending:NameOrigin::Automatic;
    const bool changed=part.name!=name||part.nameOrigin!=origin;
    part.name=name;part.nameOrigin=origin;return changed;
}

Component GeneratedComponent(const Document& doc,const std::string& kind,const std::string& id,
    const Json& data,const ComponentNameLookup& lookup){
    Component part{id,UniqueComponentName(doc,kind,SuggestComponentName(kind,data,lookup)),data};
    ApplyGeneratedName(doc,kind,part,lookup);
    return part;
}

bool RepairPendingNames(Document& doc,const ComponentNameLookup& lookup){
    bool changed=false;
    for(auto& [kind,parts]:doc.components)for(auto& part:parts)
        if(part.nameOrigin==NameOrigin::AutomaticPending)
            changed=ApplyGeneratedName(doc,kind,part,lookup,true)||changed;
    return changed;
}

bool RepairAutomaticBaseBuildNames(Document& doc,const ComponentNameLookup& lookup){
    bool changed=false;
    const auto group=doc.components.find("base_build");
    if(group!=doc.components.end())for(auto& part:group->second)
        if(IsAutomaticName(part.nameOrigin))
            changed=ApplyGeneratedName(doc,"base_build",part,lookup,true)||changed;
    return changed;
}

bool RepairAutomaticInfusionNames(Document& doc,const ComponentNameLookup& lookup){
    bool changed=false;
    const auto group=doc.components.find("infusions");
    if(group!=doc.components.end())for(auto& part:group->second)
        if(IsAutomaticName(part.nameOrigin))
            changed=ApplyGeneratedName(doc,"infusions",part,lookup,true)||changed;
    return changed;
}

void RefreshEditedAutomaticNames(const Document& before,Document& after,const ComponentNameLookup& lookup){
    for(auto& [kind,parts]:after.components)for(auto& part:parts){
        if(!IsAutomaticName(part.nameOrigin))continue;
        const auto* prior=Find(before,kind,part.id);
        if(prior&&prior->data.dump()!=part.data.dump())
            ApplyGeneratedName(after,kind,part,lookup);
    }
}

} // namespace AlterEgo::Composable
