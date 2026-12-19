#pragma once
#include "ItemDefinitionCore.h"
#include <string>
#include <vector>
#include <cstddef>
#include <utility>
#include <cstdint>
#include <limits>
#include <optional>
#include <cmath>
#include <algorithm>
#include <set>
#include <map>
namespace AlterEgo::TooltipCore {
// Pure, display-only helpers. Never infer exact identities or empty slots.
struct CoinDisplayParts {int64_t gold=0,silver=0,copper=0;bool showSilver=false,showCopper=true;};
inline CoinDisplayParts CoinDisplay(int64_t amount,bool omitCopper=false){
    const auto value=std::max<int64_t>(0,amount);
    return {value/10000,(value%10000)/100,value%100,omitCopper||value>=100,!omitCopper};
}
std::string EntityName(const std::string& known,const std::string& stored={});
enum class ItemContext { Standalone, InstalledUpgrade, ConfiguredEquipment };
// Compact only known definition fields, preserving restrictions as distinct
// lines. Do not treat a missing level or subtype as zero or a known value.
inline std::string EquipmentIdentityLine(const std::string& rarity,const std::vector<ItemDefinitionLine>& lines){
    std::string result=rarity;
    for(const auto& line:lines){
        std::string field;
        if(line.part==ItemType)field=line.text;
        else if(line.part==ItemAcquisition&&line.text.rfind("Item level: ",0)==0)
            field="Lv"+line.text.substr(12);
        if(field.empty())continue;
        if(!result.empty())result+=line.part==ItemType?" ":" | ";
        result+=field;
    }
    return result;
}
std::string StripGW2Markup(const std::string& text);
// Remove explicitly marked flavor spans only in an equipment description.
// Malformed markup and unidentified prose are not evidence of flavor.
std::string WithoutMarkedFlavor(std::string text);
// Only remove known nonfunctional instructions/classification. Preserve
// unknown descriptions and effects, even when mixed with known boilerplate.
// This policy also applies to cosmetic boilerplate stored as a buff description.
std::string InstalledUpgradeDescription(const std::string& raw);
// Ordinary equipment descriptions can contain unmarked flavor. Suppress
// positively identified text, not arbitrary raw descriptions that may be effects.
std::string ConfiguredEquipmentDescription(const std::string& raw);
// Normalize complete display lines, not substrings. Preserve conditional prose
// and ordered tier bonuses; only identical lines from distinct source fields
// are redundant. Keep identical rows within one source (unknown semantics).
std::string TrimLine(const std::string& s);
bool BagNameStatesCapacity(const std::string& name,uint32_t capacity);
std::string BagDescriptionWithoutCapacity(const std::string& raw,uint32_t capacity);
std::vector<ItemDefinitionLine> CompactInstalledLines(const std::vector<ItemDefinitionLine>& lines);
enum class UpgradeKind { Rune, Sigil, Infusion, Enrichment, Other };
struct UpgradeEntry {UpgradeKind kind;uint32_t id=0;std::string name,attribute;};
struct UpgradeGroup {UpgradeEntry entry;size_t count=1;};
std::vector<UpgradeGroup> GroupUpgrades(const std::vector<UpgradeEntry>& entries);
template<class Json> std::optional<size_t> DefinitionInfusionSlots(const Json& details){
    if(!details.is_object())return std::nullopt;
    const auto slots=details.find("infusion_slots");
    if(slots==details.end()||!slots->is_array()||slots->size()>128||
       !std::all_of(slots->begin(),slots->end(),[](const auto& s){return s.is_object();}))return std::nullopt;
    // An enrichment socket is not an infusion socket.
    for(const auto& slot:*slots){
        const auto flags=slot.find("flags");
        if(flags!=slot.end()){
            if(!flags->is_array())return std::nullopt;
            for(const auto& flag:*flags)if(!flag.is_string()||flag=="Enrichment")return std::nullopt;
        }
    }
    return slots->size();
}
// A public amulet definition must explicitly identify enrichment sockets.
template<class Json> std::optional<size_t> DefinitionEnrichmentSlots(const Json& details){
    if(!details.is_object())return std::nullopt;
    const auto slots=details.find("infusion_slots");
    if(slots==details.end()||!slots->is_array()||slots->size()>128)return std::nullopt;
    for(const auto& slot:*slots){
        if(!slot.is_object())return std::nullopt;
        const auto flags=slot.find("flags");
        if(flags==slot.end()||!flags->is_array()||flags->size()!=1||!(*flags)[0].is_string()||(*flags)[0]!="Enrichment")return std::nullopt;
    }
    return slots->size();
}
// Never turn missing or incomplete observations into vacant sockets.
inline size_t UnusedSocketCount(std::optional<size_t> capacity,size_t installed,bool complete){
    return complete&&capacity&&installed<=*capacity?*capacity-installed:0;
}
// Installed count is exact only with complete observation evidence.
inline std::string InfusionCountLabel(size_t count,std::optional<size_t> slots,bool observed){
    std::string label="Infusions (";
    if(!observed){
        if(!count){
            label+="not reported";
            if(slots)label+="; "+std::to_string(*slots)+(*slots==1?" socket":" sockets");
        }else{
            label+=std::to_string(count)+" recorded";
            if(slots)label+=" / "+std::to_string(*slots);
        }
    }else{
        label+=std::to_string(count);
        if(slots)label+=" / "+std::to_string(*slots);
        else label+=" recorded";
    }
    return label+")";
}
// Only flat positive, explicitly displayed attribute bonuses participate in
// the tooltip subtotal; never infer bonuses from the item name or conditional text.
std::optional<std::pair<std::string,int64_t>> FlatBonus(const std::string& line);
bool AccumulateFlatBonuses(std::map<std::string,int64_t>& total,const std::vector<ItemDefinitionLine>& lines,size_t count);
template<class Json> uint32_t PositiveId(const Json& value){
    if(value.is_number_unsigned()){const auto v=value.template get<uint64_t>();return v&&v<=UINT32_MAX?static_cast<uint32_t>(v):0;}
    if(value.is_number_integer()){const auto v=value.template get<int64_t>();return v>0&&v<=UINT32_MAX?static_cast<uint32_t>(v):0;}
    return 0;
}
template<class Json> uint32_t FieldId(const Json& value,const char* field){
    if(!value.is_object())return 0;
    auto it=value.find(field);return it==value.end()?0:PositiveId(*it);
}
template<class Json> bool HasSelectableStats(const Json& details){
    if(!details.is_object())return false;
    const auto choices=details.find("stat_choices");
    return choices!=details.end()&&choices->is_array()&&!choices->empty()&&
        std::all_of(choices->begin(),choices->end(),[](const auto& id){return PositiveId(id)!=0;});
}
template<class Json> uint32_t FixedStatId(const Json& details){
    if(!details.is_object())return 0;
    auto choices=details.find("stat_choices");
    // A default infix on a selectable item is not proof of its selected stat.
    if(choices!=details.end()&&(!choices->is_array()||!choices->empty()))return 0;
    auto it=details.find("infix_upgrade");return it==details.end()?0:FieldId(*it,"id");
}
template<class Json> bool SupportsStat(const Json& details,uint32_t stat){
    if(!stat||!details.is_object())return false;
    auto choices=details.find("stat_choices");
    if(choices!=details.end()){
        if(!choices->is_array())return false;
        if(!choices->empty()){
            for(const auto& value:*choices)if(PositiveId(value)==stat)return true;
            return false;
        }
    }
    return FixedStatId(details)==stat;
}
// Derived item-only values, never observed equipped stats or character totals.
template<class Json> std::vector<std::string> CalculatedStatLines(const Json& details,uint32_t stat,const Json& formulas){
    if(!SupportsStat(details,stat)||!formulas.is_array()||formulas.empty()||formulas.size()>128)return {};
    auto adjustment=details.find("attribute_adjustment");
    if(adjustment==details.end()||!adjustment->is_number())return {};
    const double x=adjustment->template get<double>();
    if(!std::isfinite(x)||x<0||x>1e9)return {};
    std::vector<std::string> out;std::set<std::string> seen;
    for(const auto& formula:formulas){
        if(!formula.is_object())return {};
        auto a=formula.find("attribute"),m=formula.find("multiplier"),v=formula.find("value");
        if(a==formula.end()||!a->is_string()||m==formula.end()||!m->is_number()||v==formula.end()||!v->is_number())return {};
        const auto name=a->template get<std::string>();
        const double multiplier=m->template get<double>(),value=v->template get<double>();
        if(name.empty()||!seen.insert(name).second||!std::isfinite(multiplier)||!std::isfinite(value)||std::abs(multiplier)>1e9||std::abs(value)>1e9)return {};
        const double rounded=std::round(x*multiplier+value);
        if(!std::isfinite(rounded)||rounded<INT32_MIN||rounded>INT32_MAX)return {};
        const auto n=static_cast<int32_t>(rounded);
        out.push_back((n>0?"+":"")+std::to_string(n)+" "+FriendlyAttribute(name));
    }
    return out;
}
template<class Json> std::vector<ItemDefinitionLine> ItemDefinitionLines(
    const std::string& type,const std::string& rarity,const std::string& description,
    const Json& details,unsigned parts=ItemAll,ItemContext context=ItemContext::Standalone,bool resolvedRelicEffect=false,
    const std::string& name={},std::optional<uint32_t> observedBagCapacity=std::nullopt){
    const bool installed=context==ItemContext::InstalledUpgrade;
    const bool configured=context==ItemContext::ConfiguredEquipment;
    auto text=configured?ConfiguredEquipmentDescription(description):
        installed?InstalledUpgradeDescription(description):description;
    const auto definitionCapacity=type=="Bag"?BagDefinitionCapacity(details):std::nullopt;
    const auto capacity=type=="Bag"?(definitionCapacity?definitionCapacity:observedBagCapacity):std::nullopt;
    const bool capacityInName=capacity&&BagNameStatesCapacity(name,*capacity);
    if(capacity&&(capacityInName||(parts&ItemUtility)))text=BagDescriptionWithoutCapacity(text,*capacity);
    auto out=DefinitionLines(type,rarity,text,details,parts,!installed,resolvedRelicEffect);
    if(capacity){
        if(capacityInName)out.erase(std::remove_if(out.begin(),out.end(),[&](const auto& line){
            return line.part==ItemUtility&&line.text==BagCapacityLabel(*capacity);
        }),out.end());
        else if(!definitionCapacity&&(parts&ItemUtility)){
            const auto at=std::find_if(out.begin(),out.end(),[](const auto& line){return line.part==ItemDescription;});
            out.insert(at,ItemDefinitionLine{ItemUtility,BagCapacityLabel(*capacity)});
        }
    }
    if(!installed&&!configured)return out;
    // Filter identified nonfunctional sentences from structured effects too:
    // some cosmetic infusions expose them through infix_upgrade.buff.
    for(auto& line:out)if(line.part==ItemEffects)
        line.text=InstalledUpgradeDescription(line.text);
    return CompactInstalledLines(out);
}
// Vendor definition amount, never proof of instance sellability.
template<class Json> std::optional<uint32_t> VendorValue(const Json& extras,bool equippedLegendary=false){
    if(equippedLegendary||!extras.is_object())return std::nullopt;
    const auto it=extras.find("vendor_value");
    if(it==extras.end()||!it->is_number_unsigned()||it->template get<uint64_t>()>UINT32_MAX)return std::nullopt;
    return static_cast<uint32_t>(it->template get<uint64_t>());
}
// These are definition facts, not market value, sellability or proof that
// a particular character can equip or acquire the item.
template<class Json> std::vector<ItemDefinitionLine> ItemAcquisitionLines(const Json& extras,bool omitZeroLevel=false){
    std::vector<ItemDefinitionLine> out;
    if(!extras.is_object())return out;
    auto number=[&](const char* key,const char* label,const char* unit){
        auto it=extras.find(key);if(it==extras.end()||!it->is_number_unsigned()||it->template get<uint64_t>()>UINT32_MAX)return;
        out.push_back({ItemAcquisition,std::string(label)+it->dump()+unit});
    };
    if(!omitZeroLevel||!extras.contains("level")||!extras.at("level").is_number_unsigned()||extras.at("level").template get<uint64_t>()!=0)
        number("level","Item level: ","");
    auto restrictions=extras.find("restrictions");
    if(restrictions!=extras.end()&&restrictions->is_array()&&!restrictions->empty()){
        std::string line;
        for(const auto& value:*restrictions){
            if(!value.is_string()||value.template get_ref<const std::string&>().empty())continue;
            if(!line.empty())line+=", ";
            line+=value.template get<std::string>();
        }
        if(!line.empty())out.push_back({ItemAcquisition,"Restrictions: "+line});
    }
    return out;
}
// Known public skill/trait fact shapes only. No inferred damage, character
// attributes, trait application, competitive-mode values or unknown facts.
template<class Json> std::vector<std::string> FactLines(const Json& facts){
    std::vector<std::string> out;
    if(!facts.is_array())return out;
    for(const auto& fact:facts){
        if(out.size()>=32)break;
        if(!fact.is_object())continue;
        auto str=[&](const char* k){
            auto it=fact.find(k);
            return it!=fact.end()&&it->is_string()&&it->template get_ref<const std::string&>().size()<=512?
                it->template get<std::string>():std::string{};
        };
        auto num=[&](const char* k){
            auto it=fact.find(k);
            if(it==fact.end()||!it->is_number())return std::string{};
            auto v=it->dump();return v.size()<=24?v:std::string{};
        };
        const auto type=str("type"), text=str("text");
        std::string line;
        auto value=[&](const char* field,const char* unit,const char* fallback){
            const auto v=num(field);
            if(!v.empty())line=(text.empty()?std::string(fallback):text)+": "+v+unit;
        };
        if(type=="Recharge")value("value"," s","Recharge");
        else if(type=="Range"||type=="Radius"||type=="Distance")value("value","",type.c_str());
        else if(type=="Number")value("value","","");
        else if(type=="Percent")value("percent","%","");
        else if(type=="Time")value("duration"," s","Duration");
        else if(type=="Damage"){const auto hits=num("hit_count");if(!hits.empty())line="Hits: "+hits;}
        else if(type=="ComboField"||type=="ComboFinisher"){
            const auto field=str(type=="ComboField"?"field_type":"finisher_type");
            if(!field.empty())line=(text.empty()?(type=="ComboField"?"Combo field":"Combo finisher"):text)+": "+field;
        }else if(type=="Buff"){
            const auto status=str("status"), duration=num("duration"), count=num("apply_count");
            if(!status.empty()){line=status;if(!count.empty())line+=" x"+count;if(!duration.empty())line+=" ("+duration+" s)";}
        }else if(type=="AttributeAdjust"){
            const auto attr=str("target"),v=num("value");
            if(!attr.empty()&&!v.empty())line=std::string(FriendlyAttribute(attr))+": "+v;
        }else if(type=="Unblockable"||type=="StunBreak")line=text.empty()?(type=="Unblockable"?"Unblockable":"Breaks stun"):text;
        if(!line.empty()&&line.front()!=':')out.push_back(std::move(line));
    }
    return out;
}
// Resource labels must be qualified by the actual reported profession.
// Warrior/Druid use the same cost field; never call all costs Revenant energy.
template<class Json> std::vector<std::string> MetadataLines(const Json& extras,const std::vector<std::string>& professions={}){
    std::vector<std::string> out;
    if(!extras.is_object())return out;
    auto number=[&](const char* key,const char* label){
        auto it=extras.find(key);if(it!=extras.end()&&it->is_number_unsigned())out.push_back(std::string(label)+": "+it->dump());
    };
    number("cost",professions.size()==1&&professions.front()=="Revenant"?"Energy cost":"Resource cost (API)");
    number("initiative","Initiative cost");
    for(const char* key:{"weapon_type","attunement","dual_wield"}){
        auto it=extras.find(key);if(it==extras.end()||!it->is_string())continue;
        auto s=it->template get<std::string>();
        if(s.empty()||s=="None")continue;
        out.push_back(std::string(key==std::string("weapon_type")?"Weapon":key==std::string("attunement")?"Attunement":"Off-hand")+": "+s);
    }
    auto categories=extras.find("categories");
    if(categories!=extras.end()&&categories->is_array()){
        std::string line;
        for(const auto& v:*categories)if(v.is_string()&&!v.template get<std::string>().empty()){
            if(line.size()>240)break;
            if(!line.empty())line+=", ";
            line+=v.template get<std::string>();
        }
        if(!line.empty())out.push_back("Categories: "+line);
    }
    auto conditional=extras.find("traited_facts");
    if(conditional!=extras.end()&&conditional->is_array()&&!conditional->empty())
        out.push_back("Additional trait-dependent facts available");
    return out;
}
// Dye remover has its own API value; callers own evidence of channel presence.
std::string DyeName(int id,const std::string& known);
}
