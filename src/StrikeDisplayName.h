#pragma once
#include <string>
#include "ClearsRotation.h"
namespace AlterEgo {
inline std::string StrikeDisplayName(const std::string& canonical,bool compact=true) {
    const auto key = ClearsRotation::Normalize(canonical);
    if (key == "voiceofthefallenandclawofthefallen" ||
        key == "voiceandclawofthefallen" ||
        key == "voiceandclaw" || key == "bears" ||
        key == "voiceofthefallenclawofthefallen")
        return compact?"Bears":"Voice and Claw of the Fallen";
    if (key == "guardiansglade" || key == "kela") return compact?"Kela":"Guardian\'s Glade";
    if (key == "fraenirofjormag" || key == "fraenir") return compact?"Fraenir":"Fraenir of Jormag";
    if (key == "whisperofjormag" || key == "whisper") return compact?"Whisper":"Whisper of Jormag";
    return canonical;
}
} // namespace AlterEgo
