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
inline std::string EntityName(const std::string& known,const std::string& stored={}){
    return known.empty()?stored:known;
}
enum class ItemContext { Standalone, InstalledUpgrade, ConfiguredEquipment };
inline std::string StripGW2Markup(const std::string& text) {
    std::string result;
    result.reserve(text.size());
    size_t i = 0;
    while (i < text.size()) {
        if (text[i] == '<') {
            // Find closing >
            size_t end = text.find('>', i);
            if (end != std::string::npos) {
                std::string tag = text.substr(i, end - i + 1);
                // Convert <br> to newline
                if (tag == "<br>" || tag == "<br/>" || tag == "<br />") {
                    result += '\n';
                }
                // Skip all other tags (<c=@...>, </c>, etc.)
                i = end + 1;
                continue;
            }
        }
        result += text[i];
        i++;
    }
    return result;
}
// Remove explicitly marked flavor spans only in an equipment description.
// Malformed markup and unidentified prose are not evidence of flavor.
inline std::string WithoutMarkedFlavor(std::string text){
    const std::string open="<c=@flavor>", close="</c>";
    size_t at=0;
    while((at=text.find(open,at))!=std::string::npos){
        const auto end=text.find(close,at+open.size());
        if(end==std::string::npos)break;
        if(text.find("<c=",at+open.size())<end){at+=open.size();continue;}
        text.erase(at,end+close.size()-at);
    }
    return text;
}
// Only remove known nonfunctional instructions/classification. Preserve
// unknown descriptions and effects, even when mixed with known boilerplate.
// This policy also applies to cosmetic boilerplate stored as a buff description.
inline std::string InstalledUpgradeDescription(const std::string& raw){
    auto text=StripGW2Markup(raw);
    const auto trim=[](std::string value){
        const auto first=value.find_first_not_of(" \t\r\n");
        if(first==std::string::npos)return std::string{};
        return value.substr(first,value.find_last_not_of(" \t\r\n")-first+1);
    };
    const char* boilerplate[]={
        "Double-click to apply to an unused infusion slot.",
        "Used by artificers to craft more powerful agony infusions.",
        "Double-click to apply to a piece of armor.",
        "Double-click to apply to a weapon.",
        "Double-click to apply to an unused upgrade slot.",
        "Double-click to apply to a gathering tool.",
        "Double-click to apply to an unused enrichment slot.",
        "Stats may be changed in the Mystic Forge.",
        "Infuses character with a cosmic aura.",
        "Alters the energy color of the right Eikasia, Mists-Grasper hand.",
        "Alters the energy color of the left Eikasia, Mists-Grasper hand."
    };
    for(const auto* sentence:boilerplate){
        const std::string known=sentence;
        size_t at=0;
        while((at=text.find(known,at))!=std::string::npos){
            const auto end=at+known.size();
            if((at==0||text[at-1]==' '||text[at-1]=='\n')&&
               (end==text.size()||text[end]==' '||text[end]=='\r'||text[end]=='\n')){
                text.erase(at,known.size());
            }else at=end;
        }
    }
    std::string result;
    size_t start=0;
    while(start<text.size()){
        const auto end=text.find('\n',start);
        const auto line=trim(text.substr(start,end==std::string::npos?end:end-start));
        if(!line.empty()&&line!="Element: Potence"&&line!="Element: Skill"&&line!="Element: Control"){
            if(!result.empty())result+='\n';
            result+=line;
        }
        if(end==std::string::npos)break;
        start=end+1;
    }
    return result;
}
// Ordinary equipment descriptions can contain unmarked flavor. Suppress
// positively identified text, not arbitrary raw descriptions that may be effects.
inline std::string ConfiguredEquipmentDescription(const std::string& raw){
    auto text=WithoutMarkedFlavor(raw);
    const std::string plain=StripGW2Markup(text);
    const char* knownFlavor[]={
        "Swirls around your finger, a constant reminder of the impact an individual can have.",
        "The fulfillment of a legacy spanning thousands of years flies alongside you.",
        "This armor attempts to channel the power of the envoys."
    };
    for(const auto* flavor:knownFlavor)if(plain==flavor)return {};
    return InstalledUpgradeDescription(text);
}
// Normalize complete display lines, not substrings. Preserve conditional prose
// and ordered tier bonuses; only identical lines from distinct source fields
// are redundant. Keep identical rows within one source (unknown semantics).
inline std::string TrimLine(const std::string& s){
    const auto start=s.find_first_not_of(" \t\r");
    return start==std::string::npos?std::string{}:s.substr(start,s.find_last_not_of(" \t\r")-start+1);
}
inline std::vector<ItemDefinitionLine> CompactInstalledLines(const std::vector<ItemDefinitionLine>& lines){
    std::vector<ItemDefinitionLine> out;
    std::map<std::string,unsigned> sources;
    for(const auto& line:lines){
        auto text=StripGW2Markup(line.text);
        size_t start=0;
        while(start<=text.size()){
            const auto end=text.find('\n',start);
            auto value=TrimLine(text.substr(start,end==std::string::npos?end:end-start));
            if(!value.empty()){
                std::string key;bool space=false;
                for(char c:value){if(c==' '||c=='\t'){space=true;continue;}if(space&&!key.empty())key+=' ';space=false;key+=c;}
                const auto prior=sources.find(key);
                if(prior==sources.end()||prior->second==line.part){
                    out.push_back({line.part,key});sources.emplace(key,line.part);
                }
            }
            if(end==std::string::npos)break;
            start=end+1;
        }
    }
    return out;
}
enum class UpgradeKind { Rune, Sigil, Infusion, Enrichment, Other };
struct UpgradeEntry {UpgradeKind kind;uint32_t id=0;std::string name,attribute;};
struct UpgradeGroup {UpgradeEntry entry;size_t count=1;};
inline std::vector<UpgradeGroup> GroupUpgrades(const std::vector<UpgradeEntry>& entries){
    std::vector<UpgradeGroup> out;
    for(const auto& row:entries){
        // Name-only evidence cannot establish exact identity. A flexible
        // attribute requirement is grouped only with the identical requirement.
        auto prior=std::find_if(out.begin(),out.end(),[&](const auto& group){
            const auto& g=group.entry;
            return (row.id||!row.attribute.empty())&&g.kind==row.kind&&g.id==row.id&&g.attribute==row.attribute;
        });
        if(prior==out.end())out.push_back({row,1});else ++prior->count;
    }
    return out;
}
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
// Only flat positive, explicitly displayed attribute bonuses participate in
// the tooltip subtotal; never infer bonuses from the item name or conditional text.
inline std::optional<std::pair<std::string,int64_t>> FlatBonus(const std::string& line){
    if(line.size()<4||line[0]!='+')return std::nullopt;
    const auto end=line.find(' ');if(end==std::string::npos||end<2)return std::nullopt;
    int64_t n=0;for(size_t i=1;i<end;++i){
        if(line[i]<'0'||line[i]>'9'||n>(std::numeric_limits<int64_t>::max()-(line[i]-'0'))/10)return std::nullopt;
        n=n*10+(line[i]-'0');
    }
    if(!n)return std::nullopt;
    const auto attr=line.substr(end+1);
    static const std::set<std::string> allowed={"Power","Precision","Ferocity","Condition Damage","Expertise","Concentration","Healing Power","Toughness","Vitality","Agony Resistance"};
    if(!allowed.count(attr))return std::nullopt;
    return std::make_pair(attr,n);
}
inline bool AccumulateFlatBonuses(std::map<std::string,int64_t>& total,const std::vector<ItemDefinitionLine>& lines,size_t count){
    if(!count||count>static_cast<size_t>(std::numeric_limits<int64_t>::max()))return false;
    std::map<std::string,int64_t> per;
    for(const auto& line:lines){
        const auto bonus=FlatBonus(line.text);
        // Unknown prose, conditional effects, or conflicting sources cannot
        // establish a complete subtotal. Do not silently add conflicts.
        if(!bonus||!per.emplace(bonus->first,bonus->second).second)return false;
    }
    if(per.empty())return false;
    auto next=total;
    for(const auto& [attr,value]:per){
        if(value>(std::numeric_limits<int64_t>::max()-next[attr])/static_cast<int64_t>(count))return false;
        next[attr]+=value*static_cast<int64_t>(count);
    }
    total=std::move(next);return true;
}
template<class Json> uint32_t PositiveId(const Json& value){
    if(value.is_number_unsigned()){const auto v=value.template get<uint64_t>();return v&&v<=UINT32_MAX?static_cast<uint32_t>(v):0;}
    if(value.is_number_integer()){const auto v=value.template get<int64_t>();return v>0&&v<=UINT32_MAX?static_cast<uint32_t>(v):0;}
    return 0;
}
template<class Json> uint32_t FieldId(const Json& value,const char* field){
    if(!value.is_object())return 0;
    auto it=value.find(field);return it==value.end()?0:PositiveId(*it);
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
    const Json& details,unsigned parts=ItemAll,ItemContext context=ItemContext::Standalone){
    const bool installed=context==ItemContext::InstalledUpgrade;
    const bool configured=context==ItemContext::ConfiguredEquipment;
    const auto text=configured?ConfiguredEquipmentDescription(description):
        installed?InstalledUpgradeDescription(description):description;
    auto out=DefinitionLines(type,rarity,text,details,parts,!installed);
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
template<class Json> std::vector<ItemDefinitionLine> ItemAcquisitionLines(const Json& extras){
    std::vector<ItemDefinitionLine> out;
    if(!extras.is_object())return out;
    auto number=[&](const char* key,const char* label,const char* unit){
        auto it=extras.find(key);if(it==extras.end()||!it->is_number_unsigned()||it->template get<uint64_t>()>UINT32_MAX)return;
        out.push_back({ItemAcquisition,std::string(label)+it->dump()+unit});
    };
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
inline std::string DyeName(int id,const std::string& known){
    if(id==0)return "Empty";
    if(id==1)return "Dye Remover";
    return known;
}
}
