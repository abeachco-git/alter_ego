#include <windows.h>
#include <shellapi.h>
#include <ctime>
#include "imgui.h"
#include "imgui_internal.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "EntityMenuCore.h"
#include "ItemPresentation.h"
#include "LiveSourceUI.h"
#include "TooltipCore.h"
#include "GW2API.h"
#include "Commerce.h"
#include "CommercePriceCore.h"
#include "SpecDescriptions.h"
#include "CatalogPresentation.h"
#include "IconManager.h"
#include "GearEditCore.h"
#include "PublicCatalogCache.h"

AlterEgo::EntityMenu::Entity ItemMenuEntity(const char* role,uint32_t id,const std::string& stored){
    const auto info=id?AlterEgo::GW2API::GetItemInfo(id):nullptr;
    const auto name=info&&!info->name.empty()?info->name:stored;
    const auto link=AlterEgo::ChatLink::EncodeEntity(AlterEgo::LINK_ITEM,id);
    return {name.empty()&&!link.empty()?std::string(role)+" #"+std::to_string(id):std::string(role),name,link};
}
void RenderMenuEntityCopy(const AlterEgo::EntityMenu::Entity& entity){
    CopyNameMenuItem(entity.name);
    CopyNativeLinkMenuItem(entity.link);
}

// GW2 rarity colors
ImVec4 GetRarityColor(const std::string& rarity) {
    if (rarity == "Legendary")  return ImVec4(0.63f, 0.39f, 0.78f, 1.0f);
    if (rarity == "Ascended")   return ImVec4(0.90f, 0.39f, 0.55f, 1.0f);
    if (rarity == "Exotic")     return ImVec4(1.00f, 0.65f, 0.00f, 1.0f);
    if (rarity == "Rare")       return ImVec4(1.00f, 0.86f, 0.20f, 1.0f);
    if (rarity == "Masterwork") return ImVec4(0.12f, 0.71f, 0.12f, 1.0f);
    if (rarity == "Fine")       return ImVec4(0.35f, 0.63f, 0.90f, 1.0f);
    return ImVec4(0.80f, 0.80f, 0.80f, 1.0f);
}

ImVec4 GetSkinRarityColor(const std::string& rarity) {
    if (rarity == "Junk")       return ImVec4(0.67f, 0.67f, 0.67f, 1.0f);
    if (rarity == "Basic")      return ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
    if (rarity == "Fine")       return ImVec4(0.38f, 0.58f, 1.0f, 1.0f);
    if (rarity == "Masterwork") return ImVec4(0.12f, 0.72f, 0.12f, 1.0f);
    if (rarity == "Rare")       return ImVec4(0.98f, 0.82f, 0.0f, 1.0f);
    if (rarity == "Exotic")     return ImVec4(1.0f, 0.65f, 0.0f, 1.0f);
    if (rarity == "Ascended")   return ImVec4(0.98f, 0.35f, 0.56f, 1.0f);
    if (rarity == "Legendary")  return ImVec4(0.63f, 0.21f, 0.93f, 1.0f);
    return ImVec4(0.8f, 0.8f, 0.8f, 1.0f);
}

static const ImVec4 COIN_GOLD   = ImVec4(0.85f, 0.75f, 0.10f, 1.0f);
static const ImVec4 COIN_SILVER = ImVec4(0.75f, 0.75f, 0.75f, 1.0f);
static const ImVec4 COIN_COPPER = ImVec4(0.72f, 0.45f, 0.20f, 1.0f);

static void DrawCoinIcon(ImVec4 color, float radius) {
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float y_center = pos.y + ImGui::GetTextLineHeight() * 0.5f;
    ImGui::GetWindowDrawList()->AddCircleFilled(
        ImVec2(pos.x + radius, y_center), radius,
        ImGui::GetColorU32(color));
    ImGui::GetWindowDrawList()->AddCircle(
        ImVec2(pos.x + radius, y_center), radius,
        ImGui::GetColorU32(ImVec4(color.x * 0.5f, color.y * 0.5f, color.z * 0.5f, 1.0f)));
    ImGui::Dummy(ImVec2(radius * 2.0f + 1.0f, ImGui::GetTextLineHeight()));
}

// Match the native coin renderer's text, icon and spacing widths.
float CoinAmountWidth(int64_t copper,bool omitCopper) {
    if(copper<=0&&!omitCopper)return ImGui::CalcTextSize("0").x+13.f;
    const auto parts=AlterEgo::TooltipCore::CoinDisplay(copper,omitCopper);
    float width=0.f;
    const auto add=[&](int64_t value){
        if(width>0.f)width+=2.f;
        width+=ImGui::CalcTextSize(AlterEgo::UI::GroupDigits(std::to_string(value)).c_str()).x+12.f;
    };
    if(parts.gold>0)add(parts.gold);
    if(parts.showSilver)add(parts.silver);
    if(parts.showCopper)add(parts.copper);
    return width;
}
void RenderCoins(int64_t copper, bool muted, float wrapRight,const ImVec4* numberColor,bool omitCopper) {
    if(muted)ImGui::PushStyleVar(ImGuiStyleVar_Alpha,ImGui::GetStyle().Alpha*.6f);
    const auto nextDenomination=[&](int64_t amount){
        const float width=ImGui::CalcTextSize(std::to_string(amount).c_str()).x+12.f;
        if(wrapRight<=0.f||ImGui::GetItemRectMax().x+2.f+width<=wrapRight)ImGui::SameLine(0,2);
    };
    if (copper <= 0&&!omitCopper) {
        ImGui::TextColored(numberColor?*numberColor:COIN_COPPER, "0");
        ImGui::SameLine(0, 2);
        DrawCoinIcon(COIN_COPPER, 5.0f);
        if(muted)ImGui::PopStyleVar();
        return;
    }
    const auto parts=AlterEgo::TooltipCore::CoinDisplay(copper,omitCopper);
    const auto gold=parts.gold;
    const int silver=static_cast<int>(parts.silver),cop=static_cast<int>(parts.copper);

    bool needSame = false;
    if (gold > 0) {
        ImGui::TextColored(numberColor?*numberColor:COIN_GOLD,"%s",AlterEgo::UI::GroupDigits(std::to_string(gold)).c_str());
        ImGui::SameLine(0, 1);
        DrawCoinIcon(COIN_GOLD, 5.0f);
        needSame = true;
    }
    if (parts.showSilver) {
        if (needSame) nextDenomination(silver);
        ImGui::TextColored(numberColor?*numberColor:COIN_SILVER, "%d", silver);
        ImGui::SameLine(0, 1);
        DrawCoinIcon(COIN_SILVER, 5.0f);
        needSame = true;
    }
    if(parts.showCopper){
        if (needSame) nextDenomination(cop);
        ImGui::TextColored(numberColor?*numberColor:COIN_COPPER, "%d", cop);
        ImGui::SameLine(0, 1);
        DrawCoinIcon(COIN_COPPER, 5.0f);
    }
    if(muted)ImGui::PopStyleVar();
}

std::string PlainItemDescription(const std::string& text){return AlterEgo::TooltipCore::StripGW2Markup(text);}

// Shared cached entity detail sections. Context-specific equipment evidence stays with its owner.
void RenderSpecializationTooltip(const std::string& name,ImVec4 color,const std::string& fallback,bool editable){
    using namespace AlterEgo::UI;
    ImGui::BeginTooltipEx(ImGuiWindowFlags_None,ImGuiTooltipFlags_OverridePreviousTooltip);
    TooltipLine(name.c_str(),color);
    if(const auto* d=AlterEgo::GetSpecDescription(name)){
        ImGui::Spacing();TooltipLine((std::string("\"")+d->flavor+"\"").c_str(),ImVec4(.7f,.85f,.9f,1.f),350.f);
        ImGui::Spacing();TooltipLine(d->description,TooltipBody,350.f);
    }else TooltipLine(fallback.c_str(),ImVec4(.6f,.6f,.6f,1.f));
    if(editable)TooltipLine("(click to change specialization)",ImVec4(.7f,.62f,.35f,1.f));
    ImGui::EndTooltip();
}
static std::vector<AlterEgo::TooltipCore::ItemDefinitionLine> DefinitionPresentationLines(const AlterEgo::ItemInfo& info,
    unsigned parts,AlterEgo::TooltipCore::ItemContext context,bool omitZeroLevel,bool resolvedRelicEffect=false,std::optional<uint32_t> observedBagCapacity=std::nullopt){
    using namespace AlterEgo::TooltipCore;
    auto lines=ItemDefinitionLines(info.type,info.rarity,info.description,info.details,parts,context,resolvedRelicEffect,info.name,observedBagCapacity);
    if(parts&ItemAcquisition){
        auto extra=ItemAcquisitionLines(info.optional_metadata,omitZeroLevel||info.type=="Bag");
        lines.insert(lines.end(),extra.begin(),extra.end());
    }
    return lines;
}
bool HasItemDefinitionDetails(const AlterEgo::ItemInfo& info,unsigned parts,bool omitZeroLevel){
    const auto lines=DefinitionPresentationLines(info,parts,AlterEgo::TooltipCore::ItemContext::Standalone,omitZeroLevel);
    return std::any_of(lines.begin(),lines.end(),[](const auto& line){return !PlainItemDescription(line.text).empty();});
}
static void RenderItemDefinitionDetailsForContext(const AlterEgo::ItemInfo& info,unsigned parts,bool tooltip,
    AlterEgo::TooltipCore::ItemContext context,bool groupedSockets=false,bool omitZeroLevel=false,bool resolvedRelicEffect=false,std::optional<uint32_t> observedBagCapacity=std::nullopt){
    using namespace AlterEgo;
    using namespace TooltipCore;
    for(const auto& line:DefinitionPresentationLines(info,parts,context,omitZeroLevel,resolvedRelicEffect,observedBagCapacity)){
        if(groupedSockets&&line.part==ItemUtility&&line.text.rfind(InfusionSlotLabel,0)==0)continue;
        const auto text=PlainItemDescription(line.text);
        if(text.empty())continue;
        const auto color=line.part==ItemAttributes?ImVec4(.4f,.9f,.4f,1.f):
            line.part==ItemEffects?ImVec4(.4f,.7f,.9f,1.f):
            line.part==ItemDescription?ImVec4(.6f,.8f,.6f,1.f):UI::TooltipBody;
        if(tooltip)UI::TooltipLine(text.c_str(),color);
        else{
            ImGui::PushStyleColor(ImGuiCol_Text,color);
            ImGui::TextWrapped("%s",text.c_str());
            ImGui::PopStyleColor();
        }
    }
}
void RenderItemDefinitionDetails(const AlterEgo::ItemInfo& info,unsigned parts,bool tooltip,bool omitZeroLevel,std::optional<uint32_t> observedBagCapacity){
    RenderItemDefinitionDetailsForContext(info,parts,tooltip,AlterEgo::TooltipCore::ItemContext::Standalone,false,omitZeroLevel,false,observedBagCapacity);
}
void RenderCompactItemInformation(const AlterEgo::ItemInfo& info){
    using namespace AlterEgo;
    using namespace TooltipCore;
    auto lines=DefinitionPresentationLines(info,ItemAll,ItemContext::Standalone,true);
    const bool selectable=HasSelectableStats(info.details);
    std::vector<std::string> basic,combat,attributes;
    const auto draw=[](const std::string& text,ImVec4 color){
        ImGui::PushStyleColor(ImGuiCol_Text,color);
        ImGui::TextWrapped("%s",text.c_str());
        ImGui::PopStyleColor();
    };
    const auto join=[](const std::vector<std::string>& fields){
        std::string out;
        for(const auto& field:fields){if(!out.empty())out+=" · ";out+=field;}
        return out;
    };
    for(const auto& line:lines){
        auto text=PlainItemDescription(line.text);
        if(text.empty())continue;
        if(line.part==ItemType){
            if(text!=info.type)draw(text,UI::TooltipBody);
        }else if(line.part==ItemCombat){
            if(text.rfind("Damage type: ",0)==0)text=text.substr(13);
            if(text.rfind("Defense: ",0)==0)basic.push_back(text);
            else combat.push_back(text);
        }else if(line.part==ItemUtility)basic.push_back(text);
        else if(line.part==ItemAcquisition&&text.rfind("Item level: ",0)==0)
            basic.insert(basic.begin(),"Level: "+text.substr(12));
        else if(line.part==ItemAttributes&&!selectable&&text!="Fixed definition attributes")attributes.push_back(text);
    }
    if(!combat.empty())draw(join(combat),UI::TooltipBody);
    if(!basic.empty())draw(join(basic),UI::TooltipBody);
    const ImVec4 green(.4f,.9f,.4f,1.f);
    if(selectable)draw("Selectable attributes",green);
    float widest=0.f;
    for(const auto& attr:attributes)widest=std::max(widest,ImGui::CalcTextSize(attr.c_str()).x);
    if(attributes.size()>1&&ImGui::GetContentRegionAvail().x>=2.f*widest+4.f*ImGui::GetStyle().CellPadding.x&&
       ImGui::BeginTable("##compact_attributes",2,ImGuiTableFlags_SizingStretchSame)){
        for(const auto& attr:attributes){ImGui::TableNextColumn();draw(attr,green);}
        ImGui::EndTable();
    }else for(const auto& attr:attributes)draw(attr,green);
    for(const auto& line:lines){
        const auto text=PlainItemDescription(line.text);
        if(text.empty())continue;
        if(line.part==ItemEffects)draw(text,ImVec4(.4f,.7f,.9f,1.f));
        else if(line.part==ItemDescription)draw(text,ImVec4(.6f,.8f,.6f,1.f));
        else if(line.part==ItemAcquisition&&text.rfind("Item level: ",0)!=0)draw(text,UI::TooltipBody);
    }
    RenderItemVendorValue(info);
}
void RenderInstalledUpgradeDetails(const AlterEgo::ItemInfo& info){
    using namespace AlterEgo::TooltipCore;
    RenderItemDefinitionDetailsForContext(info,ItemAttributes|ItemEffects|ItemDescription,true,ItemContext::InstalledUpgrade);
}
static void RenderPriceRow(const char* label,const std::optional<int64_t>& value,const char* missing=nullptr){
    if(!value&&!missing)return;
    // Auto-sized tooltips do not have a stable content width on their
    // first frame; use the existing scaled tooltip wrap contract there.
    const bool tooltip=(ImGui::GetCurrentWindowRead()->Flags&ImGuiWindowFlags_Tooltip)!=0;
    const float right=ImGui::GetCursorScreenPos().x+
        (tooltip?AlterEgo::UI::TooltipWrapWidth():ImGui::GetContentRegionAvail().x);
    ImGui::TextUnformatted(label);
    const float width=value?CoinAmountWidth(*value):ImGui::CalcTextSize(missing).x;
    if(ImGui::GetItemRectMax().x+ImGui::GetStyle().ItemSpacing.x+width<=right)ImGui::SameLine();
    if(value)RenderCoins(*value,false,right);
    else{
        ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+std::max(1.f,right-ImGui::GetCursorScreenPos().x));
        ImGui::TextWrapped("%s",missing);
        ImGui::PopTextWrapPos();ImGui::PopStyleColor();
    }
}
void RenderItemVendorValue(const AlterEgo::ItemInfo& info,bool equippedLegendary){
    const auto vendor=AlterEgo::TooltipCore::VendorValue(info.optional_metadata,equippedLegendary);
    if(vendor)RenderPriceRow("Vendor Value:",static_cast<int64_t>(*vendor));
}
void RenderItemMarketQuote(const Skinventory::ItemMarketQuote& quote,bool includeNet,bool includeAge){
    const bool tooltip=(ImGui::GetCurrentWindowRead()->Flags&ImGuiWindowFlags_Tooltip)!=0;
    const auto width=[](const char* label,const std::optional<int64_t>& value,const char* missing){
        return std::max(ImGui::CalcTextSize(label).x,value?CoinAmountWidth(*value):ImGui::CalcTextSize(missing).x);
    };
    const float minimum=2.f*std::max(width("Instant Buy",quote.buyFromTP,"No sell listings"),
        width("Instant Sell",quote.sellToTP,"No buy orders"))+4.f*ImGui::GetStyle().CellPadding.x+4.f;
    if(!tooltip&&ImGui::GetContentRegionAvail().x>=minimum&&ImGui::BeginTable("##market_quote_sides",2,ImGuiTableFlags_SizingStretchSame)){
        ImGui::TableNextColumn();ImGui::TextDisabled("Instant Buy");
        if(quote.buyFromTP)RenderCoins(*quote.buyFromTP);else ImGui::TextDisabled("No sell listings");
        ImGui::TableNextColumn();ImGui::TextDisabled("Instant Sell");
        if(quote.sellToTP)RenderCoins(*quote.sellToTP);else ImGui::TextDisabled("No buy orders");
        ImGui::EndTable();
    }else{
        RenderPriceRow("Instant Buy:",quote.buyFromTP,"No sell listings");
        RenderPriceRow("Instant Sell:",quote.sellToTP,"No buy orders");
    }
    if(includeNet&&quote.netInstantSale)RenderPriceRow("Net Sale (1):",quote.netInstantSale);
    if(includeAge)ImGui::TextDisabled("%s",quote.age.c_str());
}
void RenderItemMarketQuote(const Skinventory::PriceInfo& price,uint32_t exactId,bool includeNet,bool includeAge){
    const auto quote=Skinventory::ProjectItemMarketQuote(price,exactId,
        static_cast<int64_t>(std::time(nullptr)),Skinventory::Commerce::PriceTTL);
    if(quote)RenderItemMarketQuote(*quote,includeNet,includeAge);
}
void RenderItemPriceFooter(const AlterEgo::ItemInfo& info,bool equipment,bool bound){
    const bool equippedLegendary=equipment&&info.rarity=="Legendary";
    const auto status=bound||equippedLegendary?Skinventory::ItemPriceStatus{}:
        Skinventory::Commerce::GetItemPriceStatus(info.id);
    const auto quote=status.price?Skinventory::ProjectItemMarketQuote(*status.price,info.id,
        static_cast<int64_t>(std::time(nullptr)),Skinventory::Commerce::PriceTTL):std::nullopt;
    if(!AlterEgo::TooltipCore::VendorValue(info.optional_metadata,equippedLegendary)&&!quote)return;
    ImGui::Separator();
    RenderItemVendorValue(info,equippedLegendary);
    if(quote)RenderItemMarketQuote(*quote,true,true);
}
// Upgrade artwork is strictly cache-only; hover does not request metadata or art.
static void UpgradeIcon(uint32_t id){
    if(!id)return;
    const auto* icon=AlterEgo::IconManager::GetIcon(id);
    if(icon&&icon->Resource){const float size=1.55f*ImGui::GetTextLineHeight();ImGui::Image(icon->Resource,ImVec2(size,size));ImGui::SameLine();}
}
AlterEgo::TooltipCore::UpgradeKind CachedUpgradeKind(uint32_t id){
    using K=AlterEgo::TooltipCore::UpgradeKind;
    const auto info=AlterEgo::GW2API::GetItemInfo(id);
    if(info){
        try{
            const auto kind=AlterEgo::PublicCatalog::Kind(nlohmann::json{{"type",info->type},{"details",info->details}});
            if(kind=="Rune")return K::Rune;
            if(kind=="Sigil")return K::Sigil;
            if(kind=="Enrichment")return K::Enrichment;
            if(kind=="Infusion")return K::Infusion;
        }catch(const std::exception&){/* Unqualified or incomplete definition. */}
    }
    return K::Other;
}
void RenderInstalledUpgradeGroups(const std::vector<AlterEgo::TooltipCore::UpgradeEntry>& entries,
    const AlterEgo::ItemInfo* equipment,bool showInfusionCapacity,bool infusionObservationComplete,EmptyEquipmentSockets empty){
    using namespace AlterEgo;
    using namespace TooltipCore;
    using K=UpgradeKind;
    const auto groups=GroupUpgrades(entries);
    const auto slots=equipment&&showInfusionCapacity?DefinitionInfusionSlots(equipment->details):std::nullopt;
    const std::pair<K,const char*> sections[]={{K::Rune,"Runes"},{K::Sigil,"Sigils"},{K::Infusion,"Infusions"},{K::Enrichment,"Enrichment"},{K::Other,"Upgrades"}};
    for(const auto& [kind,heading]:sections){
        size_t count=0,groupCount=0;
        for(const auto& group:groups)if(group.entry.kind==kind){count+=group.count;++groupCount;}
        if(!count&&!(kind==K::Infusion&&slots&&*slots))continue;
        ImGui::Separator();
        std::string label=heading;
        if(kind==K::Infusion)label=InfusionCountLabel(count,slots,infusionObservationComplete);
        UI::TooltipLine(label.c_str(),UI::TooltipBody);
        ImGui::Indent(8.f);
        std::map<std::string,int64_t> total;
        bool complete=true;
        for(const auto& group:groups){
            const auto& entry=group.entry;if(entry.kind!=kind)continue;
            const auto info=entry.id&&entry.attribute.empty()?GW2API::GetItemInfo(entry.id):nullptr;
            auto name=EntityName(info?info->name:std::string{},entry.name);
            if(!entry.attribute.empty())name=std::string("Attribute requirement: ")+FriendlyAttribute(entry.attribute);
            else if(name.empty())name=entry.id?"Item #"+std::to_string(entry.id)+" (details unavailable)":"Unresolved upgrade";
            if(group.count>1)name=std::to_string(group.count)+"x "+name;
            UpgradeIcon(entry.attribute.empty()?entry.id:0);
            ImGui::BeginGroup();
            UI::TooltipLine(name.c_str(),ImVec4(.4f,.7f,.9f,1.f));
            if(info){
                const auto lines=ItemDefinitionLines(info->type,info->rarity,info->description,info->details,ItemAttributes|ItemEffects|ItemDescription,ItemContext::InstalledUpgrade);
                std::map<std::string,int64_t> groupTotal;
                const bool combined=kind==K::Infusion&&group.count>1&&AccumulateFlatBonuses(groupTotal,lines,group.count);
                if(combined){
                    std::string bonuses;
                    for(const auto& [attr,value]:groupTotal){
                        if(!bonuses.empty())bonuses+=" | ";
                        bonuses+="+"+std::to_string(value)+" "+attr;
                    }
                    UI::TooltipLine(bonuses.c_str(),ImVec4(.4f,.9f,.4f,1.f));
                }else for(const auto& line:lines){
                    const auto color=line.part==ItemAttributes?ImVec4(.4f,.9f,.4f,1.f):line.part==ItemEffects?ImVec4(.4f,.7f,.9f,1.f):ImVec4(.6f,.8f,.6f,1.f);
                    const auto text=line.text+(group.count>1&&FlatBonus(line.text)?" each":"");
                    UI::TooltipLine(text.c_str(),color);
                }
                if(kind==K::Infusion&&!AccumulateFlatBonuses(total,lines,group.count))complete=false;
            }else complete=false;
            ImGui::EndGroup();
        }
        if(kind==K::Infusion&&groupCount>1&&complete&&!total.empty()){
            std::string bonuses="Listed total: ";
            bool first=true;
            for(const auto& [attr,value]:total){
                if(!first)bonuses+=" | ";
                first=false;bonuses+="+"+std::to_string(value)+" "+attr;
            }
            UI::TooltipLine(bonuses.c_str(),ImVec4(.4f,.9f,.4f,1.f));
        }
        ImGui::Unindent(8.f);
    }
    const auto unused=[](size_t count,const char* singular,const char* plural){
        if(count)AlterEgo::UI::TooltipLine((count==1?std::string(singular):std::to_string(count)+" "+plural).c_str(),AlterEgo::UI::TooltipBody);
    };
    if(empty.upgrades||empty.infusions||empty.enrichments)ImGui::Separator();
    unused(empty.upgrades,"Unused Upgrade Slot","Unused Upgrade Slots");
    unused(empty.infusions,"Unused Infusion Slot","Unused Infusion Slots");
    unused(empty.enrichments,"Unused Enrichment Slot","Unused Enrichment Slots");
}
void RenderSavedGearUpgradeGroups(const AlterEgo::BuildGearSlot& gear,const AlterEgo::ItemInfo* equipment){
    using namespace AlterEgo;
    using namespace TooltipCore;
    using K=UpgradeKind;
    std::vector<UpgradeEntry> entries;
    const auto add=[&](K kind,uint32_t id,const std::string& name){if(id||!name.empty())entries.push_back({kind,id,name,{}});};
    add(K::Rune,gear.rune_id,gear.rune);add(K::Sigil,gear.sigil_id,gear.sigil);add(K::Sigil,gear.sigil2_id,gear.sigil2);
    for(size_t i=0;i<GearEdit::InfusionPositionCount(gear);++i){
        const auto req=GearEdit::InfusionPositionAt(gear,i);
        if(req.exactId||!req.attribute.empty())entries.push_back({K::Infusion,req.exactId,{},req.attribute});
    }
    if(!gear.infusion.empty()&&GearEdit::InfusionPositionCount(gear)==0)
        entries.push_back({K::Infusion,0,gear.infusion,{}});
    RenderInstalledUpgradeGroups(entries,equipment,gear.slot!="Amulet");
}
// Shared compact equipment surface. Only the header is alongside the art;
// full-width body sections are no longer indented by the icon.
static void CompactEquipmentSpacing(){
    const auto spacing=ImGui::GetStyle().ItemSpacing;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(spacing.x,std::min(spacing.y,ImGui::GetFontSize()*.16f)));
}
void BeginEquipmentTooltip(const std::string& name,ImVec4 color,const AlterEgo::ItemInfo* info,
    ImTextureID artwork,const char* source,bool sourceProblem){
    using namespace AlterEgo;
    using namespace TooltipCore;
    ImGui::BeginTooltipEx(ImGuiWindowFlags_None,ImGuiTooltipFlags_OverridePreviousTooltip);
    CompactEquipmentSpacing();
    if(!artwork&&info){
        const auto* icon=IconManager::GetIcon(info->id);
        if(icon)artwork=icon->Resource;
    }
    float wrap=UI::TooltipWrapWidth();
    if(artwork){
        const float size=2.f*ImGui::GetTextLineHeight();
        ImGui::Image(artwork,ImVec2(size,size));ImGui::SameLine();
        wrap=std::max(1.f,wrap-size-ImGui::GetStyle().ItemSpacing.x);
    }
    ImGui::BeginGroup();
    const float right=ImGui::GetCursorScreenPos().x+wrap;
    const float sourceWidth=source?ImGui::CalcTextSize(source).x:0.f;
    const float titleWidth=ImGui::CalcTextSize(name.c_str()).x;
    const bool inlineSource=source&&titleWidth+sourceWidth+ImGui::GetStyle().ItemSpacing.x<=wrap;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+wrap);
    ImGui::TextColored(color,"%s",name.c_str());
    if(source){
        if(inlineSource){ImGui::SameLine();ImGui::SetCursorScreenPos(ImVec2(right-sourceWidth,ImGui::GetCursorScreenPos().y));}
        Live::SourceUI::Text({source,sourceProblem});
    }
    if(info){
        const auto identity=EquipmentIdentityLine(info->rarity,DefinitionPresentationLines(*info,ItemType|ItemAcquisition,ItemContext::ConfiguredEquipment,false));
        if(!identity.empty())ImGui::TextDisabled("%s",identity.c_str());
    }
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    ImGui::Separator();
}
void EndEquipmentTooltip(){ImGui::PopStyleVar();ImGui::EndTooltip();}
// Shared equipment body; adapters supply only their own verified facts.
void RenderEquipmentTooltipBody(const AlterEgo::ItemInfo* info,bool bound,
    const std::function<void()>& stats,const std::function<void()>& upgrades,const std::function<void()>& extras,bool groupedSockets,bool resolvedRelicEffect){
    using namespace AlterEgo::TooltipCore;
    if(info){
        for(const auto& line:DefinitionPresentationLines(*info,ItemAcquisition,ItemContext::ConfiguredEquipment,false))
            if(line.text.rfind("Item level: ",0)!=0)AlterEgo::UI::TooltipLine(line.text.c_str(),AlterEgo::UI::TooltipBody);
        RenderItemDefinitionDetails(*info,ItemCombat);
    }
    stats();
    upgrades();
    if(info){
        const auto context=info->type=="UpgradeComponent"||info->type=="Relic"?
            ItemContext::InstalledUpgrade:ItemContext::ConfiguredEquipment;
        RenderItemDefinitionDetailsForContext(*info,ItemEffects|ItemDescription|ItemUtility,true,context,groupedSockets,false,resolvedRelicEffect);
    }
    extras();
    if(info)RenderItemPriceFooter(*info,true,bound);
}
void RenderInstalledUpgradeTooltip(const AlterEgo::ItemInfo& info){
    if(info.name.empty())return;
    ImGui::BeginTooltipEx(ImGuiWindowFlags_None,ImGuiTooltipFlags_OverridePreviousTooltip);
    UpgradeIcon(info.id);
    ImGui::BeginGroup();
    AlterEgo::UI::TooltipLine(info.name.c_str(),GetRarityColor(info.rarity));
    RenderInstalledUpgradeDetails(info);
    ImGui::EndGroup();
    RenderItemPriceFooter(info,true);
    ImGui::EndTooltip();
}
static void RenderContextItemTooltip(const AlterEgo::ItemInfo& info,AlterEgo::TooltipCore::ItemContext context){
    if(info.name.empty())return;
    ImGui::BeginTooltipEx(ImGuiWindowFlags_None,ImGuiTooltipFlags_OverridePreviousTooltip);
    AlterEgo::UI::TooltipLine(info.name.c_str(),GetRarityColor(info.rarity));
    RenderItemDefinitionDetailsForContext(info,AlterEgo::TooltipCore::ItemAll,true,context);
    RenderItemPriceFooter(info);
    ImGui::EndTooltip();
}
void RenderItemDefinitionTooltip(const AlterEgo::ItemInfo& info){
    RenderContextItemTooltip(info,AlterEgo::TooltipCore::ItemContext::Standalone);
}
void RenderConfiguredItemTooltip(const AlterEgo::ItemInfo& info){
    RenderContextItemTooltip(info,AlterEgo::TooltipCore::ItemContext::ConfiguredEquipment);
}
// Shared exact selected-stat presentation. Visible panels own metadata demand.
static std::vector<std::string> SelectedStatLines(uint32_t itemId,const AlterEgo::ItemStatInfo& stat){
    const auto item=AlterEgo::GW2API::GetItemInfo(itemId);
    return item?AlterEgo::TooltipCore::CalculatedStatLines(item->details,stat.id,stat.formulas):std::vector<std::string>{};
}
void RenderSelectedItemStatDetails(uint32_t itemId,uint32_t statId,bool tooltip){
    using namespace AlterEgo;
    const auto stat=GW2API::GetItemStatInfo(statId);if(!stat)return;
    const auto values=SelectedStatLines(itemId,*stat);
    auto line=[&](const std::string& text){
        if(tooltip)UI::TooltipLine(text.c_str(),ImVec4(.4f,.9f,.4f,1.f));
        else ImGui::TextWrapped("%s",text.c_str());
    };
    if(!values.empty()){
        if(!tooltip)line("Calculated item attributes");
        for(size_t i=0;i<values.size();++i){
            // Preserve calculation provenance without a separate heading.
            line(values[i]+(tooltip&&i==0?" (calculated)":""));
        }
    }else for(const auto& attr:stat->attributes)line(TooltipCore::FriendlyAttribute(attr));
}
void RenderSavedItemTooltip(uint32_t itemId,uint32_t statId){
    using namespace AlterEgo;
    const auto info=GW2API::GetItemInfo(itemId);if(!info||info->name.empty())return;
    BeginEquipmentTooltip(info->name,GetRarityColor(info->rarity),info.get());
    RenderEquipmentTooltipBody(info.get(),false,[&]{
        const auto stat=GW2API::GetItemStatInfo(statId);
        if(stat&&!stat->name.empty())UI::TooltipLine(stat->name.c_str(),ImVec4(1.f,.85f,.4f,1.f));
        RenderSelectedItemStatDetails(itemId,statId);
    },[]{},[]{});
    EndEquipmentTooltip();
}

// Explicit browser actions only; never fetch addon metadata.
static void ReferenceSearchAction(const std::string& name,const char* label,
        std::string (*searchUrl)(const std::string&)){
    using namespace AlterEgo;
    if(!name.empty()&&UI::MenuAction(label,UI::MenuIcon::Open)){
        const auto url=searchUrl(name);
        ShellExecuteA(NULL,"open",url.c_str(),NULL,NULL,SW_SHOWNORMAL);
    }
}
void ReferenceWikiSearchAction(const std::string& name){
    ReferenceSearchAction(name,"Search Wiki",AlterEgo::UI::CatalogWikiSearchUrl);
}
void ReferenceGuildJenSearchAction(const std::string& name){
    ReferenceSearchAction(name,"Search GuildJen",AlterEgo::UI::CatalogGuildJenSearchUrl);
}
void ReferenceEntityActions(const std::string& name,AlterEgo::ChatLinkType kind,uint32_t id){
    CopyEntityMenu(name,kind,id);
    if(kind==AlterEgo::LINK_SKILL||kind==AlterEgo::LINK_TRAIT)ReferenceWikiSearchAction(name);
}
// Shared cached semantic tooltip for ordinary, aquatic, trait, companion
// and Compare consumers. Unknown facts never fabricate character-specific values.
static void RenderReferenceTooltip(const std::string& name,const std::string& description,
        const nlohmann::json& facts,const std::string& kind={},const char* role=nullptr,
        std::optional<bool> noUnderwater=std::nullopt,
        const std::vector<std::string>& metadataLines={}){
    if(name.empty())return;
    using namespace AlterEgo;
    ImGui::BeginTooltip();
    UI::TooltipLine(name.c_str(),UI::TooltipTitle);
    if(role&&*role)ImGui::TextDisabled("%s",role);
    if(!kind.empty()&&(!role||kind!=role))ImGui::TextDisabled("%s",kind.c_str());
    if(!description.empty())UI::TooltipLine(TooltipCore::StripGW2Markup(description).c_str());
    if(noUnderwater.value_or(false))UI::TooltipLine("Not usable underwater",UI::WarningText);
    for(const auto& line:metadataLines)UI::TooltipLine(TooltipCore::StripGW2Markup(line).c_str());
    const auto lines=TooltipCore::FactLines(facts);
    if(!lines.empty()){ImGui::Separator();for(const auto& line:lines)UI::TooltipLine(TooltipCore::StripGW2Markup(line).c_str());}
    ImGui::EndTooltip();
}
void RenderSkillTooltip(const AlterEgo::SkillInfo& skill,const char* role){
    RenderReferenceTooltip(skill.name,skill.description,skill.facts,skill.type,role,skill.no_underwater,
        AlterEgo::TooltipCore::MetadataLines(skill.optional_metadata,skill.professions));
}
void RenderTraitTooltip(const AlterEgo::TraitInfo& trait){
    auto lines=AlterEgo::TooltipCore::MetadataLines(trait.optional_metadata);
    if(trait.optional_metadata.is_object()&&trait.optional_metadata.contains("skills")){
        for(const auto& related:trait.optional_metadata.at("skills")){
            if(lines.size()>=12)break;
            const auto name=related.value("name",std::string{});
            if(!name.empty())lines.push_back("Triggered skill: "+name);
        }
    }
    RenderReferenceTooltip(trait.name,trait.description,trait.facts,trait.slot.empty()?std::string{}:trait.slot+" Trait",nullptr,std::nullopt,lines);
}

bool IsWeaponTwoHanded(const std::string& profession, const std::string& weaponType) {
    if (weaponType.empty()) return false;
    if(weaponType=="Harpoon"||weaponType=="Speargun"||weaponType=="Trident")return true;
    const auto profWeapons = AlterEgo::GW2API::GetProfessionWeapons(profession);
    if (profWeapons) {
        auto it = profWeapons->find(weaponType);
        if (it != profWeapons->end()) return it->second.two_handed;
    }
    return weaponType == "Greatsword" || weaponType == "Hammer" ||
           weaponType == "LongBow" || weaponType == "Longbow" ||
           weaponType == "ShortBow" || weaponType == "Shortbow" ||
           weaponType == "Rifle" || weaponType == "Staff" ||
           weaponType == "Spear" || weaponType == "Harpoon" ||
           weaponType == "Trident" || weaponType == "Speargun";
}

// Cached names and exact native link evidence, shared by live gear, saved
// projections and standalone component views/editors. No menu-open fetch.
void RenderMenuEntitySubmenu(const MenuEntity& entity,const std::function<void()>& render){
    const auto key=entity.Key();
    ImGui::PushID(key.c_str());
    const auto label=entity.Label()+"###entity";
    if(AlterEgo::UI::BeginActionMenu(label.c_str(),AlterEgo::UI::MenuIcon::Copy)){
        render();ImGui::EndMenu();
    }
    ImGui::PopID();
}
void AddMenuUpgrade(std::vector<MenuEntity>& rows,const char* role,uint32_t id,const std::string& stored){
    AlterEgo::EntityMenu::AppendUnique(rows,ItemMenuEntity(role,id,stored));
}
// Optional specialized item actions stay inside the item section. Only
// present actual nonempty sections; duplicate native links share one submenu.
bool RenderGearEntityMenu(const MenuEntity& item,const MenuEntity& skin,
    const std::vector<MenuEntity>& upgrades,const std::string& apiLink,
    const std::function<void()>& itemActions,bool configuration){
    using namespace AlterEgo::UI;
    const bool hasItem=item.Visible()||!apiLink.empty()||bool(itemActions);
    const bool hasSkin=skin.Visible(),hasUpgrades=!upgrades.empty();
    const bool grouped=static_cast<int>(hasItem)+static_cast<int>(hasSkin)+static_cast<int>(hasUpgrades)+(configuration?1:0)>1;
    bool rendered=false;
    if(hasItem){
        const auto heading=MenuObjectHeading(item.role.c_str(),item.name);
        MenuSection section("item",grouped?heading.c_str():nullptr);
        RenderMenuEntityCopy(item);
        // API-provided link is preserved verbatim; it need not equal the
        // generated equipped-instance link with skin and upgrades.
        CopyNativeLinkMenuItem(apiLink,"Copy API Chat Link");
        if(itemActions)itemActions();
        rendered=true;
    }
    if(hasSkin){
        const auto heading=MenuObjectHeading("Skin",skin.name);
        MenuSection section("skin",grouped?heading.c_str():nullptr,rendered);
        RenderMenuEntityCopy(skin);rendered=true;
    }
    if(hasUpgrades){
        MenuSection section("upgrades","Installed upgrades",rendered);
        for(const auto& entity:upgrades)
            RenderMenuEntitySubmenu(entity,[&]{RenderMenuEntityCopy(entity);});
        rendered=true;
    }
    return rendered;
}
bool RenderSavedGearEntityMenu(const AlterEgo::BuildGearSlot* gear,
    bool relic,uint32_t relicId,const std::string& relicName,bool configuration){
    if(relic)return RenderGearEntityMenu(ItemMenuEntity("Relic",relicId,relicName),{}, {},{}, {},configuration);
    if(!gear)return false;
    std::vector<MenuEntity> upgrades;
    AddMenuUpgrade(upgrades,"Rune",gear->rune_id,gear->rune);
    AddMenuUpgrade(upgrades,"Sigil",gear->sigil_id,gear->sigil);
    AddMenuUpgrade(upgrades,"Second sigil",gear->sigil2_id,gear->sigil2);
    for(auto id:gear->infusion_ids)AddMenuUpgrade(upgrades,"Infusion",id);
    return RenderGearEntityMenu(ItemMenuEntity("Item",gear->item_id),{},upgrades,{}, {},configuration);
}
