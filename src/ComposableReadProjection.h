#pragma once
#include <nlohmann/json.hpp>
#include <cstdint>
#include <array>
#include <optional>
#include <string>
#include <vector>
namespace AlterEgo::Composable {struct Document;struct SkillProfessionEvidence;}
namespace AlterEgo::LibraryView {
using ComponentJson=nlohmann::json;
// Derived read projection. No edit state or mutable graph is exposed.
// References have the existing synchronous lifetime until the next snapshot refresh.
const ComponentJson& ComponentUISnapshot(bool renew);
const ComponentJson* ComponentUIFind(const ComponentJson& doc,const std::string& kind,const std::string& id);
std::vector<std::array<uint32_t,3>> ComponentStanceOwnerSpecs(const std::string& kind,const std::string& id,
    const std::optional<std::string>& privateOwner={});
int ComponentUIUsage(const ComponentJson& doc,const std::string& kind,const std::string& id);
const std::vector<std::string>& ComponentUIEffectiveLoadoutIds(const std::string& kind,const std::string& id);
int ComponentUIEffectiveLoadoutCount(const std::string& kind,const std::string& id);
std::string ComponentUIProfession(const std::string& kind,const ComponentJson& data,const std::string& id);
const Composable::SkillProfessionEvidence* ComponentSkillOwner(const std::string& id);
const Composable::Document& ComponentGraph();
bool ComponentGraphValid();
uint64_t ComponentProjectionRevision();
}
