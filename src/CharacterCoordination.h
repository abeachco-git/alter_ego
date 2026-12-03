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
