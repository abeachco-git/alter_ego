#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace AlterEgo {
struct Character;
struct SavedBuild;
namespace CharacterIdentity { struct Selection; }
namespace CharacterRosterView {
// Presentation owns only the roster search projection and drag gesture.
// Application selection, navigation, and recognition evidence stay with their owners.
struct Appearance {
    bool compact,crafting,age,playtime,lastLogin;
    int birthdayMode;
};
struct MatchPresentation {
    const std::string& id;
    const std::string& name;
    const std::string& tooltip;
    const std::vector<std::string>& warnings;
    bool show,full;
    bool requirementsMatch=false;
    bool Matches()const{return full||requirementsMatch;}
    std::string Label()const{return Matches()?"Matches - "+name:name;}
};
struct Actions {
    void (*select)(int);
    void (*invalidateDetails)();
    int (*activeBuildIndex)(const Character&);
    bool (*specMismatch)(const Character&);
    const char* (*specName)(uint32_t);
    MatchPresentation (*match)(const Character&);
    const SavedBuild* (*contextLoadout)(const Character&);
    void (*blankContext)();
};
void Render(const std::shared_ptr<const std::vector<Character>>& charactersSnapshot,float width,
    char (&search)[128],const CharacterIdentity::Selection& selection,
    const std::string& accountFilter,const std::string& currentName,const std::string& memoryAccount,
    uint32_t liveSpecialization,const Appearance& appearance,const Actions& actions);
void RenderHeaderMetadata(const Character& ch,float width);
void RenderPending(const std::vector<std::string>& pendingNames,float& width,char (&search)[128],
    const std::string& accountFilter,void (*blankContext)(),bool (*saveSettings)());
}
}
