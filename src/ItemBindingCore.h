#pragma once
#include <cstdint>
#include <optional>
#include <string>

namespace AlterEgo::ItemBinding {
// Portable instance facts projected from the canonical Live::DecodeBinding.
// Definition policy never supplies a current predicate.
enum class State { Unknown, Unbound, Account, Character };
struct Facts {
    std::optional<bool> accountBound, characterBound;
    std::optional<uint32_t> acquirePolicy, usePolicy;
    std::optional<std::string> owner;
    bool operator==(const Facts& o) const {
        return accountBound==o.accountBound&&characterBound==o.characterBound&&
            acquirePolicy==o.acquirePolicy&&usePolicy==o.usePolicy&&owner==o.owner;
    }
    bool operator!=(const Facts& o) const {return !(*this==o);}
};
inline bool Valid(const Facts& f){
    return (!f.acquirePolicy||*f.acquirePolicy<=2)&&(!f.usePolicy||*f.usePolicy<=2)&&
        (!f.owner||(f.characterBound==true&&!f.owner->empty()));
}
template<class Decoded> Facts FromDecoded(const Decoded& f){
    return {f.accountBound,f.characterBound,f.acquirePolicy,f.usePolicy,f.owner};
}
inline State Current(const Facts& f){
    if(f.characterBound==true)return State::Character;
    if(f.accountBound==true)return State::Account;
    if(f.accountBound==false&&f.characterBound==false)return State::Unbound;
    return State::Unknown;
}
inline std::string Owner(const Facts& f){
    return f.characterBound==true&&f.owner?*f.owner:std::string{};
}
inline const char* Name(State b){
    switch(b){case State::Unbound:return "Unbound";case State::Account:return "Account bound";
    case State::Character:return "Character bound";default:return "Unknown";}
}
}
