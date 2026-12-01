#include "SkillEditCore.h"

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
}
