#pragma once
// DLL-private, stateless adapters. Roster selection and navigation state stay
// with the existing render-thread owner; refresh admission stays in GW2API.
#include "CharacterSelectionCore.h"
#include "GW2API.h"

AlterEgo::CharacterIdentity::Selection SelectCharacterIdentity(const AlterEgo::Character& ch);
bool ResolveSelection(AlterEgo::CharacterIdentity::Selection& selected);
bool MatchesSelection(const AlterEgo::CharacterIdentity::Selection& selected,const AlterEgo::Character& ch);
bool SelectionRetired(const AlterEgo::CharacterIdentity::Selection& selected);
void FetchDetailsForCharacter(const AlterEgo::Character& ch);

// Read-only projection of the existing scheduler and exact request evidence.
struct CharacterFooterInspection {
    AlterEgo::RefreshStatus::Aggregate aggregate;
    AlterEgo::RefreshStatus::Kind kind=AlterEgo::RefreshStatus::Kind::NoData;
    AlterEgo::RefreshStatus::DisplayRows freshness;
    bool busy=false;
};
CharacterFooterInspection DescribeCharacterRefresh(const std::string& account,const std::string& name,
    const AlterEgo::CharacterScopes::Stamps& stamps,AlterEgo::CharacterScopes::Mask demand,int64_t now,
    bool autoOnSpec,bool qualified=true,bool includeFreshness=false);
CharacterFooterInspection DescribeCharacterRefresh(const AlterEgo::Character& ch,
    AlterEgo::CharacterScopes::Mask demand,int64_t now,bool autoOnSpec,bool includeFreshness=false);
std::optional<AlterEgo::CharacterIdentity::Address> DueCharacterAddress(const std::string& account,const std::string& name,
    const AlterEgo::CharacterScopes::Stamps& stamps,AlterEgo::CharacterScopes::Mask demand,bool autoOnSpec);
