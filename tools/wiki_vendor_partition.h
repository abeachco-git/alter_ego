#pragma once
// Host-only vendor prefix groups. The live source must separately qualify
// each predicate form; a valid local group is not evidence of source coverage.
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
inline void ValidateVendorPrefixGroup(const VendorPrefixGroup& group){
    // A bounded, closed alphabet; do not inject arbitrary source-provided
    // strings into SMW conditions. Non-ASCII and unqualified punctuation
    // remain explicit separate discovery requirements.
    if(group.empty()||group.size()>10)throw std::runtime_error("Invalid vendor prefix group size");
    for(size_t i=0;i<group.size();++i){
        const auto& prefix=group[i];
        if(prefix.empty()||prefix.size()>2||!std::all_of(prefix.begin(),prefix.end(),[](char c){
            return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='"';
        }))throw std::runtime_error("Invalid vendor prefix group token");
        for(size_t j=0;j<i;++j)
            if(VendorPrefixStarts(prefix,group[j])||VendorPrefixStarts(group[j],prefix))
                throw std::runtime_error("Overlapping vendor prefix group");
    }
}
inline std::string VendorPartitionPredicate(const VendorPrefixGroup& group){
    ValidateVendorPrefixGroup(group);
    std::string result="[[Has vendor::";
    for(size_t i=0;i<group.size();++i){
        if(i)result+="||";
        result+="~"+group[i]+"*";
    }
    return result+"]]";
}
inline bool MatchesVendorPrefixGroup(std::string_view name,const VendorPrefixGroup& group){
    return std::any_of(group.begin(),group.end(),[&](const auto& prefix){return VendorPrefixStarts(name,prefix);});
}
}
