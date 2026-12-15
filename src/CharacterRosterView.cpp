#include "CharacterRosterView.h"
#include "CharacterMeasurements.h"
#include "CharacterRosterOrder.h"
#include "CharacterOrderCore.h"
#include "CharacterRosterSearch.h"
#include "CharacterRosterLayout.h"
#include "CharacterCalendar.h"
#include "CharacterCoordination.h"
#include "CharacterActivityRuntime.h"
#include "CharacterDetailView.h"
#include "LibraryView.h"
#include "LibraryHost.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "IconManager.h"
#include "LiveRuntime.h"
#include "SkinSearchCore.h"
#include "GW2API.h"
#include "imgui_internal.h"
#include <cmath>
#include <ctime>
#include <optional>
#include <numeric>
#include <algorithm>
#include <unordered_map>

namespace AlterEgo::CharacterRosterView {
namespace RosterOrder=CharacterRosterOrder;
using namespace LibraryView;
using CharacterActivityRuntime::CharacterLastLogin;
namespace {
CharacterIdentity::Selection dragSelection;
// Shared date arithmetic, independent of elapsed seconds and DST.
static int DaysUntilBirthday(const std::string& created){
    namespace C=AlterEgo::CharacterCalendar;return C::Evaluate(C::Parse(created),C::LocalToday()).until;
}
static int CharacterAgeYears(const std::string& created){
    namespace C=AlterEgo::CharacterCalendar;return C::Evaluate(C::Parse(created),C::LocalToday()).years;
}

// Crafting discipline icon helpers (wiki tango icons, stable IDs 9100001+)
static uint32_t GetCraftingIconId(const std::string& disc) {
    static const std::unordered_map<std::string, uint32_t> ids = {
        {"Armorsmith", 9100001}, {"Artificer", 9100002}, {"Chef", 9100003},
        {"Huntsman", 9100004}, {"Jeweler", 9100005}, {"Leatherworker", 9100006},
        {"Scribe", 9100007}, {"Tailor", 9100008}, {"Weaponsmith", 9100009}
    };
    auto it = ids.find(disc);
    return it != ids.end() ? it->second : 0;
}

static const char* GetCraftingIconUrl(const std::string& disc) {
    static const std::unordered_map<std::string, std::string> urls = {
        {"Armorsmith",    "https://wiki.guildwars2.com/images/3/32/Armorsmith_tango_icon_20px.png"},
        {"Artificer",     "https://wiki.guildwars2.com/images/b/b7/Artificer_tango_icon_20px.png"},
        {"Chef",          "https://wiki.guildwars2.com/images/8/8f/Chef_tango_icon_20px.png"},
        {"Huntsman",      "https://wiki.guildwars2.com/images/f/f3/Huntsman_tango_icon_20px.png"},
        {"Jeweler",       "https://wiki.guildwars2.com/images/f/f2/Jeweler_tango_icon_20px.png"},
        {"Leatherworker", "https://wiki.guildwars2.com/images/e/e5/Leatherworker_tango_icon_20px.png"},
        {"Scribe",        "https://wiki.guildwars2.com/images/0/0b/Scribe_tango_icon_20px.png"},
        {"Tailor",        "https://wiki.guildwars2.com/images/4/4d/Tailor_tango_icon_20px.png"},
        {"Weaponsmith",   "https://wiki.guildwars2.com/images/4/46/Weaponsmith_tango_icon_20px.png"}
    };
    auto it = urls.find(disc);
    return it != urls.end() ? it->second.c_str() : nullptr;
}

// Truncate a string with "..." so its rendered width fits maxW.
static std::string TruncateToWidth(const std::string& s, float maxW) {
    if (ImGui::CalcTextSize(s.c_str()).x <= maxW) return s;
    const char* ell = "..."; // …
    float ellW = ImGui::CalcTextSize(ell).x;
    int lo = 0, hi = (int)s.size();
    while (lo < hi) {
        int mid = (lo + hi + 1) / 2;
        if (ImGui::CalcTextSize(s.substr(0, mid).c_str()).x + ellW <= maxW) lo = mid;
        else hi = mid - 1;
    }
    return s.substr(0, lo) + ell;
}


// Search only positively identified cached active specialization metadata.
static bool MatchesCharacterRoster(const AlterEgo::Character& ch,const std::vector<std::string>& words,int (*activeBuildIndex)(const Character&)){
    if(words.empty())return true;
    std::string elite;
    const int index=activeBuildIndex(ch);
    if(index>=0){
        const auto& build=ch.build_tabs[index];
        if(build.is_active||(ch.active_build_tab>0&&build.tab==ch.active_build_tab)){
            for(const auto& line:build.specializations){
                if(!line.spec_id)continue;
                const auto spec=AlterEgo::GW2API::GetSpecInfo(line.spec_id);
                if(spec&&spec->elite&&spec->profession==ch.profession&&!spec->name.empty()){
                    elite=spec->name;break;
                }
            }
        }
    }
    return AlterEgo::CharacterRosterSearch::Matches(words,ch.name,ch.profession,ch.race,elite,ch.crafting);
}
}
// Character-wide actions live in the header, not in either detail tab.
// Keep character metadata in the identity column beside the avatar, rather than
// orphaned beneath the Save / Share / Fashion action column. Wrap complete
// icon/value pairs to another line when the identity column gets narrow.
void RenderHeaderMetadata(const AlterEgo::Character& ch, float width) {
    const int birthdayDays = DaysUntilBirthday(ch.created);
    const int age = CharacterAgeYears(ch.created);
    if (birthdayDays == 0 && age >= 0) {
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.0f, 1.0f),
            "Happy Birthday! Turning %d today!", age);
        return;
    }

    const ImVec4 dim(0.50f, 0.47f, 0.40f, 1.0f);
    const ImVec4 separatorColor(0.40f, 0.37f, 0.30f, 1.0f);
    const float iconSize = ImGui::GetTextLineHeight();
    const float rowHeight = ImGui::GetTextLineHeightWithSpacing() + 2.0f;
    const float left = ImGui::GetCursorScreenPos().x;
    const float top = ImGui::GetCursorScreenPos().y;
    const float right = left + ImMax(1.0f, width);
    const float itemGap = 8.0f;
    const float separatorWidth = ImGui::CalcTextSize("-").x + 12.0f;
    float nextX = left;
    float rowY = top;
    ImGui::BeginGroup();

    auto drawPair = [&](uint32_t iconId, const char* url, const char* tooltip,
                        const std::string& value, bool separate) {
        Texture_t* tex = AlterEgo::IconManager::GetOrRequestIcon(iconId,url?url:"");
        const float imageWidth = tex && tex->Resource ? iconSize :
            ImGui::CalcTextSize(tooltip).x;
        const float pairWidth = imageWidth + 4.0f +
            ImGui::CalcTextSize(value.c_str()).x;
        bool hasPrevious = nextX > left + 0.5f;
        float leading = hasPrevious && separate ? separatorWidth : 0.0f;
        if (hasPrevious && nextX + leading + pairWidth > right) {
            nextX = left;
            rowY += rowHeight;
            hasPrevious = false;
            leading = 0.0f;
        }
        ImGui::SetCursorScreenPos(ImVec2(nextX, rowY));
        ImGui::BeginGroup();
        if (hasPrevious && separate) {
            ImGui::TextColored(separatorColor, "-");
            ImGui::SameLine(0.0f, 6.0f);
        }
        if (tex && tex->Resource) {
            ImGui::Image(tex->Resource, ImVec2(iconSize, iconSize));
        } else {
            ImGui::TextColored(dim, "%s", tooltip);
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tooltip);
        ImGui::SameLine(0.0f, 4.0f);
        ImGui::TextColored(dim, "%s", value.c_str());
        ImGui::EndGroup();
        nextX = ImGui::GetItemRectMax().x + itemGap;
    };

    if (age >= 0) {
        drawPair(43766,
            "https://render.guildwars2.com/file/1932B731E2F70F2F1E3D453A4B7C26B24CF647C0/603246.png",
            "Age", std::to_string(age) + "y", true);
    }
    if (birthdayDays > 0) {
        drawPair(98501,
            "https://render.guildwars2.com/file/5C759EC1C95F3BE53C167A7D9F0D27BF3AE56277/625611.png",
            "Birthday", std::to_string(birthdayDays) + "d away", true);
    }
    const auto login = CharacterLastLogin(ch);
    if (login > 0) {
        const int elapsed = (int)difftime(std::time(nullptr), (time_t)login);
        const std::string ago = elapsed < 60 ? "Just now" :
            elapsed < 3600 ? std::to_string(elapsed / 60) + "m ago" :
            elapsed < 86400 ? std::to_string(elapsed / 3600) + "h ago" :
            std::to_string(elapsed / 86400) + "d ago";
        drawPair(68326,
            "https://render.guildwars2.com/file/01E7C8B0EB04F6E0CB25AA0403C96E0355B63A39/924581.png",
            "Last login", ago, true);
    }
    for (size_t i = 0; i < ch.crafting.size(); ++i) {
        const auto& craft = ch.crafting[i];
        const int level = i < ch.crafting_levels.size() ? ch.crafting_levels[i] : -1;
        drawPair(GetCraftingIconId(craft), GetCraftingIconUrl(craft),
                 craft.c_str(), CharacterMeasurements::RatingText(level), i == 0);
    }
    ImGui::EndGroup();
}


void Render(const std::shared_ptr<const std::vector<Character>>& charactersSnapshot,float width,
    char (&search)[128],const CharacterIdentity::Selection& selection,
    const std::string& accountFilter,const std::string& currentName,const std::string& memoryAccount,
    uint32_t liveSpecialization,const Appearance& appearance,const Actions& actions){
    const auto& characters=*charactersSnapshot;
    AlterEgo::UI::BeginAnchoredListPane("CharList", ImVec2(width, 0));

    // Character search bar
    {
        AlterEgo::UI::SearchField("characters", "Search characters...", search);
    }

    AlterEgo::UI::BeginAnchoredListResults();
    // Collect item rects for insertion-line drag-and-drop
    struct CharItemRect { float yMin, yMax; int di; std::string acctName; };
    std::vector<CharItemRect> itemRects;
    itemRects.reserve(RosterOrder::DisplayOrder().size());

    // Cache which character is currently being fetched
    std::string fetchingCharName = AlterEgo::GW2API::GetCurrentFetchCharName();

    // Prepare lowercase search string
    const auto charSearchWords=AlterEgo::Search::Words(search);

    static AlterEgo::CharacterRosterSearch::PreparedMatches<AlterEgo::Character> rosterMatches;
    rosterMatches.Update(charactersSnapshot,AlterEgo::GW2API::GetSpecializationNameRevision(),
        charSearchWords,[&](const Character& ch,const std::vector<std::string>& words){
            return MatchesCharacterRoster(ch,words,actions.activeBuildIndex);
        });
    // Build account display name lookup for headers
    bool showAcctHeaders = AlterEgo::GW2API::IsMultiAccount();
    std::unordered_map<std::string, std::string> acctDisplayNames;
    if (showAcctHeaders) {
        for (const auto& acct : AlterEgo::GW2API::GetAccounts(false))
            acctDisplayNames[acct.name] = acct.display_name;
    }
    std::string lastAcctHeader;
    bool seenKnownLogin=false,shownUnknownLogin=false;

    for (int di = 0; di < (int)RosterOrder::DisplayOrder().size(); di++) {
        int realIdx = RosterOrder::DisplayOrder()[di];
        if (realIdx < 0 || realIdx >= (int)characters.size()) continue;
        const auto& ch = characters[realIdx];

        // Apply account filter
        if (!accountFilter.empty() && ch.account_name != accountFilter)
            continue;

        // Apply search filter
        if(!rosterMatches.Matches(static_cast<size_t>(realIdx)))continue;

        // Account group header
        if (showAcctHeaders && ch.account_name != lastAcctHeader) {
            lastAcctHeader = ch.account_name;
            seenKnownLogin=false;shownUnknownLogin=false;
            auto it = acctDisplayNames.find(ch.account_name);
            const char* label = it != acctDisplayNames.end() ? it->second.c_str() : ch.account_name.c_str();
            if (di > 0) ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.5f, 1.0f), "%s", label);
            ImGui::Separator();
        }

        const auto lastLogin=CharacterLastLogin(ch);
        if(RosterOrder::Mode()==CharacterOrder::LastLogin){
            if(lastLogin>0)seenKnownLogin=true;
            else if(seenKnownLogin&&!shownUnknownLogin){
                ImGui::Spacing();ImGui::Separator();ImGui::TextDisabled("No recorded login");
                shownUnknownLogin=true;
            }
        }
        const auto rowIdentity=ch.account_name+"\x1f"+ch.name;
        ImGui::PushID(rowIdentity.c_str());

        bool selected=MatchesSelection(selection,ch);
        bool isLoggedIn = (!currentName.empty() && ch.name == currentName);
        ImVec4 profColor = GetProfessionColor(ch.profession);

        // Count extra lines for dynamic row height
        int extraLines = 0;
        namespace Calendar = AlterEgo::CharacterCalendar;
        const auto displayAge = !appearance.compact && appearance.age
            ? Calendar::Evaluate(Calendar::Parse(ch.created), Calendar::LocalToday()) : Calendar::Milestone{};
        const bool showCrafting = !appearance.compact && appearance.crafting && !ch.crafting.empty();
        if (!appearance.compact) {
            if (showCrafting) extraLines++;
            if (displayAge.days >= 0) extraLines++;
            if (appearance.playtime && ch.age >= 0) extraLines++;
            if (appearance.lastLogin && lastLogin>0) extraLines++;
            if (appearance.birthdayMode != 2) {
                int bdays = DaysUntilBirthday(ch.created);
                bool showBday = (appearance.birthdayMode == 0 && bdays >= 0) ||
                                (appearance.birthdayMode == 1 && bdays >= 0 && bdays <= 7);
                if (showBday) extraLines++;
            }
        }
        const float textHeight = ImGui::GetTextLineHeight();
        const float lineH = ImGui::GetTextLineHeightWithSpacing();
        // Show mismatch even when no library build happens to match.
        const bool recognizeActive=!memoryAccount.empty()&&ch.account_name==memoryAccount&&ch.name==currentName;
        const auto activeMatch = recognizeActive ? std::optional<MatchPresentation>{actions.match(ch)} : std::nullopt;
        const bool specMismatch = recognizeActive && actions.specMismatch(ch);
        const int detailLines = extraLines + (specMismatch ? 1 : 0) +
            (activeMatch && activeMatch->show ? 1 + static_cast<int>(activeMatch->warnings.size()) : 0);
        // Use the same wrap width for measurement and drawing; reserve the
        // overlay's left/right insets before submitting the native selectable.
        const float matchWrapWidth=std::max(1.f,ImGui::GetContentRegionAvail().x-14.f);
        float wrappedExtra=0.f;
        if(activeMatch&&activeMatch->show){
            const auto measure=[&](const std::string& label){
                wrappedExtra+=std::max(0.f,ImGui::CalcTextSize(label.c_str(),nullptr,false,matchWrapWidth).y-textHeight);
            };
            measure(activeMatch->Label());
            for(const auto& warning:activeMatch->warnings)measure(warning);
        }
        const auto rosterLayout = AlterEgo::UI::MeasureCharacterRoster(
            appearance.compact, textHeight, lineH, detailLines, showCrafting,wrappedExtra);
        const float rowHeight = rosterLayout.rowHeight;

        // Profession-tinted selection highlight
        ImVec4 selCol(profColor.x * 0.35f, profColor.y * 0.35f, profColor.z * 0.35f, 0.65f);
        ImVec4 hovCol(profColor.x * 0.25f, profColor.y * 0.25f, profColor.z * 0.25f, 0.50f);
        ImVec4 actCol(profColor.x * 0.40f, profColor.y * 0.40f, profColor.z * 0.40f, 0.75f);
        ImGui::PushStyleColor(ImGuiCol_Header, selCol);
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, hovCol);
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, actCol);

        // Character entry
        if (ImGui::Selectable("##char", selected, 0, ImVec2(0, rowHeight))) {
            actions.select(di);
            // Refresh portrait detection for this character
            AlterEgo::CharacterDetailView::InvalidatePortrait(ch.name);
        }

        // Context actions resolve against the right-clicked character, not
        // the character whose details happen to be selected.
        const bool characterHovered=ImGui::IsItemHovered();
        if (ImGui::BeginPopupContextItem("##character_actions")) {
            using namespace AlterEgo::UI;
            const auto* loadout=actions.contextLoadout(ch);
            const auto characterHeading=MenuObjectHeading("Character",ch.name);
            {
                MenuSection characterSection("character",loadout?characterHeading.c_str():nullptr);
                RenderCharacterIdentityMenuActions(ch.name,ch.account_name);
                const auto browsing=Live::RuntimeHost::DisplayConfiguration(ch,GW2API::GetCharacterDataRevision());
                const int activeBuild=Live::RuntimeHost::BrowsingBuildIndex(ch,-1,browsing);
                const auto* build=Live::RuntimeHost::BrowsingBuildSource(ch,activeBuild,browsing);
                const int activeEquip=ComparisonSelection::EquipmentTab(0,ActiveEquipmentTab(ch),browsing.ObservedEquipmentTab(ch));
                const auto refreshAddress=CharacterAddressFor(ch);
                const bool refreshBusy=AlterEgo::GW2API::GetFetchStatus()==AlterEgo::FetchStatus::InProgress;
                const bool refreshReady=AlterEgo::GW2API::GetAccountStatus()==AlterEgo::AccountStatus::Ready;
                if(AlterEgo::UI::MenuAction("Refresh Character",AlterEgo::UI::MenuIcon::Regenerate,
                    refreshReady&&!refreshBusy&&bool(refreshAddress),
                    !refreshReady?"Link or verify an API account in Nexus options.":
                    refreshBusy?"A character or roster request is already in progress.":"Character identity is not verified.",
                    "Retrieve the latest details, builds, equipment and crafting data for this character.")){
                    AlterEgo::GW2API::RequestCharacterRefreshAddresses({*refreshAddress});
                    if(MatchesSelection(selection,ch))actions.invalidateDetails();
                }
                if(MenuAction("Save to Library...",MenuIcon::Save,build||browsing.EquipmentFor(ch,activeEquip)||CaptureSource::HasRetrievedEquipmentBody(ch,activeEquip),
                    "No recorded build or equipment available."))
                    OpenSaveLiveBuildDialog(ch,build?*build:AlterEgo::BuildTemplate{},
                        activeEquip,build?-1:AlterEgo::CharacterDetailView::SaveEntireEquipmentSet);
                if(BeginActionMenu("Share",MenuIcon::Share,build!=nullptr,"No recorded build available.")){
                    static AlterEgo::SavedBuild contextSnapshot;
                    static std::optional<AlterEgo::Character> contextSource;
                    static int contextBuild=-1,contextEquip=0;
                    static std::string contextEquipmentFailure;
                    if(ImGui::IsWindowAppearing()||!contextSource||
                        contextSource->account_name!=ch.account_name||contextSource->name!=ch.name||
                        contextBuild!=activeBuild||contextEquip!=activeEquip){
                        contextSnapshot=MakeLiveShareSnapshot(ch,activeBuild,activeEquip,&contextEquipmentFailure);
                        contextSource=ch;contextBuild=activeBuild;contextEquip=activeEquip;
                    }
                    RenderLiveShareMenuItems(contextSnapshot,&*contextSource,contextBuild,contextEquipmentFailure);
                    ImGui::EndMenu();
                }
            }
            if(loadout){
                const auto heading=MenuObjectHeading("Loadout",loadout->name);
                MenuSection loadoutSection("loadout",heading.c_str(),true);
                SavedLoadoutSelectorActions(*loadout,&ch,false);
            }
            ImGui::EndPopup();
        }

        if (characterHovered && !ImGui::IsPopupOpen("##character_actions")) {
            // The sampled roster includes inactive same-account characters.
            const std::string location=AlterEgo::Live::RuntimeHost::CharacterLocation(ch.account_name,ch.name);
            if (!location.empty()) AlterEgo::UI::Hint(("Location: "+location).c_str());
        }

        // Draw profession-colored left accent bar (non-compact only)
        if (!appearance.compact) {
            ImVec2 rMin = ImGui::GetItemRectMin();
            ImVec2 rMax = ImGui::GetItemRectMax();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            float barW = 3.0f;
            ImU32 barCol = ImGui::ColorConvertFloat4ToU32(
                ImVec4(profColor.x, profColor.y, profColor.z,
                       selected ? 1.0f : (ImGui::IsItemHovered() ? 0.7f : 0.35f)));
            dl->AddRectFilled(
                ImVec2(rMin.x, rMin.y + 1), ImVec2(rMin.x + barW, rMax.y - 1),
                barCol, 1.0f);
            // Subtle glow on selected items
            if (selected) {
                ImU32 glowCol = ImGui::ColorConvertFloat4ToU32(
                    ImVec4(profColor.x, profColor.y, profColor.z, 0.08f));
                dl->AddRectFilledMultiColor(
                    ImVec2(rMin.x + barW, rMin.y),
                    ImVec2(rMin.x + barW + 30.0f, rMax.y),
                    glowCol, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), glowCol);
            }
        }

        // Record item rect for insertion line calculation
        ImVec2 rMin = ImGui::GetItemRectMin();
        ImVec2 rMax = ImGui::GetItemRectMax();

        itemRects.push_back({ rMin.y, rMax.y, di, ch.account_name });

        // Drag source for Custom sort mode
        if (RosterOrder::Mode() == CharacterOrder::Custom) {
            if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
                dragSelection=SelectCharacterIdentity(ch);
                ImGui::SetDragDropPayload("CHAR_REORDER",rowIdentity.c_str(),rowIdentity.size()+1);
                RenderProfessionCharacterName(ch.name, ch.profession);
                ImGui::EndDragDropSource();
            }
        }

        // Draw character details on top of the selectable, with an
        // inset that keeps the profession icon clear of the accent.
        // SetCursorScreenPos jumps back to the top of the card,
        // so save the original layout position for the next row.
        const ImVec2 nextCharacterPos = ImGui::GetCursorScreenPos();
        const float contentX = rMin.x + 8.0f;
        const float headerTop = rosterLayout.HeaderTop(rMin.y, rMax.y);
        const float headerCenter = rosterLayout.HeaderCenter(headerTop);
        const float textTop = rosterLayout.TextTop(headerTop);
        ImGui::SetCursorScreenPos(ImVec2(contentX, headerTop));
        ImGui::BeginGroup();
        // Roster retains its taller header geometry and level/activity actions.
        // The same embedded profession icon owner serves the compact table/picker rows.
        const float nameX=contentX+DrawProfessionCharacterIcon(ImGui::GetWindowDrawList(),
            ImVec2(contentX,headerTop),rosterLayout.headerHeight,ch.profession,appearance.compact,
            AlterEgo::UI::CharacterRosterLayout::ProfessionIconSize,0.f,4.f);
        ImGui::SetCursorScreenPos(ImVec2(nameX, textTop));
        // First line: name + level + green dot
        RenderProfessionCharacterName(ch.name, ch.profession);
        ImGui::SameLine();
        ImGui::TextColored(selected ? ImVec4(0.75f, 0.75f, 0.75f, 1.0f) : ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "Lv%d", ch.level);
        if (isLoggedIn) {
            ImGui::SameLine();
            const float dotY = headerCenter;
            float dotX = ImGui::GetCursorScreenPos().x;
            AlterEgo::UI::ActiveIndicator(ImGui::GetWindowDrawList(),
                ImVec2(dotX + AlterEgo::UI::ActiveRadius, dotY));
            ImGui::Dummy(ImVec2(8, 0));
        }
        // Spinning refresh icon for the character currently being fetched
        if (!fetchingCharName.empty() && ch.name == fetchingCharName) {
            ImGui::SameLine();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            float iconR = 5.0f;
            ImVec2 scrPos = ImGui::GetCursorScreenPos();
            float cx = scrPos.x + iconR + 1.0f;
            const float cy = headerCenter;
            float angle = (float)ImGui::GetTime() * 3.0f; // spin speed
            ImU32 col = IM_COL32(255, 220, 60, 220);
            // Draw two arcs with arrowheads
            for (int arc = 0; arc < 2; arc++) {
                float arcStart = angle + arc * 3.14159f;
                int segments = 8;
                float arcSpan = 2.4f; // ~137 degrees per arc
                for (int s = 0; s < segments; s++) {
                    float a0 = arcStart + (arcSpan * s / segments);
                    float a1 = arcStart + (arcSpan * (s + 1) / segments);
                    dl->AddLine(
                        ImVec2(cx + cosf(a0) * iconR, cy + sinf(a0) * iconR),
                        ImVec2(cx + cosf(a1) * iconR, cy + sinf(a1) * iconR),
                        col, 1.5f);
                }
                // Arrowhead at end of arc
                float aEnd = arcStart + arcSpan;
                float tx = cosf(aEnd); // tangent direction (perpendicular to radius)
                float ty = sinf(aEnd);
                ImVec2 tip(cx + tx * iconR, cy + ty * iconR);
                // Arrow points along the arc direction (tangent)
                float tanX = -ty; // tangent = perpendicular to radial
                float tanY = tx;
                float arrSz = 3.0f;
                // Two sides of the arrowhead
                ImVec2 p1(tip.x - tanX * arrSz + tx * arrSz * 0.5f,
                          tip.y - tanY * arrSz + ty * arrSz * 0.5f);
                ImVec2 p2(tip.x - tanX * arrSz - tx * arrSz * 0.5f,
                          tip.y - tanY * arrSz - ty * arrSz * 0.5f);
                dl->AddTriangleFilled(tip, p1, p2, col);
            }
            ImGui::Dummy(ImVec2(iconR * 2.0f + 2.0f, 0));
        }
        if (detailLines > 0)
            ImGui::SetCursorScreenPos(ImVec2(contentX, headerTop + rosterLayout.headerHeight + ImGui::GetStyle().ItemSpacing.y));
        if (recognizeActive) {
            if (specMismatch) {
                ImGui::TextColored(ImVec4(1.0f, 0.80f, 0.34f, 1.0f),
                    "Live spec differs - refresh");
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("MumbleLink reports %s, cached active build reports %s.",
                        actions.specName(liveSpecialization),
                        actions.specName(ch.build_tabs[actions.activeBuildIndex(ch)].specializations[2].spec_id));
            }
            if(activeMatch){
                const auto& match=*activeMatch;
                if(match.show){
                    const auto color=match.Matches()?ImVec4(.55f,.88f,.58f,1.f):
                        match.id.empty()?ImVec4(.65f,.65f,.65f,1.f):
                        AlterEgo::UI::WarningText;
                    const auto draw=[&](const std::string& label,ImVec4 tint){
                        ImGui::SetCursorScreenPos(ImVec2(contentX,ImGui::GetCursorScreenPos().y));
                        ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+matchWrapWidth);
                        ImGui::TextColored(tint,"%s",label.c_str());
                        ImGui::PopTextWrapPos();
                        if(ImGui::IsItemHovered())AlterEgo::UI::DetailTooltip("Configuration health",match.tooltip.c_str());
                    };
                    draw(match.Label(),color);
                    for(const auto& warning:match.warnings)draw(warning,color);
                }
            }
        }
        // Extra lines (each on its own line with prefix)
        if (!appearance.compact) {
            ImGui::Indent(6.0f);
            ImVec4 dimCol = selected ? ImVec4(0.8f, 0.8f, 0.8f, 1.0f) : ImVec4(0.55f, 0.55f, 0.55f, 1.0f);
            ImVec4 labelCol = selected ? ImVec4(0.7f, 0.7f, 0.7f, 1.0f) : ImVec4(0.45f, 0.45f, 0.45f, 1.0f);

            // 1. Crafting icons (no prefix, inactive dimmed)
            if (showCrafting) {
                const float craftIconSz = AlterEgo::UI::CharacterRosterLayout::CraftingIconSize;
                for (size_t ci = 0; ci < ch.crafting.size(); ci++) {
                    if (ci > 0) ImGui::SameLine(0, 2);
                    const std::string& disc = ch.crafting[ci];
                    bool isActive = (ci < ch.crafting_active.size()) ? ch.crafting_active[ci] : true;
                    float iconAlpha = isActive ? 1.0f : 0.35f;
                    uint32_t cIconId = GetCraftingIconId(disc);
                    const char* cIconUrl = GetCraftingIconUrl(disc);
                    bool rendered = false;
                    if (cIconId && cIconUrl) {
                        auto* tex = AlterEgo::IconManager::GetOrRequestIcon(cIconId,cIconUrl);
                        if (tex && tex->Resource) {
                            ImGui::Image(tex->Resource, ImVec2(craftIconSz, craftIconSz),
                                ImVec2(0, 0), ImVec2(1, 1),
                                ImVec4(1, 1, 1, iconAlpha));
                            rendered = true;
                        }
                    }
                    if (!rendered) ImGui::Dummy(ImVec2(craftIconSz, craftIconSz));
                    if (ImGui::IsItemHovered()) {
                        ImGui::BeginTooltip();
                        int lvl = (ci < ch.crafting_levels.size()) ? ch.crafting_levels[ci] : -1;
                        ImGui::Text("%s %s%s", disc.c_str(), CharacterMeasurements::RatingText(lvl).c_str(),
                            isActive ? "" : " (inactive)");
                        ImGui::EndTooltip();
                    }
                }
            }

            // 2. Age: shared calendar projection
            if(appearance.age){
                const auto& age=displayAge;
                if(age.days>=0){
                    ImGui::TextColored(labelCol,"Age:");ImGui::SameLine();
                    if(age.years>0)ImGui::TextColored(dimCol,"%dy %dd",age.years,age.remainder);
                    else ImGui::TextColored(dimCol,"%dd",age.days);
                }
            }

            // 3. Next Birthday: (right after Age)
            if (appearance.birthdayMode != 2) {
                int bdays = DaysUntilBirthday(ch.created);
                bool showBday = (appearance.birthdayMode == 0 && bdays >= 0) ||
                                (appearance.birthdayMode == 1 && bdays >= 0 && bdays <= 7);
                if (showBday) {
                    ImGui::TextColored(labelCol, "Next Birthday:");
                    ImGui::SameLine();
                    if (bdays == 0)
                        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.0f, 1.0f), "Today!");
                    else
                        ImGui::TextColored(ImVec4(0.8f, 0.7f, 0.3f, 1.0f), "%dd", bdays);
                }
            }

            // 4. Playtime:
            if (appearance.playtime && ch.age >= 0) {
                int hours = ch.age / 3600;
                ImGui::TextColored(labelCol, "Playtime:");
                ImGui::SameLine();
                if (hours >= 24)
                    ImGui::TextColored(dimCol, "%dd %dh", hours / 24, hours % 24);
                else
                    ImGui::TextColored(dimCol, "%dh", hours);
            }

            // 5. Last Login (from the shared gameplay activity history):
            if (appearance.lastLogin) {
                if (lastLogin>0) {
                    time_t now_t = std::time(nullptr);
                    int elapsed = (int)difftime(now_t, (time_t)lastLogin);
                    std::string ago;
                    if (elapsed < 60) ago = "Just Now";
                    else if (elapsed < 3600) ago = std::to_string(elapsed / 60) + "m ago";
                    else if (elapsed < 86400) ago = std::to_string(elapsed / 3600) + "h ago";
                    else ago = std::to_string(elapsed / 86400) + "d ago";
                    ImGui::TextColored(labelCol, "Last Login:");
                    ImGui::SameLine();
                    ImGui::TextColored(dimCol, "%s", ago.c_str());
                }
            }
            ImGui::Unindent(6.0f);
        }
        ImGui::EndGroup();
        // Keep the next character below BOTH the selectable and
        // the overlay content. Without restoring this position,
        // short overlays cause later entries to overlap vertically.
        const float overlayNextY = ImGui::GetCursorScreenPos().y;
        ImGui::SetCursorScreenPos(ImVec2(nextCharacterPos.x,
            ImMax(nextCharacterPos.y, overlayNextY)));

        ImGui::PopStyleColor(3);

        ImGui::PopID();
    }

    // Custom sort: draw insertion line and handle drop
    int dragIndex=-1;
    if(ResolveSelection(dragSelection))for(int di=0;di<(int)RosterOrder::DisplayOrder().size();++di)
        if(MatchesSelection(dragSelection,characters[RosterOrder::DisplayOrder()[di]])){dragIndex=di;break;}
    if(RosterOrder::Mode()==CharacterOrder::Custom&&dragIndex>=0&&ImGui::GetDragDropPayload()!=nullptr&&
        ImGui::GetDragDropPayload()->IsDataType("CHAR_REORDER")){
        const std::string& srcAcct=dragSelection.ref.account;

        // Find the range of itemRects indices belonging to the same account
        int acctFirst = -1, acctLast = -1;
        for (int i = 0; i < (int)itemRects.size(); i++) {
            if (itemRects[i].acctName == srcAcct) {
                if (acctFirst < 0) acctFirst = i;
                acctLast = i;
            }
        }

        float mouseY = ImGui::GetMousePos().y;
        int insertIdx = -1;
        float bestLineY = 0;

        if (acctFirst >= 0) {
            // Clamp insertion to within the account group
            insertIdx = acctLast + 1; // default: end of account group
            for (int i = acctFirst; i <= acctLast; i++) {
                float midY = (itemRects[i].yMin + itemRects[i].yMax) * 0.5f;
                if (mouseY < midY) {
                    insertIdx = i;
                    bestLineY = itemRects[i].yMin;
                    break;
                }
            }
            if (insertIdx == acctLast + 1)
                bestLineY = itemRects[acctLast].yMax;
        }

        // Draw insertion line
        if (insertIdx >= 0) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            float xMin = ImGui::GetWindowPos().x + 2;
            float xMax = xMin + ImGui::GetWindowContentRegionMax().x - 4;
            dl->AddLine(ImVec2(xMin, bestLineY), ImVec2(xMax, bestLineY),
                IM_COL32(100, 180, 255, 220), 2.0f);
        }

        // Handle drop
        if (ImGui::IsMouseReleased(0)) {
            if (insertIdx >= 0) {
                // Map itemRects indices back to display-order indices
                int srcDi=dragIndex;
                int dstDi = (insertIdx < (int)itemRects.size()) ? itemRects[insertIdx].di
                    : (itemRects[acctLast].di + 1);

                RosterOrder::MoveCustom(srcDi,dstDi,srcAcct,charactersSnapshot);
            }
            dragSelection={};
        }
    } else if (ImGui::IsMouseReleased(0)) {
        dragSelection={};
    }

    actions.blankContext();
    ImGui::EndChild(); // results
    ImGui::EndChild(); // anchored pane


}
void RenderPending(const std::vector<std::string>& pendingNames,float& width,char (&search)[128],
    const std::string& accountFilter,void (*blankContext)(),bool (*saveSettings)()){
    // Empty state: no cached character data yet (new user)
    // Use same width as normal character list panel
    const AlterEgo::UI::SplitPanel split(width,200.f);

    AlterEgo::UI::BeginAnchoredListPane("CharList", ImVec2(split.left, 0));
    AlterEgo::UI::SearchField("characters", "Search characters...", search);
    const auto charSearchWords=AlterEgo::Search::Words(search);
    AlterEgo::UI::BeginAnchoredListResults();

    // Show pending character names grouped by account
    if (!pendingNames.empty() && AlterEgo::GW2API::IsMultiAccount()) {
        ImGui::Separator();
        const auto& accounts = AlterEgo::GW2API::GetAccounts(false);
        // Sort so current account appears first
        const std::string& currentAcct = AlterEgo::GW2API::GetCurrentAccountName();
        std::vector<int> acctOrder(accounts.size());
        std::iota(acctOrder.begin(), acctOrder.end(), 0);
        std::stable_partition(acctOrder.begin(), acctOrder.end(),
            [&](int i) { return accounts[i].name == currentAcct; });
        for (int ai : acctOrder) {
            const auto& acct = accounts[ai];
            if (!accountFilter.empty() && acct.name != accountFilter)
                continue;
            // Collect chars for this account
            bool hasChars = false;
            for (size_t i = 0; i < pendingNames.size(); i++) {
                if (AlterEgo::GW2API::GetAccountForCharacter(pendingNames[i]) == acct.name &&
                    AlterEgo::CharacterRosterSearch::Matches(charSearchWords,pendingNames[i])) {
                    if (!hasChars) {
                        hasChars = true;
                        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.5f, 1.0f), "%s", acct.display_name.c_str());
                    }
                    ImGui::PushID((int)i);
                    ImGui::Selectable(pendingNames[i].c_str(), false, 0, ImVec2(0, ImMax(20.0f, ImGui::GetTextLineHeight())));
                    ImGui::PopID();
                }
            }
        }
    } else if (!pendingNames.empty()) {
        for (size_t i = 0; i < pendingNames.size(); i++) {
            if(!AlterEgo::CharacterRosterSearch::Matches(charSearchWords,pendingNames[i]))continue;
            ImGui::PushID((int)i);
            ImGui::Selectable(pendingNames[i].c_str(), false, 0, ImVec2(0, ImMax(20.0f, ImGui::GetTextLineHeight())));
            ImGui::PopID();
        }
    }

    blankContext();
    ImGui::EndChild(); // results
    ImGui::EndChild(); // anchored pane

    // Detail panel placeholder (right side)
    if(split.Divider("##charlist_empty_splitter",width))saveSettings();
    AlterEgo::UI::BeginChild("CharDetailEmpty", ImVec2(0, 0), true);
    if (!pendingNames.empty()) {
        ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f),
            "Click ... to select characters to refresh.");
    } else {
        ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f),
            "Waiting for character list...");
    }
    ImGui::EndChild();
}

}
