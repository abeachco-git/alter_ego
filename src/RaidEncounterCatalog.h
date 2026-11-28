#pragma once
// Portable raid identity and presentation catalog; exact raw achievement text
// is retained. A short label never becomes an achievement or bit identity.
#include <cstdint>
#include <cctype>
#include <string>
namespace AlterEgo::RaidEncounterCatalog {
struct Encounter { uint32_t wing; const char* api; const char* canonical; const char* label; const char* alias; bool secondary; };
inline constexpr Encounter kEncounters[] = {
    {9128,"Defeat the Vale Guardian.","Vale Guardian","Vale Guardian","",false},
    {9128,"Traverse the Spirit Woods.","Spirit Woods","Spirit Woods","",true},
    {9128,"Destroy Gorseval.","Gorseval the Multifarious","Gorseval","",false},
    {9128,"Cull the bandits to lure out the bandit leader.","","","",false},
    {9128,"Defeat Sabetha the Saboteur.","Sabetha the Saboteur","Sabetha","",false},
    {9147,"Defeat Slothasor.","Slothasor","Sloth","",false},
    {9147,"Protect the caged prisoners.","Bandit Trio","Trio","",true},
    {9147,"Cull the bandits in the ruins.","","","",false},
    {9147,"Defeat Inquisitor Matthias Gabrel.","Matthias Gabrel","Matthias","Inquisitor Matthias Gabrel",false},
    {9182,"Escort Glenna to the stronghold's courtyard.","Escort","Escort","Siege the Stronghold",true},
    {9182,"Defeat McLeod and breach the stronghold.","","","",false},
    {9182,"Destroy the Keep Construct.","Keep Construct","Keep Construct","",false},
    {9182,"Traverse the Twisted Castle.","Twisted Castle","Twisted Castle","",true},
    {9182,"Defeat Xera.","Xera","Xera","",false},
    {9144,"Defeat Cairn the Indomitable.","Cairn the Indomitable","Cairn","",false},
    {9144,"Defeat the Mursaat Overseer.","Mursaat Overseer","Mursaat","",false},
    {9144,"Defeat Samarog.","Samarog","Samarog","",false},
    {9144,"Free the prisoner from his bonds.","Deimos","Deimos","",false},
    {9111,"Defeat the Soulless Horror.","Soulless Horror","Soulless Horror","",false},
    {9111,"Traverse the River of Souls.","River of Souls","River","",true},
    {9111,"Restore the Statue of Ice.","Broken King","Broken King","Statue of Ice",true},
    {9111,"Restore the Statue of Death and Resurrection.","Eater of Souls","Eater","Statue of Death and Resurrection",true},
    {9111,"Restore the Statue of Darkness.","Eyes of Fate and Judgment","Eyes","Statue of Darkness",true},
    {9111,"Defeat Dhuum.","Dhuum","Dhuum","",false},
    {9120,"Destroy the conjured amalgamate.","Conjured Amalgamate","CA","",false},
    {9120,"Make your way through the sorting and appraisal rooms.","Sorting","Sorting","",true},
    {9120,"Defeat the twin largos.","Twin Largos","Twins","Largos",false},
    {9120,"Clear a path through Qadim's minions to the Mythwright Cauldron.","Qadim's Minions","Qadim's Minions","",true},
    {9120,"Defeat Qadim.","Qadim","Qadim","",false},
    {9156,"Get Glenna and the key to Ahdashim's front gate.","Gate","Gate","",true},
    {9156,"Defeat Cardinal Adina.","Cardinal Adina","Adina","",false},
    {9156,"Defeat Cardinal Sabir.","Cardinal Sabir","Sabir","",false},
    {9156,"Defeat Qadim the Peerless.","Qadim the Peerless","Qadim the Peerless","",false},
    {9181,"Cleanse the camp of titanspawn.","Camp","Camp","",true},
    {9181,"Defeat the sentient conduit.","Conduit","Conduit","",true},
    {9181,"Defeat the blighted beast and his empowering allies.","","","",false},
    {9181,"Defeat Decima.","Decima","Decima","",false},
    {9181,"Defeat Greer.","Greer","Greer","",false},
    {9181,"Defeat Ura.","Ura","Ura","",false},
};
inline std::string Fold(const std::string& name) {
    std::string out;
    for(unsigned char c:name) if(std::isalnum(c)) out+=static_cast<char>(std::tolower(c));
    if(out.rfind("raidbounty",0)==0) out.erase(0,10);
    return out;
}
inline const Encounter* Find(const std::string& input) {
    const auto key=Fold(input);
    if(key.empty()) return nullptr;
    for(const auto& entry:kEncounters) {
        if(key==Fold(entry.api) || (*entry.label && (key==Fold(entry.label)||key==Fold(entry.canonical)||(*entry.alias && key==Fold(entry.alias))))) return &entry;
    }
    return nullptr;
}
inline std::string Display(const std::string& name,bool compact=true) {
    if(const auto* e=Find(name)) return compact?e->label:e->canonical;
    return name;
}
inline std::string Identity(const std::string& name) {
    if(const auto* e=Find(name);e && *e->canonical) return Fold(e->canonical);
    return Fold(name);
}
} // namespace AlterEgo::RaidEncounterCatalog
