#include "TooltipCore.h"
#include <cctype>

// Runtime presentation helpers; not part of the public data or seed target.
namespace AlterEgo::TooltipCore {
std::string EntityName(const std::string& known,const std::string& stored) {
    return known.empty()?stored:known;
}

std::string StripGW2Markup(const std::string& text) {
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

std::string WithoutMarkedFlavor(std::string text) {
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

std::string InstalledUpgradeDescription(const std::string& raw) {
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

std::string ConfiguredEquipmentDescription(const std::string& raw) {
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

static std::string LowerAscii(std::string value){
    for(auto& c:value)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');
    return value;
}
bool BagNameStatesCapacity(const std::string& name,uint32_t capacity){
    const auto lower=LowerAscii(name);
    for(const auto* separator:{" ","-"}){
        const auto token=std::to_string(capacity)+separator+"slot";
        size_t at=0;
        while((at=lower.find(token,at))!=std::string::npos){
            auto end=at+token.size();
            if(end<lower.size()&&lower[end]=='s')++end;
            if((at==0||!std::isalnum(static_cast<unsigned char>(lower[at-1])))&&
               (end==lower.size()||!std::isalnum(static_cast<unsigned char>(lower[end]))))return true;
            ++at;
        }
    }
    return false;
}
std::string BagDescriptionWithoutCapacity(const std::string& raw,uint32_t capacity){
    const auto plain=StripGW2Markup(raw);
    const auto first=plain.find_first_not_of(" \t\r\n");
    if(first==std::string::npos)return raw;
    const auto token=std::to_string(capacity)+" slots";
    if(LowerAscii(plain.substr(first,token.size()))!=token)return raw;
    auto end=first+token.size();
    // Only strip a complete leading sentence or line, never meaningful prose.
    if(end<plain.size()&&plain[end]=='.')++end;
    else{
        end=plain.find_first_not_of(" \t\r",end);
        if(end!=std::string::npos&&plain[end]!='\n')return raw;
    }
    if(end==std::string::npos)return {};
    const auto rest=plain.find_first_not_of(" \t\r\n",end);
    return rest==std::string::npos?std::string{}:plain.substr(rest);
}
std::string TrimLine(const std::string& s) {
    const auto start=s.find_first_not_of(" \t\r");
    return start==std::string::npos?std::string{}:s.substr(start,s.find_last_not_of(" \t\r")-start+1);
}

std::vector<ItemDefinitionLine> CompactInstalledLines(const std::vector<ItemDefinitionLine>& lines) {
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

std::vector<UpgradeGroup> GroupUpgrades(const std::vector<UpgradeEntry>& entries) {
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

std::optional<std::pair<std::string,int64_t>> FlatBonus(const std::string& line) {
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

bool AccumulateFlatBonuses(std::map<std::string,int64_t>& total,const std::vector<ItemDefinitionLine>& lines,size_t count) {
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

std::string DyeName(int id,const std::string& known) {
    if(id==0)return "Empty";
    if(id==1)return "Dye Remover";
    return known;
}
}
