#pragma once
#include <string>
#include <cstdint>
#include <cstddef>
namespace AlterEgo::GameMemory {
// Fingerprint complete inspected function bodies, not just their prologues.
// This is a structural compatibility check, not cryptographic authentication.
inline uint64_t CodeFingerprint(const unsigned char* bytes,std::size_t size) {
    uint64_t hash=14695981039346656037ull;
    for(std::size_t i=0;i<size;++i) hash=(hash^bytes[i])*1099511628211ull;
    return hash;
}
// Explicitly inspected switch layouts. Unknown image sizes have no switch
// admission; the roster resolver remains independent. PE timestamps are not
// compatibility evidence. Each layout still requires all live checks.
struct SwitchLayout {
    uint32_t imageSize, getter, contextSlot, vtable, entry, view, requestA, requestB;
    uint64_t entryFingerprint, requestAFingerprint, requestBFingerprint;
};
inline constexpr SwitchLayout SwitchLayouts[] = {
    {0x2c52000u,0x94aec0u,0x26888b8u,0x1b7fb18u,0x94b840u,0x4e6470u,0x23c610u,0x23d800u,
     0xfb40a39a2ae09c8aull,0x4ce0a0db41fead16ull,0x76f23b7dcc88f95dull},
    {0x2c69000u,0x94f1f0u,0x269eac8u,0x1b931d0u,0x94fb70u,0x4e96b0u,0x23bf00u,0x23d0f0u,
     0x27a3fbbbdcf009baull,0x9b47535c885ddce4ull,0x81c4b016a2815400ull},
};
inline constexpr const SwitchLayout* FindSwitchLayout(std::size_t imageSize) {
    for (const auto& layout : SwitchLayouts)
        if (layout.imageSize == imageSize) return &layout;
    return nullptr;
}
inline bool PlausibleCharacter(unsigned level,unsigned profession,unsigned race,unsigned gender) {
    return level>=1 && level<=80 && profession>=1 && profession<=9 && race<=4 && gender<=1;
}
// Names are globally unique in GW2; the validated live roster is required
// separately. A known conflicting cached account is still a reason to block.
inline bool CompatibleAccount(const std::string& current,const std::string& target) {
    return current.empty() || target.empty() || current==target;
}
inline bool EligibleTarget(bool gameplay,bool pending,bool activePresent,bool targetPresent,
                           const std::string& active,const std::string& target,
                           const std::string& currentAccount,const std::string& targetAccount) {
    return gameplay && !pending && activePresent && targetPresent && !active.empty() &&
           !target.empty() && active!=target && CompatibleAccount(currentAccount,targetAccount);
}
} // namespace AlterEgo::GameMemory
