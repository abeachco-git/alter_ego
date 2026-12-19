#pragma once
#include <nlohmann/json.hpp>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <vector>
namespace AlterEgo::Cache::CharacterCacheNumbers {
// JSON get<T>() narrows numeric values without checking the target range.
// Do not let an invalid durable coordinate become another positive ID.
template<class T> T Integer(const nlohmann::json& value){
    static_assert(std::is_integral_v<T>&&!std::is_same_v<T,bool>);
    if(!value.is_number_integer())throw std::runtime_error("Invalid cached character number");
    if(value.is_number_unsigned()){
        const auto n=value.get<uint64_t>();
        if(n>static_cast<uint64_t>((std::numeric_limits<T>::max)()))
            throw std::runtime_error("Cached character number outside range");
        return static_cast<T>(n);
    }
    const auto n=value.get<int64_t>();
    if constexpr(std::is_unsigned_v<T>){
        if(n<0||static_cast<uint64_t>(n)>static_cast<uint64_t>((std::numeric_limits<T>::max)()))
            throw std::runtime_error("Cached character ID outside range");
    }else if(n<(std::numeric_limits<T>::min)()||n>(std::numeric_limits<T>::max)())
        throw std::runtime_error("Cached character number outside range");
    return static_cast<T>(n);
}
inline std::vector<uint32_t> Ids(const nlohmann::json& value){
    if(!value.is_array())throw std::runtime_error("Invalid cached character ID list");
    std::vector<uint32_t> out;
    for(const auto& id:value)out.push_back(Integer<uint32_t>(id));
    return out;
}
}
