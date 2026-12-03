#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <nlohmann/json_fwd.hpp>

namespace AlterEgo::SkillEdit {
enum class SlotEvidence { Unrecorded, Empty, Recorded, Unresolved };

struct DisplaySlot {
    uint32_t id=0;
    SlotEvidence evidence=SlotEvidence::Unrecorded;
};

inline DisplaySlot SlotDisplay(uint32_t id,bool emptyKnown=false) {
    return {id,id?SlotEvidence::Recorded:emptyKnown?SlotEvidence::Empty:SlotEvidence::Unrecorded};
}

inline const char* SlotRole(std::size_t index) {
    return index==0?"Heal":index==4?"Elite":"Utility";
}

inline const char* SlotLabel(std::size_t index) {
    static constexpr const char* labels[]={"Heal","Utility 1","Utility 2","Utility 3","Elite"};
    return index<5?labels[index]:"Skill";
}

inline const char* MissingSlotLabel(SlotEvidence evidence) {
    return evidence==SlotEvidence::Unresolved?"Unresolved selection":evidence==SlotEvidence::Empty?"Empty":"Not recorded";
}

struct RetrievedSkillProjection {
    std::array<DisplaySlot,5> slots{};
    std::array<uint16_t,5> sharedPalettes{};
};

inline bool HasSkillSelection(const std::array<DisplaySlot,5>& slots){
    return std::any_of(slots.begin(),slots.end(),[](const auto& slot){
        return slot.id||slot.evidence==SlotEvidence::Unresolved;
    });
}

struct StanceReferenceContext {
    std::string base,stances;
    std::array<uint32_t,3> specs{};
};

struct CompanionProjection {
    std::array<uint32_t,4> values{};
    uint8_t recorded=0, unresolved=0;
    bool Known(std::size_t i)const{return (recorded&(1u<<i))!=0;}
    bool Unresolved(std::size_t i)const{return (unresolved&(1u<<i))!=0;}
    void Set(std::size_t i,uint32_t id){
        if(i>=values.size())return;
        values[i]=id;recorded|=static_cast<uint8_t>(1u<<i);
        unresolved&=static_cast<uint8_t>(~(1u<<i));
    }
};

CompanionProjection JsonCompanionSlots(const nlohmann::json& array,uint32_t maximum);

enum class ContextVerdict { Compatible, Incompatible, Unknown };

using EliteContext=std::optional<std::string>;

std::array<uint32_t,3> ContextSpecializations(const nlohmann::json& raw);

using StanceUtilityResolver=std::function<uint32_t(uint16_t,uint32_t,int,int)>;

using StanceCanonical=std::function<uint32_t(uint32_t)>;

using StanceUtilityReverse=std::function<uint16_t(uint32_t,uint32_t,int,int)>;

bool SavedStancePositionContextMatches(const nlohmann::json& data,const nlohmann::json& legends,
    uint32_t third,size_t env,size_t position);

enum class SavedStanceBarState { Missing, Unresolved, Malformed, Current, Retained, InactiveEvidence };
struct DraftSkillPruning;
}
