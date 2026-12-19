#include <windows.h>
#include "BuildSourceProjection.h"
#include "GW2API.h"
#include "SourceRefreshCore.h"
#include "PublicCatalog.h"
#include "InfusionTotalsView.h"
#include "AscendedStatNames.h"
#include "TooltipCore.h"
#include <algorithm>
#include <cstdint>
#include <nlohmann/json.hpp>

namespace AlterEgo::BuildSourceProjection {
// One provider-neutral patch for initial import and later refresh. Initial
// imports can keep unresolved trait IDs in their published order (there is
// no local choice to overwrite); refreshes require known tiers for partial lines.
static int SourceTraitTier(uint32_t specId,uint32_t trait){
    using namespace AlterEgo;
    const auto spec=GW2API::GetSpecInfo(specId);
    if(spec&&spec->major_traits.size()>=9){
        const auto pos=std::find(spec->major_traits.begin(),spec->major_traits.end(),trait);
        return pos==spec->major_traits.end()?-2:static_cast<int>((pos-spec->major_traits.begin())/3);
    }
    const auto info=GW2API::GetTraitInfo(trait);
    return info&&info->tier>=1&&info->tier<=3?info->tier-1:-1;
}
AlterEgo::SourceRefresh::ItemCompatibility SourceItemCompatibility(const AlterEgo::BuildGearSlot& old,const AlterEgo::SourceRefresh::GearPatch& next){
    using namespace AlterEgo;
    using C=SourceRefresh::ItemCompatibility;
    const auto item=GW2API::GetItemInfo(old.item_id);
    if(!item||!item->details.is_object())return C::Unknown;
    const auto& details=item->details;
    const auto choices=details.find("stat_choices");
    if(choices!=details.end()&&choices->is_array()&&!choices->empty()){
        if(next.stat&&std::find(choices->begin(),choices->end(),nlohmann::json(*next.stat))!=choices->end())return C::Compatible;
        return C::Unknown; // alternate itemstat IDs may represent the same family
    }
    const auto id=TooltipCore::FixedStatId(details);
    if(!id)return C::Unknown;
    if(next.stat&&id==*next.stat)return C::Compatible;
    const auto info=GW2API::GetItemStatInfo(id);
    const auto target=next.stat?GW2API::GetItemStatInfo(*next.stat):nullptr;
    const auto name=next.statName.value_or(target?target->name:std::string{});
    if(info&&!name.empty()&&!NamedStats::CanonicalStatName(info->name).empty()&&!NamedStats::CanonicalStatName(name).empty())
        return NamedStats::SameCanonicalStat(info->name,name)?C::Compatible:C::Incompatible;
    return C::Unknown;
}
AlterEgo::SourceRefresh::Patch ProjectSourcePage(const AlterEgo::SnowCrows::Page& page,bool initial){
    using namespace AlterEgo;
    const auto catalog=PublicCatalog::Get();
    return SourceRefresh::FromPage(page,SourceTraitTier,initial,
        GW2API::ResolveContextualRevenantPalette,GW2API::HasRevenantPalettePair,
        [&](uint32_t code)->uint32_t{
            const auto* legend=PublicCatalog::FindLegend(catalog->legends,code);
            return legend?legend->swap:0;
        });
}
bool SourcePageToSavedBuild(const AlterEgo::SnowCrows::Page& page,AlterEgo::SavedBuild& result,std::string& error){
    using namespace AlterEgo;
    GameMode mode=page.gameMode=="Raid"?GameMode::Raid:page.gameMode=="Fractal"?GameMode::Fractal:
        page.gameMode=="WvW"?GameMode::WvW:page.gameMode=="PvP"?GameMode::PvP:GameMode::PvE;
    auto blank=GW2API::CreateBlankBuild(page.profession,mode);
    blank.name=page.name;blank.source_url=page.sourceUrl;
    const auto patch=ProjectSourcePage(page,true);
    // Revenant current links are derived from the accepted composition;
    // the original packet is preserved independently even when filtered.
    if(page.profession!="Revenant")blank.chat_link=patch.verifiedTemplate;
    blank.original_chat_link=patch.verifiedTemplate;
    SourceRefresh::Report report;
    return SourceRefresh::Apply(blank,patch,result,report,error,
        [&](const auto& type){return IsWeaponTwoHanded(page.profession,type);},SourceItemCompatibility,true);
}
} // namespace AlterEgo::BuildSourceProjection
