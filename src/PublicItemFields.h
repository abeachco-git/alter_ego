#pragma once
// Shared source validation; no private inventory scopes, observations or freshness policy.
#include <nlohmann/json.hpp>
#include <cstdint>
#include <stdexcept>
#include <string>
namespace AlterEgo::NativeInventory {
using Json=nlohmann::json;
inline uint32_t ItemId(const Json& j) {
    if(!j.is_number_integer()) throw std::runtime_error("Invalid item ID");
    const auto n=j.get<int64_t>();
    if(n<=0||n>4294967295LL)throw std::runtime_error("Invalid item ID");
    return static_cast<uint32_t>(n);
}
struct ItemFlags {bool known=false,accountBound=false,soulbound=false,bindOnUse=false;};
inline ItemFlags ParseFlags(const Json& flags){
    if(!flags.is_array())throw std::runtime_error("Invalid flags");
    ItemFlags f;f.known=true;
    for(const auto& v:flags){auto s=v.get<std::string>();
        if(s=="AccountBound")f.accountBound=true;
        if(s=="SoulbindOnAcquire"||s=="SoulBindOnAcquire")f.soulbound=true;
        if(s=="AccountBindOnUse"||s=="SoulBindOnUse"||s=="SoulbindOnUse")f.bindOnUse=true;
    }return f;
}
}
