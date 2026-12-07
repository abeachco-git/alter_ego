#pragma once
// Exact source-page envelopes and bounded source-specific supplementary facts.
// An independently usable fact is not a complete rotation or objective list.
#include "UntrustedInput.h"
#include "WikiRotationStore.h"
#include "WikiVaultFactStore.h"
#include <map>
#include <string_view>
namespace AlterEgo::WikiConsumers {
using Dataset=RefreshEngine::ReferenceDataset;
struct Source {Dataset dataset;const char* title;int64_t pageId;const char* query;};
inline constexpr Source Sources[]={
    {Dataset::RaidBounties,"Template:Daily Raid Bounties",412854,"Template%3ADaily%20Raid%20Bounties"},
    {Dataset::DailyFractals,"Template:Daily Fractal Schedule",200492,"Template%3ADaily%20Fractal%20Schedule"},
    {Dataset::RecommendedFractals,"Template:Daily Recommended Fractal Schedule",227687,"Template%3ADaily%20Recommended%20Fractal%20Schedule"},
    {Dataset::FractalScales,"Template:Fractal info",276231,"Template%3AFractal%20info"},
    {Dataset::VaultReference,"Wizard's Vault/List of objectives",368905,"Wizard%27s%20Vault%2FList%20of%20objectives"}
};
inline const Source& Spec(Dataset d){
    for(const auto& s:Sources)if(s.dataset==d)return s;
    throw std::invalid_argument("Unknown Wiki consumer source");
}
inline std::string Trim(std::string_view s){
    const auto first=s.find_first_not_of(" \t\r\n");
    return first==std::string_view::npos?std::string{}:std::string(s.substr(first,s.find_last_not_of(" \t\r\n")-first+1));
}
inline std::vector<std::string> Split(std::string_view text,char sep,size_t cap=512){
    std::vector<std::string> out;
    size_t i=0;
    for(;;){
        if(out.size()>=cap)throw std::length_error("Wiki source field limit");
        const auto p=text.find(sep,i);
        out.push_back(Trim(text.substr(i,p==std::string_view::npos?p:p-i)));
        if(p==std::string_view::npos)return out;
        i=p+1;
    }
}
inline std::optional<int64_t> Number(std::string_view s,int64_t max=INT64_MAX){
    if(s.empty()||s.size()>19)return {};
    int64_t n=0;
    for(char c:s){if(c<'0'||c>'9'||n>(max-(c-'0'))/10)return {};n=n*10+c-'0';}
    return n;
}
inline int64_t Positive(const Untrusted::Json& j){
    if(!j.is_number_integer()||(j.is_number_unsigned()&&j.get<uint64_t>()>INT64_MAX))return 0;
    return std::max<int64_t>(0,j.get<int64_t>());
}
struct Page {std::string text;int64_t revision=0;};
inline Page ReadPage(const std::string& body,const Source& source){
    auto j=Untrusted::Parse(body,Untrusted::Wiki);
    if(!j.is_object()||j.contains("warnings")||j.contains("error")||j.contains("continue"))
        throw std::runtime_error("Unqualified Wiki source envelope");
    const auto& p=j.at("parse");
    const auto revision=Positive(p.at("revid"));
    if(p.at("title")!=source.title||Positive(p.at("pageid"))!=source.pageId||!revision)
        throw std::runtime_error("Unexpected Wiki source identity");
    auto text=p.at("wikitext").at("*").get<std::string>();
    if(text.empty()||text.find('\0')!=std::string::npos||text.size()>Untrusted::Wiki.bytes)
        throw std::runtime_error("Invalid Wiki source text");
    // Ignore comments, including disabled examples, without joining tokens.
    size_t pos=0;
    while((pos=text.find("<!--",pos))!=std::string::npos){
        const auto end=text.find("-->",pos+4);
        if(end==std::string::npos){text.resize(pos);break;}
        for(size_t i=pos;i<end+3;++i)if(text[i]!='\n'&&text[i]!='\r')text[i]=' ';
        pos=end+3;
    }
    return {std::move(text),revision};
}
// Only literal display text and simple Wiki links are qualified. Never
// interpret templates, HTML, categories, file transclusions or guessed aliases.
inline std::string Plain(std::string_view input){
    std::string out;
    for(size_t i=0;i<input.size();){
        if(input.substr(i,2)=="[["){
            const auto end=input.find("]]",i+2);
            if(end==std::string_view::npos)return {};
            auto link=input.substr(i+2,end-i-2);
            if(link.find_first_of("[]{}<>")!=std::string_view::npos)return {};
            auto pipe=link.find('|');
            auto target=link.substr(0,pipe);
            if(target.empty()||target.find(':')!=std::string_view::npos)return {};
            if(pipe!=std::string_view::npos){
                link.remove_prefix(pipe+1);
                if(link.empty()||link.find('|')!=std::string_view::npos)return {};
            }
            out+=link;i=end+2;
        }else{
            char c=input[i++];
            if(c=='['||c==']'||c=='{'||c=='}'||c=='<'||c=='>'||c=='|'||c=='&')return {};
            out+=c;
        }
        if(out.size()>960)return {};
    }
    out=Trim(out);
    return RefreshEngine::ValidExactText(out)?out:std::string{};
}
using Fields=std::map<std::string,std::string>;
// Each template is isolated from the next row. Malformed neighbor templates
// cannot consume a later row or transfer its context.
inline Fields TemplateFields(std::string_view block,std::string_view name){
    if(block.substr(0,name.size())!=name)return {};
    auto rest=block.substr(name.size());
    if(rest.empty()||rest.find_first_not_of(" \t\r\n") == std::string_view::npos)return {};
    size_t i=rest.find_first_not_of(" \t\r\n");
    if(rest[i]!='|')return {};
    Fields fields;
    std::set<std::string> ambiguous;
    size_t fieldCount=0;
    size_t start=i+1;
    int links=0,braces=0;
    auto field=[&](size_t end){
        auto s=rest.substr(start,end-start);const auto eq=s.find('=');
        if(++fieldCount>24)return false;
        if(eq==std::string_view::npos)return true; // unsupported optional field
        auto key=Trim(s.substr(0,eq));auto val=Trim(s.substr(eq+1));
        if(key.empty()||key.size()>80)return true;
        if(val.size()>4096||fields.count(key)||ambiguous.count(key)){
            fields.erase(key);ambiguous.insert(std::move(key));return true;
        }
        fields.emplace(std::move(key),std::move(val));return true;
    };
    for(i=start;i<rest.size();++i){
        auto pair=rest.substr(i,2);
        if(pair=="[["){if(++links>1)return {};++i;continue;}
        if(pair=="]]"){if(--links<0)return {};++i;continue;}
        if(pair=="{{"){if(++braces>8)return {};++i;continue;}
        if(pair=="}}"){
            if(braces){--braces;++i;continue;}
            if(links||!field(i))return {};
            return fields;
        }
        if(rest[i]=='|'&&!links&&!braces){if(!field(i))return {};start=i+1;}
    }
    return {};
}
inline std::string Field(const Fields& f,const char* key){const auto it=f.find(key);return it==f.end()?std::string{}:it->second;}
inline int Period(std::string_view s){return s=="Daily"?0:s=="Weekly"?1:s=="Special"?2:-1;}
inline bool Track(std::string_view s){return s=="PvE"||s=="PvP"||s=="WvW";}
inline VaultObjectiveFacts::Snapshot Vault(const Page& p,int64_t now){
    using namespace VaultObjectiveFacts;
    constexpr std::string_view header="{{Wizard's Vault objective table header";
    constexpr std::string_view row="{{Wizard's Vault objective table row";
    Snapshot out;
    int heading=-1,period=-1;
    std::string headingTrack,track;
    auto lines=Split(p.text,'\n',65536);
    for(size_t i=0;i<lines.size();++i){
        const auto& line=lines[i];
        if(line.rfind("==",0)==0){
            size_t n=line.find_first_not_of('=');
            if(n!=std::string::npos&&line.size()>=n*2&&line.substr(line.size()-n)==std::string(n,'=')){
                auto h=Trim(std::string_view(line).substr(n,line.size()-n*2));
                if(n==2){heading=Period(h);headingTrack.clear();}
                else if(n==3){headingTrack=Track(h)?h:std::string{};}
            }
            period=-1;track.clear();continue;
        }
        if(line.rfind("|}",0)==0){period=-1;track.clear();continue;}
        const bool isHeader=line.rfind(header,0)==0,isRow=line.rfind(row,0)==0;
        if(!isHeader&&!isRow)continue;
        std::string block=line;
        // The next top-level row/header is a recovery boundary.
        for(size_t j=i+1;j<lines.size()&&j-i<=64;++j){
            const auto& next=lines[j];
            if(next.rfind(header,0)==0||next.rfind(row,0)==0||next.rfind("==",0)==0||next.rfind("|}",0)==0)break;
            if(block.size()+next.size()>16384)break;
            block+="\n"+next;
        }
        auto fields=TemplateFields(block,isHeader?header:row);
        if(isHeader){
            const auto t=Field(fields,"title"),mode=Field(fields,"game mode");
            period=t.empty()?heading:Period(t);
            track=mode.empty()?headingTrack:mode;
            if(fields.empty()||(heading>=0&&period!=heading)||!Track(track)||
               (!headingTrack.empty()&&headingTrack!=track)){period=-1;track.clear();}
            continue;
        }
        if(period<0||!Track(track)||fields.empty())continue;
        auto title=Plain(Field(fields,"name")),desc=Plain(Field(fields,"description"));
        const auto reward=Number(Field(fields,"astral acclaim"),10000);
        const auto id=Number(Field(fields,"id"),UINT32_MAX);
        if(title.empty()||!reward||!*reward)continue;
        constexpr std::string_view access=" can be accessed with the ",suffix=" expansion.";
        const auto pos=desc.find(access);
        if(pos==std::string::npos||pos==0||pos>100||desc.size()<=pos+access.size()+suffix.size()||
           desc.compare(desc.size()-suffix.size(),suffix.size(),suffix)!=0)continue;
        auto expansion=desc.substr(pos+access.size(),desc.size()-pos-access.size()-suffix.size());
        Observation o{period,track,std::move(title),static_cast<int>(*reward),std::move(expansion),
            static_cast<uint32_t>(id.value_or(0)),now,p.revision,false};
        if(Valid(o,now)){if(out.size()>=2000)throw std::length_error("Vault source row limit");out.push_back(std::move(o));}
    }
    return out;
}
struct RotationFact {Dataset kind;int row=0,slot=0;std::string name;int scale=0;int64_t observed=0,revision=0;};
using RotationFacts=std::vector<RotationFact>;
inline bool Valid(const RotationFact& f,int64_t now){
    if(f.observed<=0||f.observed>now||f.revision<=0)return false;
    using R=Dataset;
    switch(f.kind){
    case R::RaidBounties:return f.row>=0&&f.row<4&&f.slot>=0&&f.slot<(f.row==0||f.row==3?6:12)&&!f.scale&&WikiRotations::NameValid(f.name);
    case R::DailyFractals:return f.row>=0&&f.row<15&&f.slot>=0&&f.slot<3&&!f.scale&&WikiRotations::NameValid(f.name);
    case R::RecommendedFractals:return f.row>=0&&f.row<15&&f.slot>=0&&f.slot<3&&f.name.empty()&&f.scale>=f.slot*25+1&&f.scale<=(f.slot+1)*25;
    case R::FractalScales:return f.row>=1&&f.row<=100&&!f.slot&&f.scale==f.row&&WikiRotations::NameValid(f.name);
    default:return false;
    }
}
inline RotationFacts Rotation(const Page& p,Dataset kind,int64_t now){
    RotationFacts out;
    auto add=[&](int row,int slot,std::string name,int scale){
        RotationFact f{kind,row,slot,std::move(name),scale,now,p.revision};
        if(Valid(f,now))out.push_back(std::move(f));
    };
    if(kind==Dataset::RaidBounties){
        constexpr std::string_view marker="{{#switch: $set";
        std::vector<size_t> switches;size_t pos=0;
        while((pos=p.text.find(marker,pos))!=std::string::npos){switches.push_back(pos);pos+=marker.size();if(switches.size()>4)return {};}
        if(switches.size()!=4)return {};
        for(size_t c=0;c<4;++c){
            auto start=switches[c]+marker.size(),end=p.text.find("}}",start);
            if(end==std::string::npos||(c+1<4&&end>=switches[c+1]))continue;
            for(auto& line:Split(std::string_view(p.text).substr(start,end-start),'\n')){
                if(line.empty()||line[0]!='|')continue;
                const auto eq=line.find('=');if(eq==std::string::npos)continue;
                auto n=Number(Trim(std::string_view(line).substr(1,eq-1)),12);
                constexpr std::string_view prefix="[[Daily Raid Bounties#Raid Bounty: ",suffix="|Raid Bounty:]]";
                auto value=Trim(std::string_view(line).substr(eq+1));
                if(!n||!*n||value.compare(0,prefix.size(),prefix)!=0)continue;
                const auto close=value.find(suffix,prefix.size());
                if(close==std::string::npos)continue;
                const auto anchor=std::string_view(value).substr(prefix.size(),close-prefix.size());
                if(anchor.empty()||anchor.find_first_of("[]|")!=std::string_view::npos)continue;
                // The template follows the exact bounty anchor with a
                // separate encounter link. It is not part of the name.
                add(static_cast<int>(c),static_cast<int>(*n-1),Plain(anchor),0);
            }
        }
    }else if(kind==Dataset::DailyFractals||kind==Dataset::RecommendedFractals){
        constexpr std::string_view marker="{{#arraymap:",endMarker="\n|\\n|$set|";
        const auto start=p.text.find(marker);
        if(start==std::string::npos||p.text.find(marker,start+marker.size())!=std::string::npos)return {};
        const auto end=p.text.find(endMarker,start+marker.size());
        if(end==std::string::npos)return {};
        const auto rows=Split(Trim(std::string_view(p.text).substr(start+marker.size(),end-start-marker.size())),'\n');
        if(rows.size()!=15)return {}; // missing ordinal identity cannot be reconstructed
        for(size_t i=0;i<rows.size();++i){
            const auto fields=Split(rows[i],',',16);if(fields.size()!=3)continue;
            for(size_t s=0;s<3;++s){
                if(kind==Dataset::DailyFractals)add(i,s,Plain(fields[s]),0);
                else if(const auto n=Number(fields[s],100))add(i,s,"",static_cast<int>(*n));
            }
        }
    }else if(kind==Dataset::FractalScales){
        std::map<int,std::set<std::string>> forward,reverse;
        for(auto& line:Split(p.text,'\n',65536)){
            if(line.empty()||line[0]!='|')continue;
            const auto eq=line.find('=');if(eq==std::string::npos)continue;
            auto a=Trim(std::string_view(line).substr(1,eq-1)),b=Trim(std::string_view(line).substr(eq+1));
            if(a.empty()||b.empty())continue;
            const bool reversed=a[0]>='0'&&a[0]<='9';
            const auto name=Plain(reversed?b:a);
            if(!WikiRotations::NameValid(name))continue;
            auto nums=Split(reversed?a:b,reversed?'|':',',16);
            if(nums.size()!=4)continue;
            for(const auto& value:nums){
                const auto n=Number(value,100);if(!n||!*n)continue;
                (reversed?reverse:forward)[static_cast<int>(*n)].insert(name);
            }
        }
        for(const auto& [n,names]:forward){
            auto other=reverse.find(n);
            if(names.size()==1&&other!=reverse.end()&&names==other->second)add(n,0,*names.begin(),n);
        }
    }
    return out;
}
}
