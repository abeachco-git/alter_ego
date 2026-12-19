#pragma once
#include "CharacterBuildTypes.h"
#include "CharacterIdentityRuntime.h"
#include <array>
namespace AlterEgo::CharacterDetailView {
// Render-thread selection only. Authoritative character acquisition and
// persistence remain with the account and character runtime.
struct State {
    int equipmentTab=0,buildTab=-1,fashionMenuTab=0,buildMenuTab=-1;
    float equipmentScroll=0.f,buildScroll=0.f;
    std::string petSearch;
    int petFilter=0,petMode=0;
    uint32_t selectedPet=0;
};
struct Actions {
    void (*openInventory)(uint32_t);
    void (*saveLive)(const Character&,const BuildTemplate&,int,int);
    void (*equipmentChanged)();
    bool (*canPreview)();
    void (*preview)(const std::string&);
    void (*weaponSkills)(const std::string&,const std::array<std::string,6>&,const SpecLine*,const SkillBar*,const SkillBar*);
    std::string (*buildLink)(const BuildTemplate&);
    void (*specializations)(const BuildTemplate&);
    void (*companions)(const BuildTemplate&);
    void (*skills)(const BuildTemplate&,bool);
};
// Render-owned portrait cache; explicit selection and backup restore invalidate it.
void RenderCharacterAvatar(const Character& ch,float size);
void RenderHeader(const Character& ch,State& state);
void InvalidatePortrait(const std::string& name);
void ClearPortraitCache();
inline constexpr int SaveEntireEquipmentSet=12;
const EquipmentItem* FindEquipment(const Character& ch,const std::string& slot,int tab);
std::string BuildWardrobeLink(const Character& ch,int tab);
void DemandVisibleEquipmentMetadata(const Character& ch,int tab,bool tools);
void RenderEquipmentPanel(const Character& ch,State& state,const Actions& actions);
void RenderCharacterToolsPanel(const Character& ch,const Actions& actions);
void RenderBuildPanel(const Character& ch,State& state,const Actions& actions);
void RenderCharacterPetsPanel(const Character& ch,State& state,const std::optional<CharacterIdentity::Address>& address,void (*requestView)(const CharacterIdentity::Ref&,int));
}
