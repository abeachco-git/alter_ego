#pragma once
// Host-only vendor prefix groups. Validate every actual source page;
// a syntactically valid group is not evidence of source coverage.
#include <algorithm>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
namespace AlterEgo::WikiSeedHost {
using VendorPrefixGroup=std::vector<std::string>;
inline char FoldVendorPrefix(char c){
    return c>='a'&&c<='z'?static_cast<char>(c-('a'-'A')):c;
}
// Historic evidence folded every character. The qualified source folds
// only the first character; later literal characters are exact.
inline bool VendorPrefixStarts(std::string_view name,std::string_view prefix,bool caseAware=false){
    if(name.size()<prefix.size())return false;
    for(size_t i=0;i<prefix.size();++i)
        if((caseAware&&i>0)?name[i]!=prefix[i]:FoldVendorPrefix(name[i])!=FoldVendorPrefix(prefix[i]))return false;
    return true;
}
inline void ValidateVendorPrefixGroup(const VendorPrefixGroup& group,bool extended=false,bool caseAware=false){
    // A bounded, closed alphabet; do not inject arbitrary source-provided
    // strings into SMW conditions. Non-ASCII and unqualified punctuation
    // remain explicit separate discovery requirements.
    if(group.empty()||group.size()>10)throw std::runtime_error("Invalid vendor prefix group size");
    for(size_t i=0;i<group.size();++i){
        const auto& prefix=group[i];
        if(prefix.empty()||prefix.size()>(extended?4u:2u)||!std::all_of(prefix.begin(),prefix.end(),[extended](char c){
            return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='"'||
                (extended&&(c==' '||c=='\''||c=='-'||c=='.'||c=='('||c==')'));
        }))throw std::runtime_error("Invalid vendor prefix group token");
        for(size_t j=0;j<i;++j)
            if(VendorPrefixStarts(prefix,group[j],caseAware)||VendorPrefixStarts(group[j],prefix,caseAware))
                throw std::runtime_error("Overlapping vendor prefix group");
    }
}
inline std::string VendorPartitionPredicate(const VendorPrefixGroup& group,
        std::string_view property="Has vendor",bool extended=false,bool caseAware=false){
    ValidateVendorPrefixGroup(group,extended,caseAware);
    if(property!="Has vendor"&&property!="Contains item"&&property!="Is part of collection")
        throw std::runtime_error("Invalid collection predicate property");
    std::string result="[["+std::string(property)+"::";
    for(size_t i=0;i<group.size();++i){
        if(i)result+="||";
        result+="~"+group[i]+"*";
    }
    return result+"]]";
}
// Deliberately favor new alphabetic coverage before the A-heavy retained
// global capture. These estimates are not a completeness contract.
inline const std::vector<VendorPrefixGroup>& VendorPartitionPlan(){
    static const std::vector<VendorPrefixGroup> plan={
        {"B"},{"S"},{"C"},{"M"},{"T"},{"R"},{"D"},{"E"},{"F"},{"G"},
        {"H"},{"I"},{"K"},{"L"},{"N"},{"O"},{"P"},{"W"},
        {"J","Q","U","V"},{"X","Y","Z"},
        {"0","1","2","3","4","5","6","7","8","9"},{"\""},
        {"Ar"},{"Ap"},{"Al","An"},{"Ag","Ac"},{"Ab","Ad","Ae","Af"},
        {"Aa","Ah","Ai","Aj","Ak"},{"Am","Ao","Aq"},{"As","At","Au","Av"},
        {"Aw","Ax","Ay","Az"}
    };
    return plan;
}
inline bool MatchesVendorPrefixGroup(std::string_view name,const VendorPrefixGroup& group,bool caseAware=false){
    return std::any_of(group.begin(),group.end(),[&](const auto& prefix){return VendorPrefixStarts(name,prefix,caseAware);});
}
// Preserve the historic plan exactly when replaying old records. A repair
// adds only omitted lowercase children, not traversed uppercase children.
inline std::vector<VendorPrefixGroup> RefineCollectionGroup(const VendorPrefixGroup& group,
        bool caseAware=false,bool missingLowerOnly=false,bool excludeLeadingSpace=false){
    std::vector<VendorPrefixGroup> out;
    if(group.size()>1){
        if(!missingLowerOnly)for(const auto& prefix:group)
            if(!excludeLeadingSpace||prefix.empty()||prefix.front()!=' ')out.push_back({prefix});
        return out;
    }
    const auto prefix=group.empty()?std::string{}:group.front();
    if(prefix.size()>=4||(missingLowerOnly&&prefix.empty())||
        (excludeLeadingSpace&&!prefix.empty()&&prefix.front()==' '))return out;
    constexpr std::string_view legacy="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789\" '-.()";
    constexpr std::string_view lower="abcdefghijklmnopqrstuvwxyz";
    VendorPrefixGroup batch;
    auto add=[&](char letter){
        // New collection policy excludes only leading space. Keep internal
        // spaces and every other supported literal, and replay old plans exactly.
        if(excludeLeadingSpace&&prefix.empty()&&letter==' ')return;
        batch.push_back(prefix+letter);
        if(batch.size()==10){out.push_back(std::move(batch));batch.clear();}
    };
    if(missingLowerOnly){for(char letter:lower)add(letter);}
    else if(caseAware&&!prefix.empty()){
        for(size_t i=0;i<26;++i){add(legacy[i]);add(lower[i]);}
        for(size_t i=26;i<legacy.size();++i)add(legacy[i]);
    }else for(char letter:legacy)add(letter);
    if(!batch.empty())out.push_back(std::move(batch));
    return out;
}
}
