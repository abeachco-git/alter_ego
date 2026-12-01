#pragma once
// DLL-private profession request state; definitions remain in GW2API.cpp.
#include "ProfessionMetadataCore.h"
#include <map>
#include <set>
#include <string>
namespace AlterEgo::GW2APIMetadataState {
extern std::map<std::string,ProfessionMetadata::Stamps> s_professionStamps;
extern std::set<std::string> s_professionPending;
}
