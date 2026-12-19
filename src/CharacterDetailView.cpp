#include <windows.h>
#include <cstring>
#include <algorithm>
#include <filesystem>
#include <unordered_map>
#include <unordered_set>
#include "StoragePaths.h"
#include "ExternalResourceSafety.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "CharacterDetailView.h"
#include "LiveRuntime.h"
#include "LiveSourceUI.h"
#include "ConfigurationComparisonCore.h"
#include "CharacterRosterView.h"
#include <cctype>
#include <cstdio>
#include "GW2API.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "ItemPresentation.h"
#include "TooltipCore.h"
#include "IconManager.h"
#include "EquipmentLayout.h"
#include "DyeChannelCore.h"
#include "EquipmentTabCore.h"
#include "EquipmentSocketEvidence.h"
#include "CharacterToolsCore.h"
#include "InfusionTotalsView.h"
#include "NativeAccounts.h"
#include "LibraryView.h"
#include "PublicCatalog.h"
#include "CatalogPresentation.h"
#include "PetOwnership.h"
namespace AlterEgo::CharacterDetailView {
// Portrait cache (for character screenshots in equipment panel)
struct PortraitEntry {
    std::string path;
    int64_t modTime; // file last-write time for cache busting
};
static std::unordered_map<std::string, PortraitEntry> s_portraitPathCache;
static std::unordered_set<std::string> s_portraitMissing;

static int64_t GetFileModTime(const std::string& path) {
    try {
        auto ftime = std::filesystem::last_write_time(std::filesystem::u8path(path));
        return ftime.time_since_epoch().count();
    } catch (...) { return 0; }
}

// PNG/JPG/JPEG assets are ordinary user-managed files, not cache records.
static Texture_t* GetCharacterPortraitTexture(const AlterEgo::Character& ch) {
    const auto stem=AlterEgo::Storage::PortraitStem(ch.name);
    if(stem.empty())return nullptr;
    auto cacheIt = s_portraitPathCache.find(stem);
    if (cacheIt == s_portraitPathCache.end()) {
        if (s_portraitMissing.find(stem) != s_portraitMissing.end()) return nullptr;
        std::string portraitDir = AlterEgo::GW2API::GetDataDirectory() + "/portraits";
        std::filesystem::create_directories(portraitDir);
        static const char* exts[] = { ".png", ".jpg", ".jpeg" };
        bool found = false;
        for (const char* ext : exts) {
            std::string path = portraitDir + "/" + stem + ext;
            std::error_code ec;
            if (std::filesystem::is_regular_file(std::filesystem::u8path(path), ec)) {
                int64_t modTime = GetFileModTime(path);
                s_portraitPathCache[stem] = { path, modTime };
                found = true;
                break;
            }
        }
        if (!found) {
            s_portraitMissing.insert(stem);
            return nullptr;
        }
        cacheIt = s_portraitPathCache.find(stem);
    }
    std::string texId = "AE_PORTRAIT_" + stem + "_" + std::to_string(cacheIt->second.modTime)+"_"+cacheIt->second.path.substr(cacheIt->second.path.find_last_of('.')+1);
    Texture_t* tex = APIDefs->Textures_Get(texId.c_str());
    if (!tex || !tex->Resource) {
        try {
            std::string bytes;
            if(AlterEgo::ExternalResource::ReadBoundedFile(std::filesystem::u8path(cacheIt->second.path),bytes,
                    AlterEgo::ExternalResource::ArtworkBytes)&&AlterEgo::ExternalResource::ImageContainer(bytes)){
                tex=APIDefs->Textures_GetOrCreateFromMemory(texId.c_str(),bytes.data(),static_cast<uint64_t>(bytes.size()));
            }else{
                // Avoid repeated decoding attempts until explicit portrait
                // rediscovery (selection/reload). Never remove the user's file.
                s_portraitPathCache.erase(stem);s_portraitMissing.insert(stem);
                return nullptr;
            }
        } catch (...) {}
    }
    return (tex && tex->Resource) ? tex : nullptr;
}


// Render a circular character avatar (size px). Uses per-character portrait if available,
// falls back to the profession icon. Draws a gold ring around it.
void RenderCharacterAvatar(const AlterEgo::Character& ch, float size) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImVec2 center(pos.x + size * 0.5f, pos.y + size * 0.5f);
    float r = size * 0.5f;

    // Background
    dl->AddCircleFilled(center, r, IM_COL32(20, 20, 26, 255), 32);

    Texture_t* tex = GetCharacterPortraitTexture(ch);
    bool drewImage = false;
    if (tex && tex->Resource) {
        // Use AddImageRounded with rounding == radius for circular crop
        dl->AddImageRounded(tex->Resource,
            ImVec2(center.x - r, center.y - r),
            ImVec2(center.x + r, center.y + r),
            ImVec2(0, 0), ImVec2(1, 1),
            IM_COL32_WHITE, r, ImDrawCornerFlags_All);
        drewImage = true;
    } else {
        // Fallback: profession icon
        const auto prof = AlterEgo::GW2API::GetProfessionInfo(ch.profession);
        if (LibraryView::GetProfessionIconId(ch.profession)) {
            uint32_t profIconId = LibraryView::GetProfessionIconId(ch.profession);
            Texture_t* ptex = AlterEgo::IconManager::GetOrRequestIcon(profIconId,prof?prof->icon_url:"");
            if (ptex && ptex->Resource) {
                // Tinted, inset slightly so the gold ring shows
                float ir = r * 0.78f;
                dl->AddImageRounded(ptex->Resource,
                    ImVec2(center.x - ir, center.y - ir),
                    ImVec2(center.x + ir, center.y + ir),
                    ImVec2(0, 0), ImVec2(1, 1),
                    IM_COL32(230, 220, 180, 255), ir, ImDrawCornerFlags_All);
                drewImage = true;
            }
        }
    }

    if (!drewImage) {
        // Initial placeholder — first letter
        std::string initial = ch.name.empty() ? "?" : ch.name.substr(0, 1);
        ImVec2 ts = ImGui::CalcTextSize(initial.c_str());
        dl->AddText(ImVec2(center.x - ts.x * 0.5f, center.y - ts.y * 0.5f),
            IM_COL32(180, 160, 110, 220), initial.c_str());
    }

    // Gold ring
    dl->AddCircle(center, r, IM_COL32(197, 161, 85, 220), 32, 1.5f);
    dl->AddCircle(center, r - 1.5f, IM_COL32(0, 0, 0, 90), 32, 1.0f);

    ImGui::Dummy(ImVec2(size, size));
}

void ClearPortraitCache(){
    s_portraitPathCache.clear();
    s_portraitMissing.clear();
}
void InvalidatePortrait(const std::string& name){
    if(const auto stem=AlterEgo::Storage::PortraitStem(name);!stem.empty()){
        s_portraitPathCache.erase(stem);s_portraitMissing.erase(stem);
    }
}

static constexpr float ICON_SIZE=40.f;
static const char* SlotDisplayName(const std::string& slot) {
    if (slot == "Helm") return "Helm";
    if (slot == "Shoulders") return "Shoulders";
    if (slot == "Coat") return "Chest";
    if (slot == "Gloves") return "Gloves";
    if (slot == "Leggings") return "Leggings";
    if (slot == "Boots") return "Boots";
    if (slot == "Backpack") return "Back";
    if (slot == "Accessory1") return "Accessory 1";
    if (slot == "Accessory2") return "Accessory 2";
    if (slot == "Amulet") return "Amulet";
    if (slot == "Ring1") return "Ring 1";
    if (slot == "Ring2") return "Ring 2";
    if (slot == "WeaponA1") return "Weapon A1";
    if (slot == "WeaponA2") return "Weapon A2";
    if (slot == "WeaponB1") return "Weapon B1";
    if (slot == "WeaponB2") return "Weapon B2";
    if (slot == "WeaponAquaticA") return "Aquatic A";
    if (slot == "WeaponAquaticB") return "Aquatic B";
    if (slot == "HelmAquatic") return "Aqua Helm";
    if (slot == "Sickle") return "Sickle";
    if (slot == "Axe") return "Logging Axe";
    if (slot == "Pick") return "Mining Pick";
    if (slot == "FishingRod") return "Fishing Rod";
    if (slot == "FishingBait") return "Bait";
    if (slot == "FishingLure") return "Lure";
    if (slot == "PowerCore") return "Jade Bot Core";
    if (slot == "Relic") return "Relic";
    if (slot == "SensoryArray") return "Sensory Array";
    if (slot == "ServiceChip") return "Service Chip";
    return slot.c_str();
}
// Build a one-line subtitle for an equipped item: "Stat • Sigil/Rune" (truncated where needed).
// Returns empty string if neither piece of info is available.
static std::string BuildEquipSubtitle(const AlterEgo::EquipmentItem* eq) {
    if (!eq || eq->id == 0) return "";
    std::string out;

    // Stat name (e.g. "Berserker", from "Berserker's")
    if(eq->stat_explicitly_empty&&!eq->stat_id)out="Stats not selected";
    else if (eq->stat_id != 0) {
        const auto si = AlterEgo::GW2API::GetItemStatInfo(eq->stat_id);
        if (si && !si->name.empty()) {
            out = si->name;
            if (!out.empty() && out.back() == 's' && out.size() > 2 &&
                out[out.size() - 2] == '\'') {
                out.erase(out.size() - 2);
            }
        }
    } else {
        const auto item_info = AlterEgo::GW2API::GetItemInfo(eq->id);
        if (item_info && item_info->details.is_object() &&
            item_info->details.contains("infix_upgrade") &&
            item_info->details["infix_upgrade"].contains("id")) {
            uint32_t fixedStatId = AlterEgo::TooltipCore::FixedStatId(item_info->details);
            const auto si = AlterEgo::GW2API::GetItemStatInfo(fixedStatId);
            if (si && !si->name.empty()) {
                out = si->name;
                if (!out.empty() && out.back() == 's' && out.size() > 2 &&
                    out[out.size() - 2] == '\'') {
                    out.erase(out.size() - 2);
                }
            }
        }
    }

    // First upgrade (rune for armor, sigil for weapon) — short form
    if (!eq->upgrades.empty() && eq->upgrades[0] != 0) {
        const auto uinfo = AlterEgo::GW2API::GetItemInfo(eq->upgrades[0]);
        if (uinfo && !uinfo->name.empty()) {
            std::string upgradeShort = uinfo->name;
            // Strip "Superior Rune of " / "Superior Sigil of " / "the "
            static const char* prefixes[] = {
                "Superior Rune of the ", "Superior Rune of ",
                "Superior Sigil of the ", "Superior Sigil of ",
                "Major Rune of the ", "Major Rune of ",
                "Major Sigil of the ", "Major Sigil of "
            };
            for (const char* p : prefixes) {
                size_t plen = strlen(p);
                if (upgradeShort.rfind(p, 0) == 0) {
                    upgradeShort = upgradeShort.substr(plen);
                    break;
                }
            }
            if (!out.empty()) out += " - "; // separator (ASCII; TTF atlas has no bullet glyph)
            else out = "";
            out += upgradeShort;
        }
    }
    return out;
}

static bool RenderChipStrip(const std::vector<std::string>& labels,
                            const std::vector<bool>& activeMarkers,
                            int& selectedIdx,
                            float& scrollOffset,
                            const char* idScope,
                            const char* chipTooltip,
                            int* rightClickedIdx) {
    int n = (int)labels.size();
    if (n <= 0) return false;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float chipMinW = 90.0f;
    const float chipH = ImMax(kAlterEgoActionButtonHeight, ImGui::GetFrameHeight());
    const float gap = 5.0f;
    const float arrowW = 22.0f;
    const float arrowGap = 4.0f;

    float availW = ImGui::GetContentRegionAvail().x - 6.0f;
    float idealW = chipMinW * n + gap * (n - 1);
    bool needsScroll = idealW > availW;

    float chipW = chipMinW;
    float stripW = availW;
    if (!needsScroll) {
        chipW = (availW - gap * (n - 1)) / (float)n;
    } else {
        stripW = availW - (arrowW + arrowGap) * 2.0f;
    }

    ImVec2 stripOrigin = ImGui::GetCursorScreenPos();
    if (needsScroll) stripOrigin.x += arrowW + arrowGap;

    bool changed = false;

    if (needsScroll) {
        float maxScroll = (chipW * n + gap * (n - 1)) - stripW;
        if (maxScroll < 0) maxScroll = 0;
        if (scrollOffset < 0) scrollOffset = 0;
        if (scrollOffset > maxScroll) scrollOffset = maxScroll;
        bool canLeft = scrollOffset > 0.5f;
        bool canRight = scrollOffset < maxScroll - 0.5f;

        auto DrawArrow = [&](float ax, bool right, bool enabled) -> bool {
            ImVec2 amin(ax, stripOrigin.y);
            ImVec2 amax(ax + arrowW, stripOrigin.y + chipH);
            ImGui::PushID(right ? "##chipR" : "##chipL");
            ImGui::SetCursorScreenPos(amin);
            bool clicked = ImGui::InvisibleButton("##chipArrow",
                ImVec2(arrowW, chipH)) && enabled;
            bool hov = ImGui::IsItemHovered() && enabled;
            ImGui::PopID();

            ImU32 bg = !enabled ? IM_COL32(20, 18, 14, 200)
                      : hov ? IM_COL32(50, 42, 24, 255)
                            : IM_COL32(34, 28, 18, 255);
            dl->AddRectFilled(amin, amax, bg, 4.0f);
            ImU32 border = !enabled ? IM_COL32(60, 50, 30, 80)
                          : IM_COL32(140, 115, 60, 200);
            dl->AddRect(amin, amax, border, 4.0f, 0, 1.0f);

            ImU32 chev = !enabled ? IM_COL32(110, 95, 60, 110)
                        : IM_COL32(227, 196, 122, 255);
            float cx = amin.x + arrowW * 0.5f;
            float cy = amin.y + chipH * 0.5f;
            float s = 6.0f;
            if (right) {
                dl->AddTriangleFilled(
                    ImVec2(cx - s * 0.4f, cy - s),
                    ImVec2(cx - s * 0.4f, cy + s),
                    ImVec2(cx + s * 0.6f, cy), chev);
            } else {
                dl->AddTriangleFilled(
                    ImVec2(cx + s * 0.4f, cy - s),
                    ImVec2(cx + s * 0.4f, cy + s),
                    ImVec2(cx - s * 0.6f, cy), chev);
            }
            return clicked;
        };

        if (DrawArrow(stripOrigin.x - arrowW - arrowGap, false, canLeft)) {
            scrollOffset -= chipW + gap;
            if (scrollOffset < 0) scrollOffset = 0;
        }
        if (DrawArrow(stripOrigin.x + stripW + arrowGap, true, canRight)) {
            scrollOffset += chipW + gap;
            if (scrollOffset > maxScroll) scrollOffset = maxScroll;
        }
    } else {
        scrollOffset = 0;
    }

    if (needsScroll) {
        dl->PushClipRect(stripOrigin,
            ImVec2(stripOrigin.x + stripW, stripOrigin.y + chipH), true);
    }

    ImVec2 origin = ImVec2(stripOrigin.x - scrollOffset, stripOrigin.y);

    ImGui::PushID(idScope);
    for (int i = 0; i < n; i++) {
        bool active = (selectedIdx == i);
        bool isActiveInGame = (i < (int)activeMarkers.size()) && activeMarkers[i];

        ImVec2 cMin(origin.x + (chipW + gap) * i, origin.y);
        ImVec2 cMax(cMin.x + chipW, cMin.y + chipH);

        ImGui::PushID(i);
        ImGui::SetCursorScreenPos(cMin);
        if (ImGui::InvisibleButton("##chip", ImVec2(chipW, chipH))) {
            if (selectedIdx != i) {
                selectedIdx = i;
                changed = true;
            }
        }
        bool hovered = ImGui::IsItemHovered();
        if (hovered && chipTooltip) ImGui::SetTooltip("%s", chipTooltip);
        if (rightClickedIdx && ImGui::IsItemClicked(ImGuiMouseButton_Right)) *rightClickedIdx = i;
        ImGui::PopID();

        if (active) {
            ImU32 bgTop = IM_COL32(42, 36, 24, 255);
            ImU32 bgBot = IM_COL32(28, 24, 16, 255);
            dl->AddRectFilledMultiColor(cMin, cMax, bgTop, bgTop, bgBot, bgBot);
        } else {
            ImU32 bg = hovered ? IM_COL32(37, 35, 44, 255) : IM_COL32(29, 28, 36, 255);
            dl->AddRectFilled(cMin, cMax, bg, 4.0f);
        }
        ImU32 border = active ? IM_COL32(197, 161, 85, 255)
                      : (hovered ? IM_COL32(110, 95, 55, 180)
                                 : IM_COL32(70, 60, 40, 110));
        dl->AddRect(cMin, cMax, border, 4.0f, 0, active ? 1.5f : 1.0f);
        if (active) {
            dl->AddRectFilled(
                ImVec2(cMin.x, cMax.y - 3),
                ImVec2(cMax.x, cMax.y + 4),
                IM_COL32(197, 161, 85, 40), 3.0f);
        }

        const std::string& label = labels[i];
        ImVec2 ts = ImGui::CalcTextSize(label.c_str());
        // Truncate if needed
        std::string drawLabel = label;
        if (ts.x > chipW - 12.0f) {
            // Find truncated length
            const char* ell = "...";
            float ellW = ImGui::CalcTextSize(ell).x;
            int lo = 0, hi = (int)label.size();
            while (lo < hi) {
                int mid = (lo + hi + 1) / 2;
                if (ImGui::CalcTextSize(label.substr(0, mid).c_str()).x + ellW <= chipW - 12.0f) lo = mid;
                else hi = mid - 1;
            }
            drawLabel = label.substr(0, lo) + ell;
            ts = ImGui::CalcTextSize(drawLabel.c_str());
        }
        ImU32 textCol = active ? IM_COL32(240, 226, 190, 255)
                               : IM_COL32(170, 162, 140, 255);
        ImVec2 textPos(cMin.x + chipW * 0.5f - ts.x * 0.5f,
                       cMin.y + chipH * 0.5f - ts.y * 0.5f);
        dl->AddText(textPos, textCol, drawLabel.c_str());

        if (isActiveInGame) {
            AlterEgo::UI::ActiveIndicator(dl, ImVec2(cMax.x - 6, cMin.y + 6));
        }
    }
    ImGui::PopID();

    if (needsScroll) dl->PopClipRect();

    ImGui::SetCursorScreenPos(ImVec2(stripOrigin.x - (needsScroll ? (arrowW + arrowGap) : 0),
                                     stripOrigin.y + chipH + 4.0f));
    return changed;
}
static void RenderEquipmentContextActions(const AlterEgo::Character& ch,const AlterEgo::EquipmentItem* eq,const Actions& actions,bool partial=false){
    if(!eq||!eq->id)return;
    using namespace AlterEgo::UI;
    const auto item_info=AlterEgo::GW2API::GetItemInfo(eq->id);
    const auto skin_info=eq->skin?AlterEgo::GW2API::GetSkinInfo(eq->skin):nullptr;
    MenuEntity item{"Item",item_info?item_info->name:std::string{},
        partial?AlterEgo::ChatLink::EncodeEntity(AlterEgo::LINK_ITEM,eq->id):
        AlterEgo::ChatLink::EncodeEntity(AlterEgo::LINK_ITEM,eq->id,eq->skin,
            eq->upgrades.size()>0?eq->upgrades[0]:0,eq->upgrades.size()>1?eq->upgrades[1]:0)};
    MenuEntity skin{"Skin",skin_info?skin_info->name:std::string{},
        AlterEgo::ChatLink::EncodeEntity(AlterEgo::LINK_SKIN,eq->skin)};
    std::vector<MenuEntity> upgrades;
    for(auto id:eq->upgrades)AddMenuUpgrade(upgrades,"Upgrade",id);
    for(auto id:eq->infusions)AddMenuUpgrade(upgrades,"Infusion",id);
    RenderGearEntityMenu(item,skin,upgrades,item_info?item_info->chat_link:std::string{},[&]{
        FindInInventoryMenuAction(eq->id,actions.openInventory);
        if(partial)return; // no claim about an individual stored instance
        const bool verifiedOwner=!ch.account_name.empty()&&AlterEgo::NativeAccounts::VerifiedAccountForCharacter(ch.name)==ch.account_name;
        if(BeginActionMenu("Item Locations",MenuIcon::Open,verifiedOwner,"Character ownership is not verified.")){
            AlterEgo::NativeAccounts::RenderItemAvailability(eq->id,ch.account_name,ch.name);
            ImGui::EndMenu();
        }
    });
}
static std::string EquippedDisplayName(const char* fallback,const EquipmentItem& eq,
    const auto& info,const auto& skin){
    if(eq.slot=="Relic")return EquipmentChoice::ResolvedRelicName(
        info?info->name:std::string{},skin?skin->name:std::string{},info&&info->rarity=="Legendary");
    if(skin)return skin->name;
    if(info)return info->name;
    return fallback;
}
static void RenderEquipmentSlot(const AlterEgo::Character& ch,const AlterEgo::EquipmentItem* eq, const char* slotName,
        const Actions& actions,const AlterEgo::UI::EquipmentText* row=nullptr,bool partial=false,Live::Health::SourceLabel source={}) {
    ImGui::PushID(slotName);

    if (!eq || eq->id == 0) {
        // Empty slot
        ImVec2 pos = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddRectFilled(
            pos, ImVec2(pos.x + ICON_SIZE, pos.y + ICON_SIZE),
            IM_COL32(40, 40, 40, 180));
        ImGui::GetWindowDrawList()->AddRect(
            pos, ImVec2(pos.x + ICON_SIZE, pos.y + ICON_SIZE),
            IM_COL32(80, 80, 80, 200));
        if(row)row->HitTarget("##equipment_row",false);
        else ImGui::Dummy(ImVec2(ICON_SIZE, ICON_SIZE));
        if (ImGui::IsItemHovered()) {
            ImGui::BeginTooltip();
            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "%s (%s)", slotName,partial?"Not reported":"Empty");
            ImGui::EndTooltip();
        }
    } else {
        // Show skin icon when available, item icon as fallback
        const auto item_info = AlterEgo::GW2API::GetItemInfo(eq->id);
        const auto skin_info = eq->skin ? AlterEgo::GW2API::GetSkinInfo(eq->skin) : nullptr;

        // Use offset ID for skin icons to avoid cache collision with item icons
        uint32_t display_id;
        std::string icon_url;
        const auto display_name=EquippedDisplayName(slotName,*eq,item_info,skin_info);
        std::string rarity = "Basic";

        if (skin_info) {
            display_id = AlterEgo::ArtworkRequest::SkinKey(eq->skin);
            icon_url = skin_info->icon_url;
            rarity = skin_info->rarity;
        } else {
            display_id = eq->id;
            if (item_info) {
                icon_url = item_info->icon_url;
                rarity = item_info->rarity;
            }
        }

        // Use item rarity for border color (actual item, not skin)
        if (item_info) rarity = item_info->rarity;

        Texture_t* tex = AlterEgo::IconManager::GetOrRequestIcon(display_id,icon_url);
        if (tex && tex->Resource) {
            ImVec4 borderColor = GetRarityColor(rarity);
            ImVec2 pos = ImGui::GetCursorScreenPos();
            if(row)ImGui::GetWindowDrawList()->AddImage(tex->Resource,pos,ImVec2(pos.x+ICON_SIZE,pos.y+ICON_SIZE));
            else ImGui::Image(tex->Resource, ImVec2(ICON_SIZE, ICON_SIZE));
            ImGui::GetWindowDrawList()->AddRect(
                pos, ImVec2(pos.x + ICON_SIZE, pos.y + ICON_SIZE),
                ImGui::ColorConvertFloat4ToU32(borderColor), 0.0f, 0, 2.0f);
        } else {
            ImVec4 col = GetRarityColor(rarity);
            ImVec2 pos = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddRectFilled(
                pos, ImVec2(pos.x + ICON_SIZE, pos.y + ICON_SIZE),
                ImGui::ColorConvertFloat4ToU32(ImVec4(col.x * 0.3f, col.y * 0.3f, col.z * 0.3f, 0.5f)));
            ImGui::GetWindowDrawList()->AddRect(
                pos, ImVec2(pos.x + ICON_SIZE, pos.y + ICON_SIZE),
                ImGui::ColorConvertFloat4ToU32(col), 0.0f, 0, 1.0f);
            if(!row)ImGui::Dummy(ImVec2(ICON_SIZE, ICON_SIZE));
        }
        if(row)row->HitTarget("##equipment_row",false);

        // Tooltip
        if (ImGui::IsItemHovered()) {
            BeginEquipmentTooltip(display_name,GetRarityColor(rarity),item_info.get(),
                tex?tex->Resource:nullptr,source.text,source.problem);
            if(partial){
                if(!eq->upgrades_observed&&!eq->upgrades.empty())ImGui::TextDisabled("Reported upgrades only; other sockets unknown.");
            }

            const auto binding=AlterEgo::EquipmentBindingState(*eq);
            RenderEquipmentTooltipBody(item_info.get(),binding==AlterEgo::ItemBinding::State::Character||binding==AlterEgo::ItemBinding::State::Account,[&]{
            if(binding!=AlterEgo::ItemBinding::State::Unknown){
                if(binding==AlterEgo::ItemBinding::State::Character&&!eq->bound_to.empty())
                    ImGui::TextWrapped("Bound to %s",eq->bound_to.c_str());
                else AlterEgo::UI::TooltipLine(AlterEgo::ItemBinding::Name(binding),AlterEgo::UI::TooltipBody);
            }
            if(eq->liveBinding&&binding==AlterEgo::ItemBinding::State::Unknown){
                const auto policy=AlterEgo::ItemBinding::PolicySummary(*eq->liveBinding);
                if(!policy.empty())ImGui::TextDisabled("%s",policy.c_str());
            }
            if(eq->charges>=0)ImGui::Text("Remaining charges: %lld",static_cast<long long>(eq->charges));

            // An explicit zero on selectable gear is not a missing stat observation.
            if(eq->stat_explicitly_empty&&!eq->stat_id)
                AlterEgo::UI::TooltipLine("Stats not selected",AlterEgo::UI::TooltipBody);

            // Stat type name (e.g. "Berserker's", "Minstrel's")
            if (eq->stat_id != 0) {
                const auto statInfo = AlterEgo::GW2API::GetItemStatInfo(eq->stat_id);
                if (statInfo && !statInfo->name.empty()) {
                    ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "%s", statInfo->name.c_str());
                }
            } else if (!eq->stat_explicitly_empty&&item_info && item_info->details.is_object() &&
                       item_info->details.contains("infix_upgrade") &&
                       item_info->details["infix_upgrade"].contains("id")) {
                uint32_t fixedStatId = AlterEgo::TooltipCore::FixedStatId(item_info->details);
                const auto statInfo = AlterEgo::GW2API::GetItemStatInfo(fixedStatId);
                if (statInfo && !statInfo->name.empty()) {
                    ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "%s", statInfo->name.c_str());
                }
            }

            // Attribute bonuses
            if (!eq->attributes.empty()) {
                for (const auto& [attr, val] : eq->attributes) {
                    // Format attribute name for display (CamelCase → spaced)
                    std::string displayAttr = AlterEgo::UI::FriendlyAttribute(attr);
                    ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.4f, 1.0f), "+%d %s", val, displayAttr.c_str());
                }
            } else if(item_info) {
                // A selectable item's fixed definition is not the actual selection.
                if(eq->stat_id)RenderSelectedItemStatDetails(eq->id,eq->stat_id);
                else if(AlterEgo::TooltipCore::FixedStatId(item_info->details)||!item_info->details.contains("stat_choices"))
                    RenderItemDefinitionDetails(*item_info,AlterEgo::TooltipCore::ItemAttributes);
            }

            },[&]{
            using namespace AlterEgo::TooltipCore;
            std::vector<UpgradeEntry> entries;
            for(auto id:eq->upgrades)if(id)entries.push_back({CachedUpgradeKind(id),id,{},{}});
            for(auto id:eq->infusions)if(id){
                const auto kind=CachedUpgradeKind(id);
                entries.push_back({kind==UpgradeKind::Enrichment?kind:UpgradeKind::Infusion,id,{},{}});
            }
            const bool retrieved=!partial&&!eq->physical_supplement&&eq->tab>0&&RetrievedComparisonTabKnown(ch,eq->tab,false);
            const auto upgradeCapacity=VerifiedRetrievedUpgradeCapacity(*eq);
            const auto infusionCapacity=VerifiedRetrievedInfusionCapacity(*eq);
            const bool upgradesComplete=SocketEvidence::RetrievedListKnown(eq->upgrades,retrieved)||
                SocketEvidence::UpgradesComplete(*eq,partial?std::nullopt:upgradeCapacity);
            const bool infusionsComplete=SocketEvidence::RetrievedListKnown(eq->infusions,retrieved)||
                SocketEvidence::InfusionsComplete(*eq,partial?std::nullopt:infusionCapacity);
            const bool amulet=CanonicalComparisonSlot(eq->slot)=="Amulet";
            const auto enrichmentCapacity=amulet&&item_info&&item_info->id==eq->id&&item_info->verified_at>0&&!eq->physical_supplement
                ?DefinitionEnrichmentSlots(item_info->details):std::nullopt;
            const auto empty=EmptyEquipmentSockets{
                SocketEvidence::UnusedPositions(eq->upgrade_positions,upgradeCapacity,eq->upgrades.size(),upgradesComplete&&SocketEvidence::ValidInstalledIds(eq->upgrades)),
                amulet?0:SocketEvidence::UnusedPositions(eq->infusion_positions,infusionCapacity,eq->infusions.size(),infusionsComplete&&SocketEvidence::ValidInstalledIds(eq->infusions)),
                amulet?SocketEvidence::UnusedPositions(eq->infusion_positions,enrichmentCapacity,eq->infusions.size(),infusionsComplete&&SocketEvidence::ValidInstalledIds(eq->infusions)):0};
            RenderInstalledUpgradeGroups(entries,item_info.get(),!amulet,infusionsComplete,empty);
            },[&]{
            // Appearance is a separate lightweight section, only when present.
            bool appearanceHeading=false;
            const auto appearance=[&]{if(!appearanceHeading){ImGui::Separator();AlterEgo::UI::TooltipLine("Appearance",AlterEgo::UI::TooltipBody);appearanceHeading=true;}};
            if (skin_info && item_info && item_info->default_skin && eq->skin != item_info->default_skin) {
                appearance();
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "Transmuted");
                ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "%s", item_info->name.c_str());
            }

            // Skin unlock status — only show if locked (unlocked is implied for equipped items)
            if (eq->skin != 0 && AlterEgo::GW2API::HasSkinUnlockData(eq->skin) &&
                !AlterEgo::GW2API::IsSkinUnlocked(eq->skin)) {
                appearance();ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "Skin Locked");
            }

            // Ordered retrieved dye observations can contain holes or differ
            // from the default skin layout. A channel count is not an index.
            if (!eq->dyes.empty()) {
                bool hasAny = false;
                for (std::size_t di = 0; di < DyeChannels::PositionCount; ++di) {
                    const auto observed=DyeChannels::Observe(eq->dyes,di);
                    if(observed.state==DyeChannels::State::Remover){
                        if(!hasAny){appearance();hasAny=true;}
                        ImGui::TextDisabled("Dye %d: Dye Remover",static_cast<int>(di+1));
                        continue;
                    }
                    if(observed.state==DyeChannels::State::Inapplicable||observed.state==DyeChannels::State::Unknown){
                        if(!hasAny){appearance();hasAny=true;}
                        ImGui::TextDisabled("Dye %d: %s",static_cast<int>(di+1),
                            observed.state==DyeChannels::State::Inapplicable?"Not applicable":"Not reported");
                        continue;
                    }
                    if(observed.state!=DyeChannels::State::Color)continue;
                    const auto dye = AlterEgo::GW2API::GetDyeColor(observed.id);
                    if (dye) {
                        if (!hasAny) { appearance(); hasAny = true; }
                        // Pick material-specific RGB; default to cloth when no skin material info
                        int cr = dye->cloth_r, cg = dye->cloth_g, cb = dye->cloth_b;
                        if (skin_info && di < skin_info->dye_slot_materials.size()) {
                            const auto& mat = skin_info->dye_slot_materials[di];
                            if (mat == "leather") { cr = dye->leather_r; cg = dye->leather_g; cb = dye->leather_b; }
                            else if (mat == "metal") { cr = dye->metal_r; cg = dye->metal_g; cb = dye->metal_b; }
                        }
                        ImVec4 dyeCol((float)cr / 255.0f, (float)cg / 255.0f,
                                      (float)cb / 255.0f, 1.0f);
                        ImGui::PushID(static_cast<int>(di));
                        ImGui::ColorButton("##dye", dyeCol, 0, ImVec2(12, 12));
                        ImGui::PopID();
                        ImGui::SameLine();
                        ImGui::Text("Dye %d: %s",static_cast<int>(di+1),dye->name.c_str());
                    }
                }
            }

            },true,eq->slot=="Relic"&&EquipmentChoice::SpecificRelicName(display_name));
            EndEquipmentTooltip();
        }

        ImGui::PushID(static_cast<int>(eq->id));AlterEgo::UI::EntityContext("##eq_ctx",[&]{RenderEquipmentContextActions(ch,eq,actions,partial);});ImGui::PopID();
    }

    ImGui::PopID();
}

// Find equipment for a slot + tab
const AlterEgo::EquipmentItem* FindEquipment(
    const AlterEgo::Character& ch, const std::string& slot, int tab)
{
    for (const auto& eq : ch.equipment) {
        if (eq.slot == slot && (eq.tab == tab || eq.tab == 0)) {
            return &eq;
        }
    }
    return nullptr;
}

// Helper: render one equipment row with label LEFT of icon (for right column)
// Shared resolution of display name + rarity for an equipped slot
static void ResolveEquipDisplay(const AlterEgo::EquipmentItem* eq, const char* slot,
                                std::string& outName, std::string& outRarity) {
    outName = "---";
    outRarity = "Basic";
    if (!eq || eq->id == 0) {
        outName = SlotDisplayName(slot);
        return;
    }
    const auto info = AlterEgo::GW2API::GetItemInfo(eq->id);
    const auto skin = eq->skin ? AlterEgo::GW2API::GetSkinInfo(eq->skin) : nullptr;
    if (info) outRarity = info->rarity;
    outName=EquippedDisplayName(SlotDisplayName(slot),*eq,info,skin);
}
// Live data keeps its own icon, tooltip and instance-specific actions, but
// shares geometry and text wrapping with saved equipment.
static void RenderEquipRow(const AlterEgo::Character& ch, const char* slot, int tab,const Actions& actions,
    const ConfigurationComparison::EquipmentProjection* projection=nullptr,Live::Health::SourceLabel source={}) {
    const auto* eq=FindEquipment(ch,slot,tab);
    std::string name,rarity;ResolveEquipDisplay(eq,slot,name,rarity);
    const auto pos=ImGui::GetCursorScreenPos();
    const float width=ImGui::GetContentRegionAvail().x;
    AlterEgo::UI::EquipmentText text(pos,ICON_SIZE,width);
    if(eq&&eq->id){
        text.Line(name,ImGui::ColorConvertFloat4ToU32(GetRarityColor(rarity)));
        text.Line(BuildEquipSubtitle(eq),IM_COL32(150,142,120,230));
    }else text.Line(projection?name+(eq&&eq->explicitly_empty?" (empty)":" (not reported)"):name,ImGui::GetColorU32(ImGuiCol_TextDisabled));
    ImGui::PushID(slot);
    // A missing current body is not an API or Live observation.
    // Keep the retrieved row layout, but do not label an unestablished
    // zero/missing slot as Empty in its tooltip.
    const bool knownEmpty=KnownEmptyComparisonPosition(ResolveComparisonEquipment(ch.equipment,slot,tab),
        RetrievedComparisonTabKnown(ch,tab,projection!=nullptr));
    RenderEquipmentSlot(ch,eq,SlotDisplayName(slot),actions,&text,
        eq&&eq->id?projection!=nullptr:!knownEmpty,source);
    ImGui::PopID();
}


// Render the equipment panel (game-matching layout)
// Build a native GW2 wardrobe template chat link ([&...], type 0x0F) from the
// armor + weapons shown on the given equipment tab. Per slot: the transmuted
// skin if present, otherwise the item's default skin; plus up to 4 armor dyes.
// Underwater gear and outfits are intentionally omitted.
std::string BuildWardrobeLink(const AlterEgo::Character& ch, int tab) {
    using namespace AlterEgo;

    const auto effectiveSkin=[](const EquipmentItem& eq)->uint32_t{
        return Live::Configuration::EffectiveRetrievedSkin(eq,[](uint32_t id){return GW2API::GetItemInfo(id);});
    };
    const auto evidence=Live::RuntimeHost::CurrentConfiguration(ch.account_name,ch.name,GW2API::GetCharacterDataRevision());
    const auto wardrobe=Live::Configuration::ProjectRetrievedWardrobe(ch,tab,evidence.EquipmentFor(ch,tab),
        evidence.equipmentConflicts.BodyMask(tab),effectiveSkin);
    return wardrobe?ChatLink::EncodeWardrobe(*wardrobe):std::string{};
}
static void RenderLiveComponentSaveMenu(const AlterEgo::Character& ch, int tab,
                                        int kind, const char* label,const Actions& actions) {
    if (ImGui::BeginPopupContextItem(label)) {
        const auto evidence=Live::RuntimeHost::CurrentConfiguration(ch.account_name,ch.name,GW2API::GetCharacterDataRevision());
        const bool available=evidence.EquipmentFor(ch,tab)||
            (!evidence.EquipmentConflictFor(tab,ch.active_equipment_tab)&&CaptureSource::HasRetrievedEquipmentBody(ch,tab));
        if (AlterEgo::UI::MenuAction("Save to Library...",AlterEgo::UI::MenuIcon::Save,available)) {
            int idx = 0;
            for (int i = 0; i < (int)ch.build_tabs.size(); ++i)
                if (ch.build_tabs[i].is_active) { idx = i; break; }
            actions.saveLive(ch, ch.build_tabs.empty()?AlterEgo::BuildTemplate{}:ch.build_tabs[idx], tab, kind);
        }
        ImGui::EndPopup();
    }
}

// Explicit visible equipment demand, not an inventory-wide background sweep.
void DemandVisibleEquipmentMetadata(const AlterEgo::Character& ch,int tab,bool tools){
    std::vector<uint32_t> ids,stats,skins;
    for(const auto& eq:ch.equipment){
        const bool utility=AlterEgo::CharacterTools::Utility(eq.slot);
        if(utility!=tools||(eq.tab!=0&&eq.tab!=tab))continue;
        if(eq.id)ids.push_back(eq.id);
        if(eq.skin)skins.push_back(eq.skin);
        const auto item=AlterEgo::GW2API::GetItemInfo(eq.id);
        const auto stat=eq.stat_id?eq.stat_id:item?AlterEgo::TooltipCore::FixedStatId(item->details):0;
        if(stat)stats.push_back(stat);
        for(auto id:eq.upgrades)if(id)ids.push_back(id);
        for(auto id:eq.infusions)if(id)ids.push_back(id);
    }
    if(!ids.empty())AlterEgo::GW2API::FetchItemDetailsAsync(ids);
    if(!stats.empty())AlterEgo::GW2API::FetchItemStatDetailsAsync(stats);
    if(!skins.empty())AlterEgo::GW2API::FetchSkinDetailsAsync(skins);
}
// Character-wide utility items use the existing equipment icon, tooltip and
// context menu; no template selector or save-to-loadout action.
void RenderCharacterToolsPanel(const AlterEgo::Character& ch,const Actions& actions) {
    using namespace AlterEgo;
    DemandVisibleEquipmentMetadata(ch,ch.active_equipment_tab,true);
    const auto row=[&](const char* slot,const char* label,bool gathering,bool charges) {
        ImGui::PushID(slot);
        const auto* eq=CharacterTools::Find(ch.equipment,slot,ch.active_equipment_tab);
        if(!eq){
            ImGui::TextUnformatted(label);
            ImGui::SameLine();
            ImGui::TextDisabled("Not reported");
            ImGui::PopID();return;
        }
        const auto info = GW2API::GetItemInfo(eq->id);
        const std::string name=info&&!info->name.empty()?info->name:"Item #"+std::to_string(eq->id);
        RenderEquipmentSlot(ch,eq,label,actions);
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::TextUnformatted(label);
        ImGui::PushStyleColor(ImGuiCol_Text,GetRarityColor(info?info->rarity:"Basic"));
        ImGui::TextWrapped("%s",name.c_str());
        ImGui::PopStyleColor();
        if(info&&ImGui::IsItemHovered())RenderItemDefinitionTooltip(*info);
        ImGui::PushID(static_cast<int>(eq->id));UI::EntityContext("##tool_item",[&]{RenderEquipmentContextActions(ch,eq,actions);});ImGui::PopID();
        if(eq->skin){
            const auto skin = GW2API::GetSkinInfo(eq->skin);
            const auto skinName=skin&&!skin->name.empty()?skin->name:"Skin #"+std::to_string(eq->skin);
            ImGui::TextWrapped("Skin: %s",skinName.c_str());
            ImGui::PushID(static_cast<int>(eq->skin));UI::EntityContext("##tool_skin",[&]{CopyEntityMenu(skin?skin->name:std::string{},LINK_SKIN,eq->skin);});ImGui::PopID();
        }
        if(charges){
            if(eq->charges>=0)ImGui::Text("Remaining charges: %lld",static_cast<long long>(eq->charges));
            // Unknown charges are omitted; explicit zero is still reported.
        }
        if(gathering){
            bool reported=false;
            for(auto id:eq->upgrades){
                if(!id)continue;
                reported=true;
                const auto glyph = GW2API::GetItemInfo(id);
                const auto glyphName=glyph&&!glyph->name.empty()?glyph->name:"Item #"+std::to_string(id);
                ImGui::TextWrapped("Glyph: %s",glyphName.c_str());
                if(glyph&&ImGui::IsItemHovered())RenderInstalledUpgradeTooltip(*glyph);
                ImGui::PushID(static_cast<int>(id));UI::EntityContext("##tool_glyph",[&]{CopyEntityMenu(glyph?glyph->name:std::string{},LINK_ITEM,id);});ImGui::PopID();
            }
            if(!reported){
                ImGui::TextDisabled("Glyph: Unknown");
                if(ImGui::IsItemHovered())AlterEgo::UI::Hint("The GW2 API may omit installed glyphs. Unknown does not mean empty.");
            }
        }
        ImGui::EndGroup();
        ImGui::Spacing();
        ImGui::PopID();
    };
    RenderSectionHeader("Gathering Tools",UI::SectionGold);
    row("Pick","Mining Pick",true,true);
    row("Axe","Logging Axe",true,true);
    row("Sickle","Harvesting Sickle",true,true);
    RenderSectionHeader("Fishing",UI::SectionGold);
    row("FishingRod","Fishing Rod",false,false);
    row("FishingLure","Lure",false,true);
    row("FishingBait","Bait",false,true);
    RenderSectionHeader("Jade Bot",UI::SectionGold);
    row("PowerCore","Power Core",false,false);
    row("SensoryArray","Sensory Array",false,false);
    row("ServiceChip","Service Chip",false,false);
}

void RenderEquipmentPanel(const AlterEgo::Character& ch,State& state,const Actions& actions) {
    // Both detail views start at the same origin below the Equipment / Build tabs.
    // Equipment items supply their own padding further down the pane.

    // Equipment tab selector. Inactive characters keep their last admitted
    // observation; gameplay actions and capture still use current receipts.
    auto evidence=Live::RuntimeHost::DisplayConfiguration(ch,GW2API::GetCharacterDataRevision());
    const int observed=evidence.ObservedEquipmentTab(ch);
    const int retrievedMax=EquipmentTabCore::Count(ch);
    const int maxTab=std::max({retrievedMax,observed,Live::RuntimeHost::RetainedEquipmentTabCount(evidence)});
    const int active=observed>0?observed:ch.active_equipment_tab;
    int tab=ConfigurationComparison::DetailEquipmentTab(state.equipmentTab,ch.active_equipment_tab,observed,maxTab);

    // Equipment tab chips. Always shown (even for a single tab) so the tab is a
    // consistent right-click target for the Fashion menu.
    {
        std::vector<std::string> labels;
        std::vector<bool> activeMarkers;
        labels.reserve(maxTab);
        activeMarkers.reserve(maxTab);
        for (int t = 1; t <= maxTab; t++) {
            std::string label;
            auto nameIt = ch.equipment_tab_names.find(t);
            if (nameIt != ch.equipment_tab_names.end() && !nameIt->second.empty()) {
                label = nameIt->second;
            } else {
                label = "Tab " + std::to_string(t);
            }
            labels.push_back(label);
            activeMarkers.push_back(active == t);
        }
        int selIdx = tab - 1;
        int fashionChip = -1;
        if (RenderChipStrip(labels, activeMarkers, selIdx, state.equipmentScroll, "##equip_chips",
                            "Right-click for fashion options", &fashionChip)) {
            tab=selIdx+1;
            state.equipmentTab = tab==active?0:tab;
            actions.equipmentChanged();
        }
        if (fashionChip >= 0&&(evidence.EquipmentFor(ch,fashionChip+1)||CaptureSource::HasRetrievedEquipmentBody(ch,fashionChip+1))) {
            state.fashionMenuTab = fashionChip + 1;
            ImGui::OpenPopup("##fashion_menu");
        }
    }

    // Refresh the displayed tab immediately after a chip selection.
    if (state.equipmentTab > 0 && state.equipmentTab <= maxTab)
        tab = state.equipmentTab;
    evidence=Live::RuntimeHost::ResolveVisibleEquipmentEvidence(ch,tab,state.equipmentTab>0,
        GW2API::GetCharacterDataRevision(),std::move(evidence));
    const auto projection=ConfigurationComparison::Equipment(ch,evidence.EquipmentFor(ch,tab),tab,
        evidence.MissingSelectedEquipmentBody(ch,tab,
            [](const Character& owner,int selected){return CaptureSource::HasRetrievedEquipmentBody(owner,selected);}));
    const auto& display=projection?projection->value:ch;
    DemandVisibleEquipmentMetadata(display,tab,false);
    const auto health=Live::RuntimeHost::Status();
    const auto source=Live::SourceUI::Label(health,GWL_CAP_EQUIPMENT,
        Live::SourceUI::CurrentCharacter(ch.account_name,ch.name),
        projection&&!projection->missingBody,!projection&&CaptureSource::HasRetrievedEquipmentBody(ch,tab));
    if(projection&&projection->missingBody)ImGui::TextDisabled("No current equipment observation");
    else if(source.text){
        Live::SourceUI::Text(source,"Equipment: ");
        if(projection&&ImGui::IsItemHovered())UI::Hint("Only reported configuration fields are shown. Skin and ordered dye observations may be reported by Live. Unavailable channels are not assumed removed. Wardrobe export requires compatible exact-template appearance.");
    }
    if(!projection&&evidence.EquipmentConflictFor(tab,ch.active_equipment_tab))
        ImGui::TextDisabled("Retrieved equipment may not reflect the current configuration.");

    // Fashion menu: share the right-clicked tab's look as a wardrobe template chat link.
    if (ImGui::BeginPopup("##fashion_menu")) {
        int fTab = (state.fashionMenuTab > 0) ? state.fashionMenuTab : tab;
        if(!evidence.EquipmentFor(ch,fTab)&&!CaptureSource::HasRetrievedEquipmentBody(ch,fTab)){
            ImGui::TextDisabled("No recorded equipment for this tab.");
            ImGui::EndPopup();
        }else{
        {
        AlterEgo::UI::MenuSection section("equipment","Equipment");
        const int index=Live::RuntimeHost::BrowsingBuildIndex(ch,-1,evidence);
        const auto* build=Live::RuntimeHost::BrowsingBuildSource(ch,index,evidence);
        if (AlterEgo::UI::MenuAction("Save to Library...",AlterEgo::UI::MenuIcon::Save,build||evidence.EquipmentFor(ch,fTab)||CaptureSource::HasRetrievedEquipmentBody(ch,fTab)))
            actions.saveLive(ch,build?*build:AlterEgo::BuildTemplate{},fTab,build?-1:SaveEntireEquipmentSet);
        if(AlterEgo::UI::MenuAction("Save Equipment Set...",AlterEgo::UI::MenuIcon::Save,evidence.EquipmentFor(ch,fTab)||CaptureSource::HasRetrievedEquipmentBody(ch,fTab)))
            actions.saveLive(ch,AlterEgo::BuildTemplate{},fTab,SaveEntireEquipmentSet);
        }
        {
        AlterEgo::UI::MenuSection section("fashion","Fashion",true);
        if (AlterEgo::UI::MenuAction("Copy Wardrobe Template chat link",AlterEgo::UI::MenuIcon::Link)) {
            std::string link = BuildWardrobeLink(ch, fTab);
            if (!link.empty()) {
                CopyToClipboard(link);
                if (APIDefs) APIDefs->GUI_SendAlert("Wardrobe code copied to clipboard! Paste in GW2 chat.");
            } else if (APIDefs) {
                APIDefs->GUI_SendAlert("Wardrobe code unavailable; refresh retrieved equipment to resolve appearance changes.");
            }
        }
        // Pie UI performs the optional native Wardrobe Template action.
        if (AlterEgo::UI::NativePreviewMenuAction(actions.canPreview())) {
            const auto link=BuildWardrobeLink(ch,fTab);
            if(!link.empty())actions.preview(link);
            else if(APIDefs)APIDefs->GUI_SendAlert("Wardrobe preview unavailable; refresh retrieved equipment.");
        }
        }
        ImGui::EndPopup();
        }
    }

    ImGui::Spacing();

    AlterEgo::UI::EquipmentLayout("##live_gear",true,
        [&](const char* slot){RenderEquipRow(display,slot,tab,actions,projection?&*projection:nullptr,source);},
        [&](const char* label,int kind){
            RenderSectionHeader(label,AlterEgo::UI::SectionGold);
            if(kind>=0&&(evidence.EquipmentFor(ch,tab)||CaptureSource::HasRetrievedEquipmentBody(ch,tab))){ImGui::PushID(label);RenderLiveComponentSaveMenu(ch,tab,kind,"##save_live_section",actions);ImGui::PopID();}
        },AlterEgo::UI::AllEquipmentSections,[&]{
            std::array<std::string,6> types;
            constexpr const char* slots[]={"WeaponA1","WeaponA2","WeaponB1","WeaponB2","WeaponAquaticA","WeaponAquaticB"};
            for(size_t i=0;i<types.size();++i){
                const auto* eq=FindEquipment(display,slots[i],tab);
                if(!eq||!eq->id)continue;
                const auto info=AlterEgo::GW2API::GetItemInfo(eq->id);
                if(info&&info->details.is_object()&&info->details.contains("type")&&info->details["type"].is_string())
                    types[i]=info->details["type"].get<std::string>();
            }
            // Equipment tabs do not establish their own specialization. Only
            // the active equipment tab can use the positively active build.
            const AlterEgo::BuildTemplate* active=nullptr;
            std::optional<ConfigurationComparison::BuildFallback> buildProjection;
            if(tab==(observed>0?observed:ch.active_equipment_tab)){
                const int buildTab=evidence.ObservedBuildTab(ch);
                if(const auto* body=evidence.BuildFor(ch,buildTab)){
                    buildProjection=ConfigurationComparison::Build(ch,*body,
                        evidence.BuildSelectionConflictFor(buildTab,ch.active_build_tab),evidence.BuildBodyConflictMask(buildTab));
                    active=&buildProjection->value;
                }
                else {
                    bool multiple=false;
                    for(const auto& build:ch.build_tabs)if(buildTab>0?build.tab==buildTab:build.is_active){if(active)multiple=true;active=&build;}
                    if(multiple||(active&&(active->profession!=ch.profession||
                        evidence.BuildConflictFor(active->tab,ch.active_build_tab))))active=nullptr;
                }
            }
            ImGui::PushID(ch.name.c_str());ImGui::PushID(ch.created.c_str());ImGui::PushID(tab);
            ImGui::PushID(active?active->tab:-1);
            actions.weaponSkills(ch.profession,types,active?active->specializations:nullptr,
                active?&active->terrestrial_skills:nullptr,active?&active->aquatic_skills:nullptr);
            ImGui::PopID();ImGui::PopID();ImGui::PopID();ImGui::PopID();
        });
    if(!projection)RenderLiveInfusionTotals(ch, tab, [&]() {
        RenderLiveComponentSaveMenu(ch, tab, 8, "##save_live_infusions",actions);
    });
    else if(!projection->missingBody){
        RenderLiveInfusionTotals(projection->value,tab,[&]{
            RenderLiveComponentSaveMenu(ch,tab,8,"##save_live_infusions",actions);
        },true);
    }
}
void RenderBuildPanel(const AlterEgo::Character& ch,State& state,const Actions& actions) {
    const auto revision=GW2API::GetCharacterDataRevision();
    auto evidence=Live::RuntimeHost::DisplayConfiguration(ch,revision);
    const int observed=evidence.ObservedBuildTab(ch);
    const int retrievedCount=static_cast<int>(ch.build_tabs.size());
    namespace R=Live::RuntimeHost;
    const auto indices=R::BrowsingBuildIndices(ch,evidence);
    const int autoIndex=R::BrowsingBuildIndex(ch,-1,evidence);
    if(indices.empty()){
        ImGui::TextDisabled("No build tabs available.");
        return;
    }
    if(state.buildTab>=0){
        const int normalized=R::BrowsingBuildIndex(ch,state.buildTab,evidence);
        state.buildTab=normalized==autoIndex?-1:normalized;
    }
    const int selectedIndex=R::BrowsingBuildIndex(ch,state.buildTab,evidence);
    const auto selectedIt=std::find(indices.begin(),indices.end(),selectedIndex);
    int selected=selectedIt==indices.end()?-1:static_cast<int>(selectedIt-indices.begin());
    std::vector<std::string> labels;
    std::vector<bool> activeMarkers;
    for(int index:indices){
        const int tab=R::BuildTabForIndex(ch,index,observed);
        if(R::IsLiveBuildIndex(index)){
            labels.push_back("Tab "+std::to_string(tab)+" (Live)");
            activeMarkers.push_back(tab==observed);
        }else{
            const auto& bt=ch.build_tabs[index];
            labels.push_back(bt.name.empty()?"Tab "+std::to_string(bt.tab):bt.name);
            activeMarkers.push_back(observed>0?bt.tab==observed:bt.is_active);
        }
    }
    int buildMenuChip=-1;
    if(RenderChipStrip(labels,activeMarkers,selected,state.buildScroll,"##build_chips",
                       "Right-click retrieved tabs for build options",&buildMenuChip)&&selected>=0&&selected<static_cast<int>(indices.size()))
        state.buildTab=indices[selected]==autoIndex?-1:indices[selected];
    if(buildMenuChip>=0&&buildMenuChip<retrievedCount){
        state.buildMenuTab=buildMenuChip;
        ImGui::OpenPopup("##build_menu");
    }
    // Capture/export always uses the original retrieved row.
    if(ImGui::BeginPopup("##build_menu")){
        const int i=state.buildMenuTab;
        if(i>=0&&i<retrievedCount){
            const auto& mbt=ch.build_tabs[i];
            CopyNameMenuItem(mbt.name);
            LibraryView::RenderLiveBuildLinkCopy(ch,mbt);
            if(UI::MenuAction("Save to Library...",UI::MenuIcon::Save))actions.saveLive(ch,mbt,0,-1);
        }else ImGui::TextDisabled("No retrieved build for this tab.");
        ImGui::EndPopup();
    }
    // Renew the exact visible build independently of equipment inspection.
    // Capture and export use the same exact selected template.
    const int requestedIndex=selected>=0&&selected<static_cast<int>(indices.size())?indices[selected]:selectedIndex;
    const int requestedTab=R::BuildTabForIndex(ch,requestedIndex,observed);
    evidence=R::ResolveVisibleBuildEvidence(ch,requestedTab,state.buildTab>=0,revision,std::move(evidence));
    const auto* bt=R::BrowsingBuildSource(ch,requestedIndex,evidence);
    if(!bt){
        ImGui::TextDisabled("No current build observation.");
        return;
    }
    std::optional<ConfigurationComparison::BuildFallback> projection;
    if(const auto* current=evidence.BuildFor(ch,bt->tab)){
        projection=ConfigurationComparison::Build(ch,*current,evidence.BuildSelectionConflictFor(bt->tab,ch.active_build_tab),
            evidence.BuildBodyConflictMask(bt->tab));
        bt=&projection->value;
        Live::SourceUI::Text(Live::SourceUI::Label(Live::RuntimeHost::Status(),GWL_CAP_BUILD,
            Live::SourceUI::CurrentCharacter(ch.account_name,ch.name),true,projection->Any()),"Build: ");
        if(ImGui::IsItemHovered())UI::Hint("Save and Share use qualified selected configuration. Unknown requirements are not exported as complete templates.");
    }else if(evidence.BuildConflictFor(bt->tab,ch.active_build_tab)){
        // A contradictory retrieved body is not an empty current build.
        // Without an admitted body, do not reconstruct it from old fields.
        projection.emplace();projection->value.tab=bt->tab;projection->value.profession=ch.profession;
        bt=&projection->value;
        ImGui::TextDisabled("Retrieved build may not reflect the selected configuration.");
    }else{
        Live::SourceUI::Text(Live::SourceUI::Label(Live::RuntimeHost::Status(),GWL_CAP_BUILD,
            Live::SourceUI::CurrentCharacter(ch.account_name,ch.name),false,true),"Build: ");
    }
    AlterEgo::GW2API::FetchSpecDetailsAsync({bt->specializations[0].spec_id,bt->specializations[1].spec_id,bt->specializations[2].spec_id});
    AlterEgo::GW2API::FetchProfessionInfoAsync(bt->profession);
    ImGui::Indent(4.0f);
    actions.specializations(*bt);
    ImGui::Spacing();
    actions.companions(*bt);
    if(bt->profession!="Revenant")for(bool aquatic:{false,true}){
        ImGui::PushID(aquatic?"live_water_skills":"live_land_skills");
        actions.skills(*bt,aquatic);
        ImGui::PopID();
    }
    ImGui::Unindent(4.0f);
}
// Ranger collection consumes the same immutable public catalog and
// identity-qualified durable projection. Filters never modify ownership.
void RenderCharacterPetsPanel(const Character& ch,State& state,const std::optional<CharacterIdentity::Address>& address,void (*requestView)(const CharacterIdentity::Ref&,int)){
    using namespace AlterEgo;
    using namespace AlterEgo::LibraryView;
    namespace PO=PetOwnership;
    const bool buildsVerified=address.has_value()&&ch.scope_stamps[CharacterScopes::Index(CharacterScopes::Builds)]>0;
    // Permanent ownership and configured membership have independent
    // evidence. The existing retrieved historical positives and qualified
    // roster registry remain ownership evidence; Live selections alone do
    // not assert a roster observation or the currently summoned pet.
    auto ownership=PO::WithVerifiedMembership(
        address?NativeAccounts::CharacterPets(address->Reference()):PO::Collection{},
        buildsVerified?PO::BuildMemberships(ch.build_tabs):PO::Memberships{});
    if(address){NativeAccounts::PollPetDemand(*address);NativeAccounts::OverlayCurrentPetOwnership(*address,ownership);}
    const auto configuration=Live::RuntimeHost::DisplayConfiguration(ch,GW2API::GetCharacterDataRevision());
    const int observed=configuration.ObservedBuildTab(ch);
    const int activeTab=observed>0?observed:
        configuration.BuildConflictFor(ch.active_build_tab,ch.active_build_tab)?0:ch.active_build_tab;
    const int viewedIndex=Live::RuntimeHost::BrowsingBuildIndex(ch,state.buildTab,configuration);
    const int viewedTab=Live::RuntimeHost::BuildTabForIndex(ch,viewedIndex,observed);
    const auto selectedTabs=ConfigurationComparison::PetMembership(ch,address.has_value(),buildsVerified,activeTab,viewedTab,
        [&](int tab){return configuration.BuildFor(ch,tab);},
        [&](int tab){return configuration.BuildSelectionConflictFor(tab,ch.active_build_tab);},
        [&](int tab){return configuration.BuildBodyConflictMask(tab);});
    const auto membership=PO::BuildMemberships(selectedTabs.tabs);
    // Only admitted template selections describe membership, not the
    // mere existence of a retrieved build snapshot. Missing observations
    // are not a collection failure or a negative ownership observation.
    const bool hasRecordedMembership=std::any_of(selectedTabs.tabs.begin(),selectedTabs.tabs.end(),[](const auto& tab){
        return ConfigurationComparison::KnownCompanionPositions(tab,false)!=0;
    });
    const auto active=[&](uint32_t id){return activeTab>0&&PO::InTab(membership,id,activeTab);};
    auto viewBuild=[&](int tab){
        if(address&&((buildsVerified&&PO::TabIndex(ch.build_tabs,tab)>=0)||configuration.BuildFor(ch,tab)))
            requestView(address->Reference(),tab);
    };
    auto membershipText=[&](const PO::Membership& m){
        const size_t position=(m.aquatic?2u:0u)+static_cast<size_t>(m.slot-1);
        return std::string(m.aquatic?"Aquatic":"Terrestrial")+" "+std::to_string(m.slot)+
            (selectedTabs.Live(m.tab,position)?" (Live)":" (API)");
    };
    auto tabName=[&](int tab){
        const int index=PO::TabIndex(ch.build_tabs,tab);
        if(index<0)return "Tab "+std::to_string(tab);
        const auto& bt=ch.build_tabs[index];
        return "Tab "+std::to_string(tab)+(bt.name.empty()?"":" - "+bt.name);
    };
    GW2API::FetchPetsAsync();
    const auto catalog=PublicCatalog::Get();
    // Missing definitions cannot block the visible Live demand or hide an
    // independently observed pet. Use a presentation-only fallback row.
    auto petRows=catalog->pets;
    std::set<uint32_t> unresolved;
    for(const auto& [id,evidence]:ownership)if(!PublicCatalog::FindPet(catalog->pets,id))unresolved.insert(id);
    for(const auto& [id,slots]:membership)if(!PublicCatalog::FindPet(catalog->pets,id))unresolved.insert(id);
    for(auto id:unresolved){PublicCatalog::Pet pet;pet.id=id;pet.name="Pet #"+std::to_string(id);petRows.push_back(std::move(pet));}
    if(petRows.empty()){RenderSpinner("Loading pet catalog...");return;}
    auto& search=state.petSearch;
    auto& filter=state.petFilter;
    auto& mode=state.petMode;
    auto& selected=state.selectedPet;
    const char* filters[]={"All","Confirmed / observed","Observed","Manually owned","Not owned","Unknown","Active build","Any build"};
    UI::SearchToolbar("ranger_pet_search","Search pets...",search,[&]{
        UI::FilterChips chips;
        if(filter)chips.push_back({"ownership",filters[filter],[&state]{state.petFilter=0;}});
        return chips;
    },[&]{UI::FilterChoice("Ownership",filter,filters,IM_ARRAYSIZE(filters));},[&state]{state.petFilter=0;});
    const char* views[]={"List","Grid"};
    UI::FilterChoice("View",mode,views,IM_ARRAYSIZE(views));
    ImGui::TextDisabled("Ownership is manual or observed in retrieved builds and qualified Live evidence; not a complete game unlock list.");
    if(!hasRecordedMembership&&(filter==6||filter==7))ImGui::TextDisabled("No build selections recorded.");
    if(!address)ImGui::TextDisabled("Verified character identity unavailable; ownership edits disabled.");
    const auto words=Search::Words(search);
    std::vector<const PublicCatalog::Pet*> visible;
    PO::Counts counts;
    for(const auto& pet:petRows){
        const auto evidence=PO::Get(ownership,pet.id);
        counts.Add(evidence);
        if(!PO::Matches(static_cast<PO::Filter>(filter),evidence,active(pet.id),membership.count(pet.id)!=0))continue;
        if(!Search::Matches(pet.name,words))continue;
        visible.push_back(&pet);
    }
    ImGui::TextDisabled("%zu / %zu confirmed or observed | %zu shown",counts.confirmed,petRows.size(),visible.size());
    const float progress=petRows.empty()?0.f:static_cast<float>(counts.confirmed)/petRows.size();
    ImGui::ProgressBar(progress,ImVec2(-1,6),"");
    if(ImGui::IsItemHovered()){
        const std::string details=std::to_string(counts.observed)+" observed; "+std::to_string(counts.manualOwned)+
            " manually owned (may overlap). "+std::to_string(counts.notOwned)+" marked not owned; "+
            std::to_string(counts.unknown)+" unknown. Progress is not an API unlock total.";
        UI::DetailTooltip("Collection evidence",details.c_str());
    }
    if(const auto* pet=PublicCatalog::FindPet(petRows,selected)){
        ImGui::Separator();
        const auto choice=ResolveProfessionChoice(false,pet->id);
        ImGui::TextUnformatted(choice.name.c_str());
        UI::EntityContext("##selected_pet_name",[&]{ProfessionChoiceActions(false,choice);});
        if(!choice.description.empty())ImGui::TextWrapped("%s",choice.description.c_str());
        std::vector<uint32_t> missing;
        for(const auto& skill:choice.skills)if(skill.id)missing.push_back(skill.id);
        if(!missing.empty())GW2API::FetchSkillDetailsAsync(missing);
        RenderCompanionAssociatedSkills(choice,30.f);
        const auto evidence=PO::Get(ownership,pet->id);
        ImGui::TextDisabled("Ownership: %s%s",PO::Label(evidence.State()),evidence.observed&&evidence.manual==PO::Manual::Owned?" (also observed)":"");
        const auto found=membership.find(pet->id);
        if(found!=membership.end()){
            ImGui::TextDisabled("Recorded build membership");
            for(size_t i=0;i<found->second.size();){
                const int tab=found->second[i].tab;
                std::string label=tabName(tab);
                if(tab==activeTab)label+=" [Active tab]";
                if(tab==viewedTab)label+=" [Viewed]";
                label+=": ";
                size_t end=i;
                for(;end<found->second.size()&&found->second[end].tab==tab;++end){
                    if(end>i)label+=", ";
                    label+=membershipText(found->second[end]);
                }
                ImGui::PushID(tab);
                if(UI::SelectableOption((label+"###pet_build_membership").c_str(),false))viewBuild(tab);
                if(ImGui::IsItemHovered())UI::Hint("View the build tab in Alter Ego when available. Does not change the in-game build or summoned pet.");
                UI::EntityContext("##pet_membership_actions",[&]{
                    const int index=PO::TabIndex(ch.build_tabs,tab);
                    if(index>=0){
                        const auto& bt=ch.build_tabs[index];
                        CopyNameMenuItem(bt.name.empty()?"Tab "+std::to_string(tab):bt.name);
                        RenderLiveBuildLinkCopy(ch,bt);
                        if(UI::MenuAction("View Build Tab",UI::MenuIcon::Open))viewBuild(tab);
                    }
                });
                ImGui::PopID();
                i=end;
            }
        }else if(hasRecordedMembership)ImGui::TextDisabled("No recorded build membership");
        ImGui::Separator();
    }
    auto actions=[&](const PublicCatalog::Pet& pet,const PO::Evidence& evidence){
        ProfessionChoiceActions(false,ResolveProfessionChoice(false,pet.id));
        ImGui::Separator();
        auto save=[&](PO::Manual value){
            if(address&&!NativeAccounts::SetCharacterPetOwnership(*address,pet.id,value)&&APIDefs)
                APIDefs->GUI_SendAlert("Pet ownership could not be saved; refresh the character identity.");
        };
        if(UI::MenuAction("Mark owned",UI::MenuIcon::Edit,address.has_value()&&evidence.manual!=PO::Manual::Owned))save(PO::Manual::Owned);
        if(UI::MenuAction("Mark not owned",UI::MenuIcon::Edit,address.has_value()&&!evidence.observed&&evidence.manual!=PO::Manual::NotOwned,
                evidence.observed?"A verified build has selected this pet.":nullptr))save(PO::Manual::NotOwned);
        if(UI::MenuAction("Clear manual status",UI::MenuIcon::Detach,address.has_value()&&evidence.manual!=PO::Manual::Unknown))save(PO::Manual::Unknown);
    };
    auto hover=[&](const PublicCatalog::Pet& pet,const PO::Evidence& evidence){
        if(!ImGui::IsItemHovered())return;
        std::string body=PO::Label(evidence.State());
        if(evidence.observed&&evidence.manual==PO::Manual::Owned)body+=" (also observed)";
        if(active(pet.id))body+=" | Recorded in active tab";
        if(const auto found=membership.find(pet.id);found!=membership.end()){
            for(const auto& m:found->second)body+="\n"+tabName(m.tab)+" - "+membershipText(m);
        }
        if(active(pet.id))body+="\nSummoned pet is not reported.";
        RenderCompanionTooltip(ResolveProfessionChoice(false,pet.id),body);
    };
    AlterEgo::UI::BeginChild("##ranger_pet_catalog",ImVec2(0,0),false);
    if(mode==1){
        const float size=40.f,gap=4.f;
        const float pitch=UI::CatalogGridPitch(size,gap);
        const int cols=UI::CatalogGridColumns(ImGui::GetContentRegionAvail().x,size,gap);
        const int rows=(static_cast<int>(visible.size())+cols-1)/cols;
        UI::CatalogLines(rows,pitch,gap,[&](int r){
            for(int c=0;c<cols;++c){
                const size_t index=static_cast<size_t>(r*cols+c);if(index>=visible.size())break;
                const auto& pet=*visible[index];const auto evidence=PO::Get(ownership,pet.id);
                if(c)ImGui::SameLine(0,gap);
                ImGui::PushID(static_cast<int>(pet.id));
                const auto pos=ImGui::GetCursorScreenPos();const ImVec2 end(pos.x+size,pos.y+size);
                auto* draw=ImGui::GetWindowDrawList();
                const auto choice=ResolveProfessionChoice(false,pet.id);
                const auto hit=UI::CatalogTile("##pet_tile",size,choice.key,choice.icon,selected==pet.id,IM_COL32(40,40,60,200));
                if(hit.clicked)selected=pet.id;
                const auto state=evidence.State();
                const char* marker=state==PO::Status::Owned?"O":state==PO::Status::Observed?"V":state==PO::Status::NotOwned?"N":"?";
                UI::DrawTileBadge(draw,pos,end,marker,UI::TileBadgeCorner::BottomLeft,
                    IM_COL32(240,240,240,255),IM_COL32(20,20,20,220));
                if(active(pet.id))draw->AddCircleFilled(ImVec2(end.x-5,pos.y+5),4,IM_COL32(111,204,122,255));
                hover(pet,evidence);UI::EntityContext("##pet_actions",[&]{actions(pet,evidence);});
                ImGui::PopID();
            }
        });
    }else{
        const float iconSize=30.f;
        UI::CatalogLines(static_cast<int>(visible.size()),UI::CatalogRowHeight(iconSize),0.f,[&](int index){
            const auto& pet=*visible[index];const auto evidence=PO::Get(ownership,pet.id);
            ImGui::PushID(static_cast<int>(pet.id));
            const auto choice=ResolveProfessionChoice(false,pet.id);
            const auto tail=std::string(PO::Label(evidence.State()))+(active(pet.id)?" | Active tab":"");
            const auto hit=UI::CatalogRow(index,selected==pet.id,choice.key,choice.icon,pet.name,"",tail,false,-1,
                [&]{hover(pet,evidence);},iconSize,true);
            if(hit.clicked)selected=pet.id;
            UI::EntityContext("##pet_actions",[&]{actions(pet,evidence);});ImGui::PopID();
        });
    }
    ImGui::EndChild();
}


static void RenderCharacterHeaderActions(const AlterEgo::Character& ch, State& state,float buttonWidth) {
    ImGui::PushID("##character_header_actions");
    // GroupOffset preserves the manually positioned header X across multiple
    // ImGui::Button calls. Without this, only Save stays right-aligned and the
    // following Share button jumps to the left margin.
    ImGui::BeginGroup();
    LibraryView::RenderSaveLiveBuildAction(ch, state, 0, true, buttonWidth);
    ImGui::EndGroup();
    ImGui::PopID();
}


// Character header — avatar + name + meta (no duplicate emblem at right)
void RenderHeader(const Character& ch,State& state){
    const float avatarSize = 46.0f;
    const ImVec2 headerStart = ImGui::GetCursorScreenPos();
    const float startY = ImGui::GetCursorPosY();
    const float availW = ImGui::GetContentRegionAvail().x;
    const float actionWidth = ImMax(ImGui::CalcTextSize("Save").x,ImGui::CalcTextSize("Share").x) +
        2.0f * ImGui::GetStyle().FramePadding.x + 12.0f;
    const bool actionsOnRight = availW >= avatarSize + actionWidth + 205.0f;

    // Avatar (left)
    ImGui::BeginGroup();
    AlterEgo::CharacterDetailView::RenderCharacterAvatar(ch, avatarSize);
    ImGui::EndGroup();
    ImGui::SameLine(0, 10);

    // Use the available space; the left avatar already
    // identifies the profession and makes a second emblem redundant.
    const float middleW = ImMax(1.0f, availW - avatarSize - 18.0f -
        (actionsOnRight ? actionWidth + 10.0f : 0.0f));
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + middleW);
    ImGui::SetCursorPosY(startY + 2.0f);
    LibraryView::RenderProfessionCharacterName(ch.name, ch.profession);
    ImGui::PushID(ch.account_name.c_str());ImGui::PushID(ch.name.c_str());
    AlterEgo::UI::EntityContext("##character_header_actions",[&]{
        RenderCharacterIdentityMenuActions(ch.name,ch.account_name,true);
    });
    ImGui::PopID();ImGui::PopID();

    char meta[160];
    std::string raceUp = ch.race;
    std::string profUp = ch.profession;
    for (auto& c : raceUp) c = (char)toupper((unsigned char)c);
    for (auto& c : profUp) c = (char)toupper((unsigned char)c);
    snprintf(meta, sizeof(meta), "LV %d  -  %s  -  %s",
        ch.level, raceUp.c_str(), profUp.c_str());
    ImGui::TextColored(ImVec4(0.55f, 0.50f, 0.40f, 1.0f), "%s", meta);
    AlterEgo::CharacterRosterView::RenderHeaderMetadata(ch, middleW);
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();

    // Position the three actions at the top-right, as marked
    // in the screenshot. In narrow layouts they fall below
    // the name instead of overlapping or clipping it.
    const float textBottom = ImGui::GetCursorScreenPos().y;
    const float actionX = actionsOnRight
        ? headerStart.x + availW - actionWidth : headerStart.x;
    const float actionY = actionsOnRight
        ? headerStart.y : ImMax(textBottom, headerStart.y + avatarSize) + 4.0f;
    ImGui::SetCursorScreenPos(ImVec2(actionX, actionY));
    RenderCharacterHeaderActions(ch,state, actionsOnRight
        ? actionWidth : ImMin(actionWidth, availW));
    const float actionsBottom = ImGui::GetCursorScreenPos().y;
    ImGui::SetCursorScreenPos(ImVec2(headerStart.x,
        ImMax(ImMax(textBottom, actionsBottom),
              headerStart.y + avatarSize) + 4.0f));
}

}
