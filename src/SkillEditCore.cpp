#include "SkillEditCore.h"
#include "CharacterBuildTypes.h"
#include <nlohmann/json.hpp>

namespace AlterEgo::SkillEdit {
DisplaySlot WithPaletteEvidence(DisplaySlot slot,const std::optional<RevenantActivePaletteEvidence>& evidence,bool aquatic,size_t index,bool typedBar){
    if(!evidence||index>=5||slot.id)return slot;
    const auto& row=(*evidence)[(aquatic?5:0)+index];
    // A retired all-zero row is not evidence of an omitted JSON slot.
    // Typed loadout drafts retain their existing explicit-clear presentation.
    if(!typedBar&&!RetainedPaletteRow(row))return slot;
    if(!row[1])slot.evidence=row[0]?SlotEvidence::Unresolved:SlotEvidence::Empty;
    return slot;
}

bool RetirePaletteEdits(std::optional<RevenantActivePaletteEvidence>& evidence,bool aquatic,
    const std::array<DisplaySlot,5>& before,const std::array<DisplaySlot,5>& after,uint8_t explicitSlots){
    if(!evidence)return false;
    bool changed=false;
    for(size_t i=0;i<5;++i)if(before[i].id!=after[i].id||(explicitSlots&(1u<<i))){
        auto& row=(*evidence)[(aquatic?5:0)+i];
        if(row!=std::array<uint32_t,5>{}){row={};changed=true;}
    }
    return changed;
}

bool CompanionPairsRepresentable(const CompanionProjection& slots){
    if(slots.unresolved)return false;
    for(size_t env=0;env<2;++env){
        const auto pair=(slots.recorded>>(2*env))&3u;
        if(pair==1||pair==2)return false;
    }
    return true;
}

const char* LegendRequiredElite(uint32_t canonicalCode) {
    switch(canonicalCode){
    case 1:return "Herald";
    case 5:return "Renegade";
    case 7:return "Vindicator";
    case 8:return "Conduit";
    default:return nullptr;
    }
}

ContextVerdict LegendSpecialization(uint32_t canonicalCode,const EliteContext& context) {
    if(canonicalCode==2||canonicalCode==3||canonicalCode==4||canonicalCode==6)
        return ContextVerdict::Compatible; // specialization dimension only
    const auto* required=LegendRequiredElite(canonicalCode);
    if(!required||!context)return ContextVerdict::Unknown;
    return *context==required?ContextVerdict::Compatible:ContextVerdict::Incompatible;
}

bool LegendChoiceAllowed(uint32_t canonicalCode,const std::vector<EliteContext>& contexts) {
    if(!canonicalCode)return true;
    if(canonicalCode>8)return false;
    return std::all_of(contexts.begin(),contexts.end(),[&](const auto& context){
        return LegendSpecialization(canonicalCode,context)==ContextVerdict::Compatible;
    });
}

int IconColumns(float available,float size,float spacing,int maximum) {
    if(maximum<1||size<=0||spacing<0||available<=0)return 1;
    const float pitch=size+spacing;
    if(available+spacing>=pitch*maximum)return maximum;
    return std::max(1,static_cast<int>((available+spacing)/pitch));
}

bool OrdinarySkillChoiceAllowed(const std::string& profession,const std::string& role,
    const std::vector<uint32_t>& specializations,bool aquatic,uint32_t id,
    const std::string& skillRole,const std::vector<std::string>& skillProfessions,
    uint32_t requiredElite,std::optional<bool> noUnderwater) {
    if(profession.empty()||profession=="Revenant")return false;
    if(!id)return true; // explicit clear
    if((role!="Heal"&&role!="Utility"&&role!="Elite")||skillRole!=role)return false;
    if(std::find(skillProfessions.begin(),skillProfessions.end(),profession)==skillProfessions.end())return false;
    if(requiredElite&&std::find(specializations.begin(),specializations.end(),requiredElite)==specializations.end())return false;
    return !aquatic||(noUnderwater.has_value()&&!*noUnderwater);
}

ContextVerdict OrdinarySkillContextVerdict(const std::string& profession,const std::string& role,
    std::optional<uint32_t> selectedElite,bool aquatic,uint32_t id,
    const std::string& skillRole,const std::vector<std::string>& skillProfessions,
    uint32_t requiredElite,std::optional<bool> noUnderwater){
    if(!id)return ContextVerdict::Compatible;
    if(profession.empty()||profession=="Revenant"||skillRole.empty())return ContextVerdict::Unknown;
    if(skillRole!=role||std::find(skillProfessions.begin(),skillProfessions.end(),profession)==skillProfessions.end())
        return ContextVerdict::Incompatible;
    if(requiredElite&&selectedElite&&requiredElite!=*selectedElite)return ContextVerdict::Incompatible;
    if(aquatic&&noUnderwater.value_or(false))return ContextVerdict::Incompatible;
    if((requiredElite&&!selectedElite)||(aquatic&&!noUnderwater))return ContextVerdict::Unknown;
    return OrdinarySkillChoiceAllowed(profession,role,EligibleEliteIds(selectedElite),aquatic,id,
        skillRole,skillProfessions,requiredElite,noUnderwater)?ContextVerdict::Compatible:ContextVerdict::Incompatible;
}

DisplaySlot JsonDisplaySlot(const nlohmann::json& value,uint32_t maximum) {
    if(value.is_number_unsigned()){
        const auto n=value.template get<uint64_t>();
        if(n<=maximum)return SlotDisplay(static_cast<uint32_t>(n),true);
    }else if(value.is_number_integer()){
        const auto n=value.template get<int64_t>();
        if(n>=0&&static_cast<uint64_t>(n)<=maximum)return SlotDisplay(static_cast<uint32_t>(n),true);
    }
    return {};
}

static uint8_t RecordedEmptyMask(const nlohmann::json& row,const char* key,uint32_t maximum) {
    if(!row.is_object()||!row.contains(key))return 0;
    return static_cast<uint8_t>(JsonDisplaySlot(row.at(key),maximum).id);
}
static DisplaySlot BuildJsonSlot(const nlohmann::json& value,uint32_t maximum,bool retrieved){
    if(retrieved&&value.is_null())return SlotDisplay(0,true);
    return JsonDisplaySlot(value,maximum);
}
static std::array<DisplaySlot,5> ReadJsonBar(const nlohmann::json& bar,bool requireEmptyEvidence,bool retrieved){
    std::array<DisplaySlot,5> slots{};
    if(!bar.is_object())return slots;
    const auto read=[&](const auto& value){return BuildJsonSlot(value,UINT32_MAX,retrieved);};
    if(bar.contains("heal"))slots[0]=read(bar.at("heal"));
    if(bar.contains("elite"))slots[4]=read(bar.at("elite"));
    if(bar.contains("utilities")&&bar.at("utilities").is_array())
        for(std::size_t i=0;i<3&&i<bar.at("utilities").size();++i)
            slots[i+1]=read(bar.at("utilities")[i]);
    if(!retrieved&&(requireEmptyEvidence||bar.contains("empty_slots"))){
        const auto mask=RecordedEmptyMask(bar,"empty_slots",31);
        for(size_t i=0;i<slots.size();++i)
            if(slots[i].evidence==SlotEvidence::Empty&&!(mask&(1u<<i)))slots[i]={};
    }
    return slots;
}
std::array<DisplaySlot,5> JsonDisplayBar(const nlohmann::json& bar,bool requireEmptyEvidence){
    return ReadJsonBar(bar,requireEmptyEvidence,false);
}

nlohmann::json EncodeSavedSpecLine(const SpecLine& line){
    uint8_t mask=0;
    for(unsigned i=0;i<3;++i)
        if(!line.traits[i]&&(line.empty_traits&(1u<<i)))mask|=static_cast<uint8_t>(1u<<i);
    return {{"id",line.spec_id},{"traits",{line.traits[0],line.traits[1],line.traits[2]}},
            {"explicitly_empty",!line.spec_id&&line.explicitly_empty},{"empty_traits",mask}};
}
static SpecLine ReadSpecLine(const nlohmann::json& row,bool retrieved){
    SpecLine line;
    if(retrieved&&row.is_null()){line.explicitly_empty=true;return line;}
    if(!row.is_object())return line;
    const auto id=row.find("id");
    const auto parent=id==row.end()?DisplaySlot{}:BuildJsonSlot(*id,UINT32_MAX,retrieved);
    line.spec_id=parent.id;
    const auto traits=row.find("traits");
    if(retrieved&&parent.evidence==SlotEvidence::Empty){
        // Preserve the retrieved contract: a null/zero parent is only
        // empty if its reported children do not contradict that claim.
        line.explicitly_empty=traits==row.end()||(traits->is_array()&&
            std::all_of(traits->begin(),traits->end(),ObservedEmptyBuildValue));
        return line;
    }
    const auto empty=row.find("explicitly_empty");
    line.explicitly_empty=!retrieved&&parent.evidence==SlotEvidence::Empty&&empty!=row.end()&&
        empty->is_boolean()&&empty->get<bool>();
    const auto mask=retrieved?7:RecordedEmptyMask(row,"empty_traits",7);
    if(traits!=row.end()&&traits->is_array())for(unsigned i=0;i<3&&i<traits->size();++i){
        const auto& value=traits->at(i);
        const auto slot=BuildJsonSlot(value,static_cast<uint32_t>(std::numeric_limits<int>::max()),retrieved);
        if(slot.id)line.traits[i]=static_cast<int>(slot.id);
        else if(slot.evidence==SlotEvidence::Empty&&(mask&(1u<<i)))
            line.empty_traits|=static_cast<uint8_t>(1u<<i);
        else if(!retrieved&&value.is_number_integer()&&!value.is_number_unsigned()){
            const auto raw=value.get<int64_t>();
            if(raw>=-3&&raw<0)line.traits[i]=static_cast<int>(raw);
        }
    }
    // A declared empty parent cannot coexist with selected children.
    if(line.explicitly_empty){
        if(std::any_of(std::begin(line.traits),std::end(line.traits),[](int id){return id!=0;}))
            line.explicitly_empty=false;
        else line.empty_traits=0;
    }
    return line;
}
SpecLine DecodeSavedSpecLine(const nlohmann::json& row){return ReadSpecLine(row,false);}
SpecLine DecodeRetrievedSpecLine(const nlohmann::json& row){return ReadSpecLine(row,true);}
nlohmann::json EncodeSavedSkillBar(const SkillBar& bar){
    uint8_t mask=0;
    const auto slots=DisplayBar(bar,bar.empty_slots);
    for(unsigned i=0;i<slots.size();++i)
        if(slots[i].evidence==SlotEvidence::Empty)mask|=static_cast<uint8_t>(1u<<i);
    return {{"heal",bar.heal},{"utilities",{bar.utilities[0],bar.utilities[1],bar.utilities[2]}},
            {"elite",bar.elite},{"empty_slots",mask}};
}
SkillBar DecodeSavedSkillBar(const nlohmann::json& row){
    SkillBar bar;
    ApplyDisplaySlots(bar,JsonDisplayBar(row,true));
    return bar;
}
SkillBar DecodeRetrievedSkillBar(const nlohmann::json& row){
    SkillBar bar;
    ApplyDisplaySlots(bar,ReadJsonBar(row,false,true));
    return bar;
}

std::array<DisplaySlot,5> JsonPaletteDisplayBar(const nlohmann::json& bar,
    const std::optional<RevenantActivePaletteEvidence>& evidence,bool aquatic,bool requireEmptyEvidence) {
    return WithPaletteBar(JsonDisplayBar(bar,requireEmptyEvidence),evidence,aquatic,false);
}

std::optional<RevenantActivePaletteEvidence> ReadPaletteEvidence(const nlohmann::json& data) {
    if(!data.is_object()||!data.contains("rev_active_palettes"))return std::nullopt;
    const auto& rows=data.at("rev_active_palettes");
    if(!rows.is_array()||rows.size()!=10)return std::nullopt;
    RevenantActivePaletteEvidence result{};
    for(size_t i=0;i<10;++i){
        if(!rows[i].is_array()||rows[i].size()!=5)return std::nullopt;
        for(size_t j=0;j<5;++j){
            const auto slot=JsonDisplaySlot(rows[i][j]);
            if(slot.evidence==SlotEvidence::Unrecorded)return std::nullopt;
            result[i][j]=slot.id;
        }
    }
    return ValidRevenantActivePaletteEvidence(result)?std::optional<RevenantActivePaletteEvidence>(result):std::nullopt;
}

std::optional<InactiveLegendContext> ParseInactiveLegendContext(const nlohmann::json& rows) {
    if(!rows.is_array()||rows.size()!=2)return std::nullopt;
    InactiveLegendContext result{};
    for(size_t env=0;env<2;++env){
        if(!rows[env].is_array()||rows[env].size()!=3)return std::nullopt;
        for(size_t i=0;i<3;++i){
            const auto slot=JsonDisplaySlot(rows[env][i],256);
            if(slot.evidence==SlotEvidence::Unrecorded)return std::nullopt;
            result[env][i]=slot.id;
        }
        if(!ValidLegendPaletteContext(result[env]))return std::nullopt;
    }
    return result;
}

std::optional<InactiveLegendContext> ReadInactiveLegendContext(const nlohmann::json& data) {
    if(!data.is_object()||!data.contains("rev_inactive_context"))return std::nullopt;
    return ParseInactiveLegendContext(data.at("rev_inactive_context"));
}

std::optional<InactiveLegendPalettes> ReadInactivePalettes(const nlohmann::json& data) {
    if(!data.is_object()||!data.contains("inactive_rev_skills"))return std::nullopt;
    const auto& rows=data.at("inactive_rev_skills");
    if(!rows.is_array()||rows.size()!=6)return std::nullopt;
    InactiveLegendPalettes values{};
    for(size_t i=0;i<6;++i){
        const auto slot=JsonDisplaySlot(rows[i],65535);
        if(slot.evidence==SlotEvidence::Unrecorded)return std::nullopt;
        values[i]=static_cast<uint16_t>(slot.id);
    }
    return values;
}

CompanionProjection JsonCompanionSlots(const nlohmann::json& array,uint32_t maximum) {
    CompanionProjection result;
    if(array.is_array())for(std::size_t i=0;i<4&&i<array.size();++i){
        if(array[i].is_null())continue; // explicit gap, not a verified empty choice
        const auto slot=JsonDisplaySlot(array[i],maximum);
        if(slot.evidence==SlotEvidence::Unrecorded)result.unresolved|=static_cast<uint8_t>(1u<<i);
        else result.Set(i,slot.id);
    }
    return result;
}

uint8_t RecordedCompanionSlots(const nlohmann::json& array,uint32_t maximum) {
    return JsonCompanionSlots(array,maximum).recorded;
}

void SetCompanionPayloadSlot(nlohmann::json& payload,std::size_t i,uint32_t id) {
    if(!payload.is_array()||i>=4)return;
    while(payload.size()<=i)payload.push_back(nullptr);
    payload[i]=id;
}

nlohmann::json OverlayCompanionSlots(const nlohmann::json& original,const std::array<uint32_t,4>& values,uint32_t maximum) {
    nlohmann::json result=original.is_array()?original:nlohmann::json::array();
    const auto prior=JsonCompanionSlots(result,maximum);
    for(std::size_t i=0;i<values.size();++i)
        if(values[i]!=prior.values[i])SetCompanionPayloadSlot(result,i,values[i]);
    return result;
}

RetrievedLegendSlot ReadRetrievedLegendSlot(const nlohmann::json& value,bool cached) {
    if(value.is_null())return {{},!cached}; // API documents null as empty, cache null is missing
    if(!value.is_string())return {};
    const auto name=value.template get<std::string>();
    if(cached&&name==CachedEmptyLegend)return {{},true};
    if(name.size()>256||std::any_of(name.begin(),name.end(),[](unsigned char c){return c<32||c==127;}))return {};
    return {name,false};
}

std::array<uint32_t,3> ContextSpecializations(const nlohmann::json& raw) {
    std::array<uint32_t,3> ids{};
    if(!raw.is_object()||!raw.contains("specializations"))return ids;
    const auto& specs=raw.at("specializations");
    if(!specs.is_array()||specs.size()!=3)return ids;
    for(size_t i=0;i<ids.size();++i)if(specs[i].is_object()&&specs[i].contains("id"))
        ids[i]=JsonDisplaySlot(specs[i].at("id")).id;
    return ids;
}

uint32_t ThirdSpecialization(const nlohmann::json& raw) {
    if(!raw.is_object()||!raw.contains("specializations"))return 0;
    const auto& specs=raw.at("specializations");
    if(!specs.is_array()||specs.size()<3||!specs[2].is_object()||!specs[2].contains("id"))return 0;
    return JsonDisplaySlot(specs[2].at("id")).id;
}

std::optional<LegendPaletteContext> ManualSecondStanceContext(const nlohmann::json& bar) {
    if(!bar.is_object()||!bar.contains("context")||!bar.at("context").is_array()||
       bar.at("context").size()!=3||!bar.contains("utilities")||!bar.at("utilities").is_array()||
       bar.at("utilities").size()!=3)return std::nullopt;
    const auto slots=JsonDisplayBar(bar);
    std::array<uint32_t,5> ids{};
    for(size_t i=0;i<5;++i)ids[i]=slots[i].id;
    std::sort(ids.begin(),ids.end());
    if(!ids[0]||std::adjacent_find(ids.begin(),ids.end())!=ids.end())return std::nullopt;
    LegendPaletteContext context{};
    for(size_t i=0;i<3;++i)context[i]=JsonDisplaySlot(bar.at("context")[i],255).id;
    if(!context[2]||!KnownLegendPaletteContext(context))return std::nullopt;
    return context;
}

bool HasManualSecondStance(const nlohmann::json& data) {
    return data.is_object()&&(data.contains(StanceBarKey(0,1))||data.contains(StanceBarKey(1,1)));
}

nlohmann::json StancePayload(const nlohmann::json& data) {
    nlohmann::json result=nlohmann::json::object();
    for(const auto* key:{"legend_codes","skills","aquatic_skills","rev_second_skills","rev_second_aquatic_skills","rev_active_palettes","inactive_rev_skills","rev_inactive_context","rev_stance_archive","rev_unresolved"})
        if(data.contains(key))result[key]=data.at(key);
    return result;
}

unsigned UnresolvedStanceEnvironments(const nlohmann::json& data) {
    return data.contains("rev_unresolved")?JsonDisplaySlot(data.at("rev_unresolved"),3).id:0;
}

nlohmann::json StancePairContext(const nlohmann::json& pairs,size_t env,uint32_t third) {
    nlohmann::json result=nlohmann::json::array();
    for(size_t i=0;i<2;++i)result.push_back(pairs.is_array()&&pairs.size()>env*2+i?pairs[env*2+i]:nlohmann::json());
    result.push_back(third);
    return result;
}

bool ValidStanceArchive(const nlohmann::json& data) {
    if(HasManualSecondStance(data)){
        const auto pairs=JsonCompanionSlots(data.value("legend_codes",nlohmann::json::array()),255);
        const auto inactive=ReadInactivePalettes(data);
        if(data.contains("inactive_rev_skills")&&!inactive)return false;
        for(size_t env=0;env<2;++env)if(data.contains(StanceBarKey(env,1))){
            const auto context=ManualSecondStanceContext(data.at(StanceBarKey(env,1)));
            if(!context||(*context)[0]!=pairs.values[env*2]||(*context)[1]!=pairs.values[env*2+1]||
               (inactive&&HasInactivePaletteGroup(*inactive,env)))return false;
        }
    }
    if(data.contains("rev_unresolved")){
        const auto slot=JsonDisplaySlot(data.at("rev_unresolved"),3);
        if(slot.evidence==SlotEvidence::Unrecorded||!slot.id)return false;
        const auto active=ReadPaletteEvidence(data);
        const auto inactive=ReadInactivePalettes(data);
        if((data.contains("rev_active_palettes")&&!active)||(data.contains("inactive_rev_skills")&&!inactive))return false;
        for(size_t env=0;env<2;++env)if(slot.id&(1u<<env)){
            if(HasSkillSelection(JsonDisplayBar(data.value(env?"aquatic_skills":"skills",nlohmann::json::object()))))return false;
            if(HasPaletteBarEvidence(active,env!=0)||(inactive&&HasInactivePaletteGroup(*inactive,env))||data.contains(StanceBarKey(env,1)))return false;
        }
    }
    if(!data.contains("rev_stance_archive"))return true;
    const auto& archive=data.at("rev_stance_archive");
    if(!archive.is_array()||archive.empty()||archive.size()>128)return false;
    std::set<std::string> keys;
    for(const auto& row:archive){
        if(!row.is_object()||!row.contains("environment")||!row.contains("context")||
            JsonDisplaySlot(row.at("environment"),1).evidence==SlotEvidence::Unrecorded)return false;
        const auto& context=row.at("context");
        if(!context.is_array()||context.size()!=3||!JsonDisplaySlot(context[2],255).id)return false;
        for(size_t i=0;i<2;++i)if(!context[i].is_null()&&
            JsonDisplaySlot(context[i],255).evidence==SlotEvidence::Unrecorded&&
            !(context[i].is_string()&&!context[i].template get_ref<const std::string&>().empty()&&
              context[i].template get_ref<const std::string&>().size()<=256))return false;
        if(!keys.insert(row.at("environment").dump()+":"+context.dump()).second)return false;
        for(auto it=row.begin();it!=row.end();++it){
            if(it.key()=="environment"||it.key()=="context")continue;
            if(it.key()=="bar"){
                if(!it.value().is_object())return false;
                for(const auto* field:{"heal","elite"})if(it.value().contains(field)&&
                    JsonDisplaySlot(it.value().at(field)).evidence==SlotEvidence::Unrecorded)return false;
                if(it.value().contains("utilities")){
                    const auto& utilities=it.value().at("utilities");
                    if(!utilities.is_array()||utilities.size()>32)return false;
                    for(const auto& id:utilities)if(!id.is_null()&&JsonDisplaySlot(id).evidence==SlotEvidence::Unrecorded)return false;
                }
            }else if(it.key()=="second_bar"){
                const auto typed=ManualSecondStanceContext(it.value());
                if(!typed||nlohmann::json(*typed)!=context)return false;
                if(row.contains("inactive")&&row.at("inactive").is_array()&&
                   std::any_of(row.at("inactive").begin(),row.at("inactive").end(),[](const nlohmann::json& id){return JsonDisplaySlot(id,UINT16_MAX).id!=0;}))return false;
            }else if(it.key()=="active"){
                if(!it.value().is_array()||it.value().size()!=5)return false;
                nlohmann::json probe=nlohmann::json::object();probe["rev_active_palettes"]=RevenantActivePaletteEvidence{};
                for(size_t i=0;i<5;++i)probe["rev_active_palettes"][i]=it.value()[i];
                if(!ReadPaletteEvidence(probe))return false;
            }else if(it.key()=="inactive"){
                if(!it.value().is_array()||it.value().size()!=3)return false;
                for(const auto& id:it.value())if(JsonDisplaySlot(id,UINT16_MAX).evidence==SlotEvidence::Unrecorded)return false;
            }else if(it.key()=="inactive_context"){
                nlohmann::json rows=nlohmann::json::array({it.value(),it.value()});
                if(!ParseInactiveLegendContext(rows))return false;
            }else return false;
        }
    }
    return true;
}

bool TransitionStanceContext(nlohmann::json& data,const nlohmann::json& nextPairs,uint32_t previousThird,uint32_t nextThird) {
    if(!data.is_object()||!nextPairs.is_array()||!previousThird||!nextThird||
        previousThird>255||nextThird>255||!ValidStanceArchive(data))return false;
    const auto previousPairs=data.value("legend_codes",nlohmann::json::array());
    if(!previousPairs.is_array())return false;
    auto next=data;
    auto archive=next.value("rev_stance_archive",nlohmann::json::array());
    unsigned unresolved=UnresolvedStanceEnvironments(next);
    const auto active=ReadPaletteEvidence(next);
    const auto inactive=ReadInactivePalettes(next);
    const auto inactiveContext=ReadInactiveLegendContext(next);
    if((next.contains("rev_active_palettes")&&!active)||(next.contains("inactive_rev_skills")&&!inactive)||
       (next.contains("rev_inactive_context")&&!inactiveContext))return false;
    for(size_t env=0;env<2;++env){
        const auto oldContext=StancePairContext(previousPairs,env,previousThird);
        const auto newContext=StancePairContext(nextPairs,env,nextThird);
        if(oldContext==newContext)continue;
        const auto bit=1u<<env;
        const auto* key=env?"aquatic_skills":"skills";
        auto matches=[&](const nlohmann::json& row,const nlohmann::json& context){
            return JsonDisplaySlot(row.at("environment"),1).id==env&&row.at("context")==context;
        };
        if(!(unresolved&bit)){
            nlohmann::json row={{"environment",env},{"context",oldContext}};
            if(next.contains(key))row["bar"]=next.at(key);
            if(next.contains(StanceBarKey(env,1)))row["second_bar"]=next.at(StanceBarKey(env,1));
            if(active){
                row["active"]=nlohmann::json::array();
                for(size_t i=0;i<5;++i)row["active"].push_back((*active)[env*5+i]);
            }
            if(inactive)row["inactive"]=nlohmann::json::array({(*inactive)[env*3],(*inactive)[env*3+1],(*inactive)[env*3+2]});
            if(inactiveContext)row["inactive_context"]=(*inactiveContext)[env];
            if(row.size()>2){
                const auto old=std::find_if(archive.begin(),archive.end(),[&](const nlohmann::json& item){return matches(item,oldContext);});
                if(old!=archive.end())*old=std::move(row);else archive.push_back(std::move(row));
            }
        }
        const auto found=std::find_if(archive.begin(),archive.end(),[&](const nlohmann::json& item){return matches(item,newContext);});
        nlohmann::json restored=nlohmann::json::object();
        const LegendPaletteContext target={JsonDisplaySlot(newContext[0],255).id,JsonDisplaySlot(newContext[1],255).id,nextThird};
        if(found!=archive.end()&&KnownLegendPaletteContext(target)){
            // An imported source can contain context-qualified evidence
            // belonging to another pair. Preserve it in the archive rather
            // than presenting that source as the restored current bar.
            bool compatible=true;
            if(found->contains("active"))for(const auto& row:found->at("active")){
                if(!JsonDisplaySlot(row[0],UINT16_MAX).id)continue;
                const LegendPaletteContext recorded={JsonDisplaySlot(row[2],256).id,JsonDisplaySlot(row[3],256).id,JsonDisplaySlot(row[4],255).id};
                if(KnownLegendPaletteContext(recorded)&&recorded!=target)compatible=false;
            }
            if(found->contains("inactive")&&found->contains("inactive_context")){
                const auto& row=found->at("inactive_context");
                const LegendPaletteContext recorded={JsonDisplaySlot(row[0],256).id,JsonDisplaySlot(row[1],256).id,JsonDisplaySlot(row[2],256).id};
                if(KnownLegendPaletteContext(recorded)&&recorded!=target&&
                    std::any_of(found->at("inactive").begin(),found->at("inactive").end(),[](const nlohmann::json& id){return JsonDisplaySlot(id,UINT16_MAX).id!=0;}))compatible=false;
            }
            if(compatible){restored=*found;archive.erase(found);}
        }
        // Only the archived exact context can restore a bar. New pair
        // selection is valid but its utility order remains unresolved.
        if(restored.contains("second_bar"))next[StanceBarKey(env,1)]=restored.at("second_bar");
        else next.erase(StanceBarKey(env,1));
        if(restored.contains("bar"))next[key]=restored.at("bar");
        else if(restored.contains("second_bar"))next.erase(key);
        else if(next.contains(key)){
            next[key]=nlohmann::json{{"heal",0},{"utilities",nlohmann::json::array({0,0,0})},{"elite",0}};
        }
        if(active||restored.contains("active")){
            if(!next.contains("rev_active_palettes"))next["rev_active_palettes"]=RevenantActivePaletteEvidence{};
            for(size_t i=0;i<5;++i)next["rev_active_palettes"][env*5+i]=restored.contains("active")?
                restored.at("active")[i]:nlohmann::json(std::array<uint32_t,5>{});
        }
        if(inactive||restored.contains("inactive")){
            if(!next.contains("inactive_rev_skills"))next["inactive_rev_skills"]=InactiveLegendPalettes{};
            for(size_t i=0;i<3;++i)next["inactive_rev_skills"][env*3+i]=restored.contains("inactive")?
                restored.at("inactive")[i]:nlohmann::json(0);
        }
        if(inactiveContext||restored.contains("inactive_context")){
            if(!next.contains("rev_inactive_context"))next["rev_inactive_context"]=UnknownInactiveLegendContext;
            next["rev_inactive_context"][env]=restored.contains("inactive_context")?
                restored.at("inactive_context"):nlohmann::json(UnknownLegendPaletteContext);
        }
        if(restored.empty())unresolved|=bit;else unresolved&=~bit;
    }
    // Retire only wholly empty generated evidence arrays when no archived
    // source required their presence; retain exact rows on the other side.
    if(archive.empty())next.erase("rev_stance_archive");else{
        std::sort(archive.begin(),archive.end(),[](const nlohmann::json& a,const nlohmann::json& b){
            return a.at("environment").dump()+":"+a.at("context").dump()<b.at("environment").dump()+":"+b.at("context").dump();
        });
        next["rev_stance_archive"]=std::move(archive);
    }
    if(unresolved)next["rev_unresolved"]=unresolved;else next.erase("rev_unresolved");
    next["legend_codes"]=nextPairs;
    if(!ValidStanceArchive(next))return false;
    data=std::move(next);return true;
}

bool QualifiedStanceBar(const nlohmann::json& data,size_t env,size_t position,
    const std::array<uint32_t,5>& ids,const StanceUtilityResolver& resolve,
    const StanceCanonical& canonical,const StanceUtilityReverse& reverse,uint32_t ownerThird) {
    if(!data.is_object()||env>1||position>1||!resolve||!canonical||!reverse||!ownerThird)return false;
    const auto pair=JsonCompanionSlots(data.value("legend_codes",nlohmann::json::array()),255);
    if(!pair.Known(env*2)||!pair.Known(env*2+1))return false;
    const auto first=pair.values[env*2],second=pair.values[env*2+1];
    if(!IndependentlyResolvableStance({first,second,ownerThird},position,canonical))return false;
    const auto stance=position?second:first;
    auto distinct=ids;std::sort(distinct.begin(),distinct.end());
    if(!distinct[0]||std::adjacent_find(distinct.begin(),distinct.end())!=distinct.end())return false;
    for(size_t slot=0;slot<ids.size();++slot){
        const auto palette=reverse(ids[slot],stance,static_cast<int>(env),static_cast<int>(slot));
        if(!palette||resolve(palette,stance,static_cast<int>(env),static_cast<int>(slot))!=ids[slot])return false;
    }
    return true;
}

bool ConfigureActiveStanceBar(nlohmann::json& data,size_t env,const std::array<uint32_t,5>& ids,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,const StanceUtilityReverse& reverse,
    uint32_t ownerThird) {
    if(!QualifiedStanceBar(data,env,0,ids,resolve,canonical,reverse,ownerThird)||!ValidStanceArchive(data))return false;
    const auto* key=env?"aquatic_skills":"skills";
    if(data.contains(key)&&!data.at(key).is_object())return false;
    if(HasSkillSelection(JsonDisplayBar(data.value(key,nlohmann::json::object()))))return false;
    const auto evidence=ReadPaletteEvidence(data);
    if((data.contains("rev_active_palettes")&&!evidence)||HasPaletteBarEvidence(evidence,env!=0))return false;
    auto next=data;
    auto bar=next.value(key,nlohmann::json::object());
    bar["heal"]=ids[0];bar["utilities"]=nlohmann::json::array({ids[1],ids[2],ids[3]});bar["elite"]=ids[4];
    next[key]=std::move(bar);
    const auto unresolved=UnresolvedStanceEnvironments(next)&~(1u<<env);
    if(unresolved)next["rev_unresolved"]=unresolved;else next.erase("rev_unresolved");
    if(!ValidStanceArchive(next))return false;
    data=std::move(next);return true;
}

bool ConfigureStanceBar(nlohmann::json& data,size_t env,size_t position,const std::array<uint32_t,5>& ids,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,const StanceUtilityReverse& reverse,uint32_t ownerThird) {
    if(position==0)return ConfigureActiveStanceBar(data,env,ids,resolve,canonical,reverse,ownerThird);
    if(position!=1||!QualifiedStanceBar(data,env,position,ids,resolve,canonical,reverse,ownerThird)||!ValidStanceArchive(data))return false;
    const auto* key=StanceBarKey(env,position);
    if(data.contains(key))return false;
    const auto inactive=ReadInactivePalettes(data);
    if((data.contains("inactive_rev_skills")&&!inactive)||(inactive&&HasInactivePaletteGroup(*inactive,env)))return false;
    const auto pair=JsonCompanionSlots(data.value("legend_codes",nlohmann::json::array()),255);
    auto next=data;
    next[key]=nlohmann::json{{"heal",ids[0]},{"utilities",nlohmann::json::array({ids[1],ids[2],ids[3]})},{"elite",ids[4]},
        {"context",LegendPaletteContext{pair.values[env*2],pair.values[env*2+1],ownerThird}}};
    const auto unresolved=UnresolvedStanceEnvironments(next);
    // The old transition's zero bar is a retirement marker, not a newly
    // verified empty first position. Leave that position unconfigured.
    if(unresolved&(1u<<env))next.erase(StanceBarKey(env,0));
    const auto remaining=unresolved&~(1u<<env);
    if(remaining)next["rev_unresolved"]=remaining;else next.erase("rev_unresolved");
    if(!ValidStanceArchive(next))return false;
    data=std::move(next);return true;
}

bool ProjectManualSecondStancePalettes(const nlohmann::json& data,uint32_t third,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,const StanceUtilityReverse& reverse,
    std::optional<InactiveLegendPalettes>& palettes,std::optional<InactiveLegendContext>& provenance) {
    if(!HasManualSecondStance(data))return true;
    if(!ValidStanceArchive(data))return false;
    auto values=palettes.value_or(InactiveLegendPalettes{});
    auto contexts=provenance.value_or(UnknownInactiveLegendContext);
    for(size_t env=0;env<2;++env){
        const auto* key=StanceBarKey(env,1);
        if(!data.contains(key))continue;
        const auto context=ManualSecondStanceContext(data.at(key));
        if(!context||(*context)[2]!=third||HasInactivePaletteGroup(values,env))return false;
        const auto slots=JsonDisplayBar(data.at(key));
        std::array<uint32_t,5> ids{};
        for(size_t i=0;i<5;++i)ids[i]=slots[i].id;
        if(!QualifiedStanceBar(data,env,1,ids,resolve,canonical,reverse,third))return false;
        for(size_t i=0;i<3;++i)values[env*3+i]=reverse(ids[i+1],(*context)[1],static_cast<int>(env),static_cast<int>(i+1));
        contexts[env]=*context;
    }
    palettes=values;provenance=contexts;return true;
}

std::optional<LegendPaletteContext> ReorderRecordedStanceUtilities(
    nlohmann::json& data,size_t env,bool inactive,const std::array<size_t,3>& order,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,
    const StanceUtilityReverse& reverse,std::optional<uint32_t> ownerThird) {
    if(env>1||!resolve||!canonical||!data.is_object())return std::nullopt;
    auto sorted=order;std::sort(sorted.begin(),sorted.end());
    if(sorted!=std::array<size_t,3>{0,1,2}||order==sorted)return std::nullopt;
    const auto pair=JsonCompanionSlots(data.value("legend_codes",nlohmann::json::array()),255);
    if(!pair.Known(env*2)||!pair.Known(env*2+1))return std::nullopt;
    const auto first=pair.values[env*2],second=pair.values[env*2+1];
    // Only the selected position must have independently resolved membership.
    // Exact source/owner context is still checked below; exceptional selected
    // positions remain unavailable even with an ordinary partner.
    if(!IndependentlyResolvableStance({first,second,ownerThird.value_or(0)},inactive?1:0,canonical))return std::nullopt;
    LegendPaletteContext context{};
    std::array<uint32_t,3> ids{};
    std::array<uint16_t,3> palettes{};
    auto active=ReadPaletteEvidence(data);
    auto inactiveValues=ReadInactivePalettes(data);
    const auto key=env?"aquatic_skills":"skills";
    if(inactive&&data.contains(StanceBarKey(env,1))){
        const auto* typedKey=StanceBarKey(env,1);
        const auto recorded=ManualSecondStanceContext(data.at(typedKey));
        if(!recorded||!ownerThird||*recorded!=LegendPaletteContext{first,second,*ownerThird}||
           !ValidStanceArchive(data))return std::nullopt;
        const auto slots=JsonDisplayBar(data.at(typedKey));
        std::array<uint32_t,5> before{},after{};
        for(size_t i=0;i<5;++i)before[i]=slots[i].id;
        after=before;for(size_t i=0;i<3;++i)after[i+1]=before[order[i]+1];
        if(!QualifiedStanceBar(data,env,1,before,resolve,canonical,reverse,*ownerThird)||
           !QualifiedStanceBar(data,env,1,after,resolve,canonical,reverse,*ownerThird))return std::nullopt;
        data[typedKey]["utilities"]=nlohmann::json::array({after[1],after[2],after[3]});
        return recorded;
    }
    if(inactive){
        const auto provenance=ReadInactiveLegendContext(data);
        if(!inactiveValues||!provenance)return std::nullopt;
        context=(*provenance)[env];
        for(size_t i=0;i<3;++i){
            palettes[i]=(*inactiveValues)[env*3+i];
            ids[i]=resolve(palettes[i],second,static_cast<int>(env),static_cast<int>(i+1));
        }
    }else{
        if((data.contains("rev_active_palettes")&&!active)||!data.contains(key)||!data.at(key).is_object())return std::nullopt;
        const auto& bar=data.at(key);
        if(!bar.contains("utilities")||!bar.at("utilities").is_array()||bar.at("utilities").size()!=3)return std::nullopt;
        const auto slots=JsonDisplayBar(bar);
        // A captured skill order need not have native wire provenance. Require
        // a known owner, complete distinct membership and positive forward/
        // reverse resolution in every old and new slot. These temporary
        // palettes qualify the edit only; they are never stored as evidence.
        if(!HasPaletteBarEvidence(active,env!=0)){
            if(!reverse||!ownerThird||!*ownerThird)return std::nullopt;
            context={first,second,*ownerThird};
            if(!KnownLegendPaletteContext(context))return std::nullopt;
            for(size_t i=0;i<3;++i)ids[i]=slots[i+1].id;
            auto distinct=ids;std::sort(distinct.begin(),distinct.end());
            if(!distinct[0]||distinct[0]==distinct[1]||distinct[1]==distinct[2])return std::nullopt;
            for(size_t i=0;i<3;++i){
                const auto id=ids[order[i]];
                const int oldSlot=static_cast<int>(order[i]+1),newSlot=static_cast<int>(i+1);
                const auto oldPalette=reverse(id,first,static_cast<int>(env),oldSlot);
                const auto newPalette=reverse(id,first,static_cast<int>(env),newSlot);
                if(!oldPalette||!newPalette||resolve(oldPalette,first,static_cast<int>(env),oldSlot)!=id||
                    resolve(newPalette,first,static_cast<int>(env),newSlot)!=id)return std::nullopt;
            }
            for(size_t i=0;i<3;++i)data[key]["utilities"][i]=ids[order[i]];
            return context;
        }
        const auto& row=(*active)[env*5+1];
        context={row[2],row[3],row[4]};
        for(size_t i=0;i<3;++i){
            const auto& evidence=(*active)[env*5+i+1];
            ids[i]=slots[i+1].id;
            if(!ids[i]||evidence[1]!=ids[i]||LegendPaletteContext{evidence[2],evidence[3],evidence[4]}!=context)return std::nullopt;
            palettes[i]=static_cast<uint16_t>(evidence[0]);
        }
    }
    if(!KnownLegendPaletteContext(context)||!context[2]||context[0]!=first||context[1]!=second)return std::nullopt;
    auto distinct=ids;std::sort(distinct.begin(),distinct.end());
    if(!distinct[0]||distinct[0]==distinct[1]||distinct[1]==distinct[2])return std::nullopt;
    const auto stance=inactive?second:first;
    for(size_t i=0;i<3;++i){
        if(!palettes[i]||resolve(palettes[i],stance,static_cast<int>(env),static_cast<int>(i+1))!=ids[i]||
            resolve(palettes[order[i]],stance,static_cast<int>(env),static_cast<int>(i+1))!=ids[order[i]])return std::nullopt;
    }
    if(inactive){
        for(size_t i=0;i<3;++i)(*inactiveValues)[env*3+i]=palettes[order[i]];
        data["inactive_rev_skills"]=*inactiveValues;
    }else{
        auto reordered=*active;
        for(size_t i=0;i<3;++i){
            data[key]["utilities"][i]=ids[order[i]];
            reordered[env*5+i+1]=(*active)[env*5+order[i]+1];
        }
        data["rev_active_palettes"]=reordered;
    }
    return context;
}

bool RecordedStanceUtilityPermutation(const nlohmann::json& before,const nlohmann::json& after,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,
    std::vector<LegendPaletteContext>& contexts,const StanceUtilityReverse& reverse,
    std::optional<uint32_t> ownerThird) {
    contexts.clear();
    if(!before.is_object()||!after.is_object()||
        before.value("legend_codes",nlohmann::json::array())!=after.value("legend_codes",nlohmann::json::array()))return false;
    auto working=before;
    for(size_t env=0;env<2;++env)for(bool inactive:{false,true}){
        const auto key=env?"aquatic_skills":"skills";
        auto group=[&](const nlohmann::json& payload)->nlohmann::json{
            if(inactive){
                if(payload.contains(StanceBarKey(env,1)))return payload.at(StanceBarKey(env,1)).value("utilities",nlohmann::json());
                const auto values=ReadInactivePalettes(payload);
                if(!values)return nlohmann::json();
                return nlohmann::json::array({(*values)[env*3],(*values)[env*3+1],(*values)[env*3+2]});
            }
            const auto bar=payload.find(key);
            if(bar==payload.end()||!bar->is_object()||!bar->contains("utilities"))return nlohmann::json();
            return bar->at("utilities");
        };
        if(group(working)==group(after))continue;
        bool matched=false;
        std::array<size_t,3> order={0,1,2};
        while(std::next_permutation(order.begin(),order.end())){
            auto candidate=working;
            const auto context=ReorderRecordedStanceUtilities(candidate,env,inactive,order,resolve,canonical,reverse,ownerThird);
            if(context&&group(candidate)==group(after)){
                working=std::move(candidate);contexts.push_back(*context);matched=true;break;
            }
        }
        if(!matched)return false;
    }
    return !contexts.empty()&&working==after;
}

bool ReplayNewStanceBars(nlohmann::json& expected,const nlohmann::json& edited,const StanceUtilityResolver& resolve,
    const StanceCanonical& canonical,const StanceUtilityReverse& reverse,uint32_t third,bool transitioned) {
    auto working=expected;
    bool configured=false;
    // Replay second first so an unresolved first position remains omitted
    // when only the second is configured. A complete final pair is order-independent.
    for(size_t env=0;env<2;++env)for(size_t position:{size_t(1),size_t(0)}){
        const auto* key=StanceBarKey(env,position);
        if(working.value(key,nlohmann::json::object())==edited.value(key,nlohmann::json::object()))continue;
        if(position?working.contains(key):(HasSkillSelection(JsonDisplayBar(working.value(key,nlohmann::json::object())))||
           HasPaletteBarEvidence(ReadPaletteEvidence(working),env!=0)))continue;
        if(!edited.contains(key))continue;
        const auto slots=JsonDisplayBar(edited.at(key));
        std::array<uint32_t,5> ids{};
        for(size_t i=0;i<ids.size();++i)ids[i]=slots[i].id;
        if(!ConfigureStanceBar(working,env,position,ids,resolve,canonical,reverse,third))return false;
        configured=true;
    }
    if(working!=edited){
        // Pure permutations retain the existing source-owner admission path.
        std::vector<LegendPaletteContext> contexts;
        if((!configured&&!transitioned)||!RecordedStanceUtilityPermutation(working,edited,resolve,canonical,contexts,reverse,third)||
           std::any_of(contexts.begin(),contexts.end(),[&](const auto& context){return context[2]!=third;}))return false;
        working=edited;
    }
    expected=std::move(working);return true;
}

bool ReplayArchivedStanceRow(const nlohmann::json& source,const nlohmann::json& row,uint32_t oldThird,
    const StanceArchiveEliteLookup& eliteLookup,const StanceUtilityResolver& resolve,
    const StanceCanonical& canonical,const StanceUtilityReverse& reverse) {
    if(!eliteLookup||!resolve||!canonical||!reverse||!oldThird)return false;
    const auto env=JsonDisplaySlot(row.at("environment"),1).id;
    const auto& key=row.at("context");
    const LegendPaletteContext ctx={JsonDisplaySlot(key[0],255).id,JsonDisplaySlot(key[1],255).id,
        JsonDisplaySlot(key[2],255).id};
    const auto elite=eliteLookup(ctx[2]);
    if(!ctx[2]||!KnownLegendPaletteContext(ctx)||!elite||
       !LegendChoiceAllowed(canonical(ctx[0]),{elite})||!LegendChoiceAllowed(canonical(ctx[1]),{elite})||
       canonical(ctx[0])==canonical(ctx[1]))return false;
    auto pairs=source.value("legend_codes",nlohmann::json::array());
    for(size_t i=0;i<2;++i)SetCompanionPayloadSlot(pairs,env*2+i,ctx[i]);
    auto working=source;
    if(!TransitionStanceContext(working,pairs,oldThird,ctx[2]))return false;
    auto desired=working;
    for(size_t position=0;position<2;++position){
        const auto* field=position?"second_bar":"bar";
        const auto* bar=StanceBarKey(env,position);
        if(row.contains(field))desired[bar]=row.at(field);else desired.erase(bar);
    }
    // Presence as well as contents are exact. In particular do not create
    // source arrays merely because an edited archive row contains them.
    for(const auto* field:{"active","inactive","inactive_context"}){
        const std::string name=field;
        const auto* storage=name=="active"?"rev_active_palettes":name=="inactive"?"inactive_rev_skills":"rev_inactive_context";
        if(row.contains(field)!=working.contains(storage))return false;
        if(!row.contains(field))continue;
        if(name=="inactive_context")desired[storage][env]=row.at(field);
        else{
            const size_t count=name=="active"?5:3;
            for(size_t i=0;i<count;++i)desired[storage][env*count+i]=row.at(field)[i];
        }
    }
    // A real configured row leaves the environment resolved. The ordinary
    // replay must independently prove that the mask change is warranted.
    const auto mask=UnresolvedStanceEnvironments(desired)&~(1u<<env);
    if(mask)desired["rev_unresolved"]=mask;else desired.erase("rev_unresolved");
    if(working!=desired&&!ReplayNewStanceBars(working,desired,resolve,canonical,reverse,ctx[2],true))return false;
    if(UnresolvedStanceEnvironments(working)&(1u<<env))return false;
    SetCompanionPayloadSlot(pairs,env*2,0);
    if(!TransitionStanceContext(working,pairs,ctx[2],ctx[2]))return false;
    const auto archive=working.value("rev_stance_archive",nlohmann::json::array());
    return std::find(archive.begin(),archive.end(),row)!=archive.end();
}

bool ReplayStanceDraftTransitions(nlohmann::json& expected,const nlohmann::json& source,const nlohmann::json& edited,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,const StanceUtilityReverse& reverse,
    uint32_t oldThird,uint32_t newThird,bool contextChanged,const StanceArchiveEliteLookup& eliteLookup) {
    auto direct=expected;
    if(direct==edited||ReplayNewStanceBars(direct,edited,resolve,canonical,reverse,newThird,contextChanged)){
        expected=std::move(direct);return true;
    }
    if(!oldThird||!ValidStanceArchive(source)||!ValidStanceArchive(edited))return false;
    const auto before=expected.value("rev_stance_archive",nlohmann::json::array());
    const auto after=edited.value("rev_stance_archive",nlohmann::json::array());
    if(before==after||after.empty())return false;
    const auto key=[](const nlohmann::json& row){return row.at("environment").dump()+":"+row.at("context").dump();};
    for(const auto& row:before)
        if(std::none_of(after.begin(),after.end(),[&](const auto& target){return key(target)==key(row);}))return false;
    if(!std::is_sorted(after.begin(),after.end(),[&](const auto& a,const auto& b){return key(a)<key(b);}))return false;
    const auto finalPairs=edited.value("legend_codes",nlohmann::json::array());
    for(const auto& row:after){
        const auto found=std::find_if(before.begin(),before.end(),[&](const auto& old){return key(old)==key(row);});
        if(found!=before.end()&&*found==row)continue;
        const auto env=JsonDisplaySlot(row.at("environment"),1).id;
        if(row.at("context")==StancePairContext(finalPairs,env,newThird)||
           !ReplayArchivedStanceRow(source,row,oldThird,eliteLookup,resolve,canonical,reverse))return false;
    }
    auto qualified=expected;
    qualified["rev_stance_archive"]=after;
    if(qualified!=edited&&!ReplayNewStanceBars(qualified,edited,resolve,canonical,reverse,newThird,true))return false;
    expected=std::move(qualified);return true;
}

std::vector<RecordedPaletteContextIssue> RecordedPaletteContextIssues(
    const nlohmann::json& skills,const nlohmann::json& legends,uint32_t third) {
    std::vector<RecordedPaletteContextIssue> issues;
    const auto selected=JsonCompanionSlots(legends,255);
    const auto active=ReadPaletteEvidence(skills);
    const auto inactive=ReadInactivePalettes(skills);
    const auto context=ReadInactiveLegendContext(skills);
    for(size_t env=0;env<2;++env){
        const LegendPaletteContext current={selected.values[env*2],selected.values[env*2+1],third};
        if(active){
            auto verdict=InactiveContextVerdict::Matches;
            for(size_t i=0;i<5;++i){
                const auto& row=(*active)[env*5+i];
                if(!row[0])continue; // absent/zero evidence is not a nonzero palette
                const InactiveLegendContext original={LegendPaletteContext{row[2],row[3],row[4]},
                    LegendPaletteContext{row[2],row[3],row[4]}};
                const auto check=InactivePaletteContextVerdict(original,env,current);
                if(check==InactiveContextVerdict::Different)verdict=check;
                else if(check==InactiveContextVerdict::Unknown&&verdict==InactiveContextVerdict::Matches)verdict=check;
            }
            if(verdict!=InactiveContextVerdict::Matches)issues.push_back({env!=0,false,verdict});
        }
        if(inactive&&HasInactivePaletteGroup(*inactive,env)){
            const auto verdict=InactivePaletteContextVerdict(context,env,current);
            if(verdict!=InactiveContextVerdict::Matches)issues.push_back({env!=0,true,verdict});
        }
    }
    return issues;
}

bool SavedStancePositionContextMatches(const nlohmann::json& data,const nlohmann::json& legends,
    uint32_t third,size_t env,size_t position) {
    if(env>1||position>1||!third||(UnresolvedStanceEnvironments(data)&(1u<<env)))return false;
    const auto pair=JsonCompanionSlots(legends,255);
    const LegendPaletteContext current={pair.values[env*2],pair.values[env*2+1],third};
    if(!KnownLegendPaletteContext(current))return false;
    if(position&&data.contains(StanceBarKey(env,1))){
        const auto recorded=ManualSecondStanceContext(data.at(StanceBarKey(env,1)));
        if(!recorded||*recorded!=current)return false;
    }
    if(!position&&data.contains("rev_active_palettes")&&!ReadPaletteEvidence(data))return false;
    if(position&&data.contains("inactive_rev_skills")&&!ReadInactivePalettes(data))return false;
    const auto issues=RecordedPaletteContextIssues(data,legends,third);
    return std::none_of(issues.begin(),issues.end(),[&](const auto& issue){
        return issue.aquatic==(env!=0)&&issue.inactive==(position!=0);
    });
}

SavedStanceBarProjection ProjectSavedStanceBar(const nlohmann::json& data,uint32_t third,size_t env,size_t position) {
    SavedStanceBarProjection out;
    if(env>1||position>1||!data.is_object())return out;
    if(UnresolvedStanceEnvironments(data)&(1u<<env)){
        out.state=SavedStanceBarState::Unresolved;return out;
    }
    const auto* key=StanceBarKey(env,position);
    if(position&&!data.contains(key)){
        const auto inactive=ReadInactivePalettes(data);
        if(data.contains("inactive_rev_skills")&&!inactive)out.state=SavedStanceBarState::Malformed;
        else if(inactive&&HasInactivePaletteGroup(*inactive,env))out.state=SavedStanceBarState::InactiveEvidence;
        return out;
    }
    const auto active=ReadPaletteEvidence(data);
    if((data.contains(key)&&!data.at(key).is_object())||
       (!position&&data.contains("rev_active_palettes")&&!active)||
       (position&&data.contains(key)&&!ManualSecondStanceContext(data.at(key)))){
        out.state=SavedStanceBarState::Malformed;return out;
    }
    out.nativeEvidence=!position&&HasPaletteBarEvidence(active,env!=0);
    out.slots=position?JsonDisplayBar(data.value(key,nlohmann::json::object()),true):
        JsonPaletteDisplayBar(data.value(key,nlohmann::json::object()),active,env!=0,true);
    const bool observed=std::any_of(out.slots.begin(),out.slots.end(),[](const auto& slot){
        return slot.evidence!=SlotEvidence::Unrecorded;
    });
    if(!observed&&!out.nativeEvidence)return out;
    out.state=SavedStancePositionContextMatches(data,data.value("legend_codes",nlohmann::json::array()),third,env,position)?
        SavedStanceBarState::Current:SavedStanceBarState::Retained;
    return out;
}

bool SavedStanceEnvironmentVisible(const nlohmann::json& data,const CompanionProjection& slots,size_t env) {
    if(env>1)return false;
    for(size_t i=env*2;i<env*2+2;++i)if(slots.Known(i)||slots.Unresolved(i)||slots.values[i])return true;
    if(ProjectSavedStanceBar(data,0,env,0).state!=SavedStanceBarState::Missing||
       ProjectSavedStanceBar(data,0,env,1).state!=SavedStanceBarState::Missing)return true;
    if(data.contains("rev_stance_archive")){
        const auto& archive=data.at("rev_stance_archive");
        if(!archive.is_array())return true;
        for(const auto& row:archive){
            if(!row.is_object()||!row.contains("environment"))return true;
            const auto slot=JsonDisplaySlot(row.at("environment"),1);
            if(slot.evidence==SlotEvidence::Unrecorded||slot.id==env)return true;
        }
    }
    return false;
}

bool HasDifferentRecordedPaletteContext(const nlohmann::json& skills,const nlohmann::json& legends,uint32_t third) {
    const auto issues=RecordedPaletteContextIssues(skills,legends,third);
    return std::any_of(issues.begin(),issues.end(),[](const auto& issue){
        return issue.verdict==InactiveContextVerdict::Different;
    });
}

std::vector<std::string> RevenantContextWarnings(const nlohmann::json& raw,
    const EliteContext& elite,std::optional<uint32_t> selectedElite,
    const std::function<uint32_t(uint32_t)>& canonical,
    const std::function<std::optional<uint32_t>(uint32_t)>& requiredElite,
    const std::function<std::optional<bool>(uint32_t)>& noUnderwater) {
    std::vector<std::string> out;
    if(!raw.is_object()||!raw.contains("profession")||raw.at("profession")!="Revenant")return out;
    auto label=[](bool aquatic){return aquatic?"Aquatic":"Terrestrial";};
    for(const auto& issue:RecordedPaletteContextIssues(raw,raw.value("legend_codes",nlohmann::json::array()),ThirdSpecialization(raw))){
        out.push_back(std::string(label(issue.aquatic))+(issue.inactive?" inactive":" active")+
            (issue.verdict==InactiveContextVerdict::Different?
                " recorded palette belongs to a different legend/specialization context; original evidence retained.":
                " recorded palette context is unverified; original evidence retained."));
    }
    if(raw.contains("legend_codes")){
        const auto slots=JsonCompanionSlots(raw.at("legend_codes"),255);
        for(int i=0;i<4;++i){
            const auto warning=LegendContextWarning(canonical(slots.values[i]),elite);
            if(!warning.empty())out.push_back(std::string(label(i>=2))+" legend "+std::to_string(i%2+1)+": "+warning);
        }
    }
    for(int env=0;env<2;++env){
        const char* key=env?"aquatic_skills":"skills";
        if(!raw.contains(key))continue;
        const auto slots=JsonDisplayBar(raw.at(key));
        for(std::size_t i=0;i<slots.size();++i)if(slots[i].id){
            const auto id=slots[i].id;
            const auto prefix=std::string(label(env!=0))+" "+SlotLabel(i)+": ";
            const auto spec=requiredElite(id);
            if(spec&&SkillSpecialization(*spec,selectedElite)==ContextVerdict::Incompatible)
                out.push_back(prefix+"requires a different elite specialization");
            if(env&&noUnderwater(id).value_or(false))
                out.push_back(prefix+"skill is marked NoUnderwater");
        }
    }
    return out;
}

bool SetTrait(SpecLine& line,int tier,int value){
    if(tier<0||tier>=3||!line.spec_id||value<0)return false;
    const auto bit=static_cast<uint8_t>(1u<<tier);
    const auto previous=line.empty_traits;
    const bool changed=line.traits[tier]!=value;
    line.traits[tier]=value;
    if(value)line.empty_traits&=static_cast<uint8_t>(~bit);
    else line.empty_traits|=bit;
    return changed||previous!=line.empty_traits;
}
bool SetJsonTrait(nlohmann::json& data,int slot,int tier,int value) {
    if(slot<0||slot>=3||tier<0||tier>=3||!data.contains("specializations")||!data.at("specializations").is_array())return false;
    auto& lines=data["specializations"];
    if(lines.size()<=static_cast<size_t>(slot)||!lines[slot].is_object())return false;
    auto& line=lines[slot];
    if(line.contains("traits")&&!line.at("traits").is_array())return false;
    auto traits=line.value("traits",nlohmann::json::array());
    auto typed=DecodeSavedSpecLine(line);
    if(!SetTrait(typed,tier,value))return false;
    while(traits.size()<=static_cast<size_t>(tier))traits.push_back(0);
    traits[tier]=value;line["traits"]=std::move(traits);
    line["empty_traits"]=typed.empty_traits;return true;
}

bool SetJsonSlotWithPaletteEvidence(nlohmann::json& data,bool aquatic,int slot,uint32_t next) {
    if(!data.is_object()||slot<0||slot>=5)return false;
    const char* key=aquatic?"aquatic_skills":"skills";
    if(data.contains(key)&&!data.at(key).is_object())return false;
    nlohmann::json bar=data.value(key,nlohmann::json::object());
    const auto before=JsonDisplayBar(bar,true);
    auto evidence=ReadPaletteEvidence(data);
    const auto displayed=WithPaletteEvidence(before[slot],evidence,aquatic,slot,false);
    if(displayed.id==next&&(next||displayed.evidence==SlotEvidence::Empty))return false;
    if(slot==0||slot==4)bar[slot==0?"heal":"elite"]=next;
    else{
        nlohmann::json utilities=bar.contains("utilities")&&bar.at("utilities").is_array()?bar.at("utilities"):nlohmann::json::array();
        while(utilities.size()<3)utilities.push_back(nullptr);
        if(next)for(int i=0;i<3;++i)
            if(i!=slot-1&&before[i+1].id==next)utilities[i]=before[slot].id;
        utilities[slot-1]=next;
        bar["utilities"]=std::move(utilities);
    }
    // Padding a sparse array does not observe its untouched coordinates.
    auto mask=RecordedEmptyMask(bar,"empty_slots",31);
    const auto after=JsonDisplayBar(bar,true);
    for(unsigned i=0;i<after.size();++i)if(before[i].id!=after[i].id||i==static_cast<unsigned>(slot)){
        const auto bit=static_cast<uint8_t>(1u<<i);
        if(after[i].id)mask&=static_cast<uint8_t>(~bit);
        else mask|=bit;
    }
    bar["empty_slots"]=mask;
    if(RetirePaletteEdits(evidence,aquatic,before,JsonDisplayBar(bar,true),static_cast<uint8_t>(1u<<slot)))
        data["rev_active_palettes"]=*evidence;
    data[key]=std::move(bar);
    return true;
}
}
