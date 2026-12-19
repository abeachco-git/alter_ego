#include <windows.h>
#include "CharacterRefreshPicker.h"
#include "CharacterOrderCore.h"
#include "GW2API.h"
#include "NativeAccounts.h"
#include "LibraryHost.h"
#include "LibraryView.h"
#include "AddonShared.h"
#include "UIControls.h"
#include <algorithm>
#include <cstdio>
#include <map>
#include <optional>
#include <set>

namespace AlterEgo::CharacterRefreshPicker {
using LibraryView::GetProfessionColor;
static bool g_RefreshPopupOpen = false;
static ImVec2 g_RefreshPopupAnchor{};
static std::vector<std::string> g_RefreshNames; // display labels at admission
static std::vector<AlterEgo::CharacterIdentity::Address> g_RefreshAddresses;
static std::vector<bool> g_RefreshSelection;    // parallel checkbox state
ImVec2* Anchor(){return &g_RefreshPopupAnchor;}

// Build the picker from the immutable, already verified roster/binding
// projection. Opening a selection control never initiates HTTP or SQL.
void Open(const std::string& accountFilter,int (*selectedIndex)(const std::vector<Character>&)){
    using namespace AlterEgo;
    g_RefreshNames.clear();g_RefreshAddresses.clear();g_RefreshSelection.clear();
    std::set<CharacterOrder::Key> keys;
    std::map<CharacterOrder::Key,CharacterIdentity::Address> addresses;
    for(const auto& account:NativeAccounts::Linked()){
        if(!account.rosterKnown||!account.permissions.count("characters")||
           (!accountFilter.empty()&&account.id!=accountFilter))continue;
        for(const auto& [name,binding]:account.bindings)if(account.characters.count(name)){
            const CharacterOrder::Key key{account.id,name};
            keys.insert(key);addresses.emplace(key,CharacterIdentity::Address{account.id,name,binding,account.generation});
        }
    }
    const auto chars=GW2API::GetCharacters();
    const int ri=selectedIndex(*chars);
    const auto current=ri>=0?CharacterAddressFor((*chars)[ri]):std::nullopt;
    for(const auto& key:OrderedCharacterKeys(keys)){
        const auto& address=addresses.at(key);
        g_RefreshNames.push_back(key.second);g_RefreshAddresses.push_back(address);
        const bool checked=current&&CharacterIdentity::SameAddress(*current,address);
        g_RefreshSelection.push_back(checked);
    }
    g_RefreshPopupOpen=true;
}

void Render(const CharacterIdentity::Selection& selection,bool rosterFetching,bool& detailsFetched){
// Character refresh selection popup: OpenPopup and BeginPopup share
// the same parent window scope after the content child has ended.
if (g_RefreshPopupOpen) {
    AlterEgo::UI::OpenContainedPopup("Select Characters to Refresh",ImRect(g_RefreshPopupAnchor,g_RefreshPopupAnchor));
    g_RefreshPopupOpen = false;
}
if(ImGui::IsPopupOpen("Select Characters to Refresh")){
    namespace UI=AlterEgo::UI;
    const auto& style=ImGui::GetStyle();
    float width=std::max(ImGui::CalcTextSize("Select characters to refresh:").x,
        UI::ActionPairWidth("Refresh Selected (999)","Cancel"));
    for(const auto& name:g_RefreshNames)
        width=std::max(width,ImGui::CalcTextSize((name+" (unavailable)").c_str()).x+ImGui::GetFrameHeight()+style.ItemSpacing.x);
    UI::SetPickerContentWidth(width,g_RefreshNames.size()>UI::DefaultPickerRows);
}
if (AlterEgo::UI::BeginContainedPopup("Select Characters to Refresh")) {
    ImGui::Text("Select characters to refresh:");
    ImGui::Spacing();
    if(g_RefreshNames.empty()){
        ImGui::TextWrapped("No verified characters are available. Right-click the character list or footer to refresh the character list.");
        if(RenderActionButton("Close"))ImGui::CloseCurrentPopup();
    }else{

    if (RenderActionButton("All")) {
        for (size_t i = 0; i < g_RefreshSelection.size(); i++)
            g_RefreshSelection[i] = true;
    }
    ImGui::SameLine();
    if (RenderActionButton("None")) {
        for (size_t i = 0; i < g_RefreshSelection.size(); i++)
            g_RefreshSelection[i] = false;
    }
    ImGui::SameLine();
    if (RenderActionButton("Lv80")) {
        const auto cachedCharsSnapshot = AlterEgo::GW2API::GetCharacters();
        const auto& cachedChars = *cachedCharsSnapshot;
        for (size_t i = 0; i < g_RefreshNames.size(); i++) {
            g_RefreshSelection[i] = false;
            for (const auto& cc : cachedChars) {
                const auto address=CharacterAddressFor(cc);
                if(address&&AlterEgo::CharacterIdentity::SameAddress(*address,g_RefreshAddresses[i])&&cc.level==80){
                    g_RefreshSelection[i] = true;
                    break;
                }
            }
        }
    }

    ImGui::Separator();

    AlterEgo::UI::BeginChild("##charCheckList", ImVec2(0,AlterEgo::UI::PickerResultsHeight(g_RefreshNames.size(),
        ImGui::GetFrameHeightWithSpacing(),2*AlterEgo::UI::ActionButtonHeight()+2*ImGui::GetStyle().ItemSpacing.y)), true);
    const auto cachedCharsSnapshot = AlterEgo::GW2API::GetCharacters();
    const auto& cachedChars = *cachedCharsSnapshot;
    for (size_t i = 0; i < g_RefreshNames.size(); i++) {
        ImGui::PushID((int)i);
        bool checked = g_RefreshSelection[i];

        const AlterEgo::Character* cached = nullptr;
        for (const auto& cc : cachedChars) {
            const auto address=CharacterAddressFor(cc);
            if(address&&AlterEgo::CharacterIdentity::SameAddress(*address,g_RefreshAddresses[i])){cached=&cc;break;}
        }

        const auto current=AlterEgo::NativeAccounts::ResolveCharacterAddress(g_RefreshAddresses[i].Reference());
        const bool valid=current&&AlterEgo::CharacterIdentity::SameAddress(*current,g_RefreshAddresses[i]);
        if(!valid){checked=false;g_RefreshSelection[i]=false;}
        if(ImGui::Checkbox("##cb",&checked)&&valid)g_RefreshSelection[i]=checked;
        ImGui::SameLine();
        if (cached) {
            ImGui::TextColored(GetProfessionColor(cached->profession), "%s", g_RefreshNames[i].c_str());
            NameOptionContext(g_RefreshNames[i]);
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "Lv%d", cached->level);
        } else {
            ImGui::Text("%s%s",g_RefreshNames[i].c_str(),valid?"":" (unavailable)");
            NameOptionContext(g_RefreshNames[i]);
        }
        ImGui::PopID();
    }
    ImGui::EndChild();

    int selCount = 0;
    for (bool b : g_RefreshSelection) { if (b) selCount++; }

    ImGui::Spacing();
    char btnLabel[64];
    snprintf(btnLabel, sizeof(btnLabel), "Refresh Selected (%d)", selCount);
    const bool busy=AlterEgo::GW2API::GetFetchStatus()==AlterEgo::FetchStatus::InProgress;
    const bool ready=AlterEgo::GW2API::GetAccountStatus()==AlterEgo::AccountStatus::Ready;
    const bool canRefresh=selCount>0&&!busy&&ready&&!rosterFetching;
    const char* why=!ready?"Link or verify an API account in Nexus options.":
        (busy||rosterFetching)?"A character or roster request is already in progress.":"Select at least one verified character.";
    if (AlterEgo::UI::AvailableActionButton(btnLabel,AlterEgo::UI::ButtonRole::Standard,canRefresh,why)) {
        std::vector<AlterEgo::CharacterIdentity::Address> selected;
        for(size_t i=0;i<g_RefreshAddresses.size();++i)if(g_RefreshSelection[i])
            selected.push_back(g_RefreshAddresses[i]);
        std::stable_partition(selected.begin(),selected.end(),[&](const auto& address){
            return selection.Matches(address);
        });
        AlterEgo::GW2API::RequestCharacterRefreshAddresses(selected);
        detailsFetched = false;
        g_RefreshPopupOpen = false;
        ImGui::CloseCurrentPopup();
    }
    if(ImGui::GetContentRegionAvail().x>=AlterEgo::UI::ActionPairWidth(btnLabel,"Cancel"))ImGui::SameLine();
    if (RenderActionButton("Cancel")) {
        g_RefreshPopupOpen = false;
        ImGui::CloseCurrentPopup();
    }
    }

    ImGui::EndPopup();
}

}
}
