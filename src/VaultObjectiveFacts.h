#pragma once
#include <string>
#include <string_view>
namespace AlterEgo::VaultObjectiveFacts {
struct Fact { int period; std::string_view track,title; int acclaim; std::string_view expansion; };
inline constexpr Fact Facts[] = {
#include "WikiVaultObjectiveFacts.inc"
};
inline std::string Description(int period,std::string_view track,std::string_view title,int acclaim){
    for(const auto& fact:Facts)
        if(fact.period==period&&fact.track==track&&fact.title==title&&fact.acclaim==acclaim)
            return "Requires the "+std::string(fact.expansion)+" expansion.";
    return {};
}
}
