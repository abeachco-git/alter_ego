#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
namespace AlterEgo::NativeInventory {struct SelectedItemProjection;struct GuildRow;}
namespace AlterEgo::NativeAccounts::InventorySource {struct ReadModel;}
namespace AlterEgo::NativeAccounts::InventoryLocations {
using Targets=std::map<std::pair<std::string,std::string>,int64_t>;
std::string GuildLabel(const NativeInventory::GuildRow& guild);
void InventoryItemCopyActions(uint32_t id,const std::string& name,const std::string& chat,bool currency=false);
void ItemMenu(uint32_t id,const std::string& name,const std::string& chat,const Targets& targets={},bool currency=false);
// The caller retains the immutable source and prepared projection throughout this render.
void Render(const InventorySource::ReadModel& view,const NativeInventory::SelectedItemProjection& detail,
    uint32_t itemId,const std::string& name,const std::string& representativeChat,bool multi,bool guildEligible,
    const std::function<std::string(const std::string&,const std::string&)>& professionForKey);
}
