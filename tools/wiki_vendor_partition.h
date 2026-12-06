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
inline bool VendorPrefixStarts(std::string_view name,std::string_view prefix){
    return name.size()>=prefix.size()&&std::equal(prefix.begin(),prefix.end(),name.begin(),
        [](char a,char b){return FoldVendorPrefix(a)==FoldVendorPrefix(b);});
}
inline void ValidateVendorPrefixGroup(const VendorPrefixGroup& group,bool extended=false){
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
            if(VendorPrefixStarts(prefix,group[j])||VendorPrefixStarts(group[j],prefix))
                throw std::runtime_error("Overlapping vendor prefix group");
    }
}
inline std::string VendorPartitionPredicate(const VendorPrefixGroup& group,
        std::string_view property="Has vendor",bool extended=false){
    ValidateVendorPrefixGroup(group,extended);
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
inline bool MatchesVendorPrefixGroup(std::string_view name,const VendorPrefixGroup& group){
    return std::any_of(group.begin(),group.end(),[&](const auto& prefix){return VendorPrefixStarts(name,prefix);});
}
}
