#include "AccountSettings.h"
#include "InventorySource.h"
#include "AddonShared.h"
#include "UIControls.h"
#include <windows.h>
#include <shellapi.h>
#include <cstdio>

namespace AlterEgo::NativeAccounts::AccountSettings {
using InventorySource::Display;
namespace {
bool EnabledAction(const char* label,bool enabled,UI::ButtonRole role=UI::ButtonRole::Standard){
    return UI::AvailableActionButton(label,role,enabled,"Operation unavailable or already in progress.");
}
}
void Render(const InventorySource::ReadModel& view,const std::vector<std::string>& recommended,const Actions& actions){
    const auto* v=&view;
    if(ImGui::TreeNode("Recommended API permissions")){
        ImGui::TextWrapped("Account, Characters, Inventories, Builds, Progression, Unlocks, Wallet, Guilds, Trading Post.");
        ImGui::TreePop();
    }
    if(RenderActionButton("Create API key"))ShellExecuteA(nullptr,"open","https://account.guildwars2.com/applications",nullptr,nullptr,SW_SHOWNORMAL);
    static char key[256]{},label[128]{};static std::string editing,removing;
    if(!editing.empty())ImGui::TextUnformatted("Editing linked account");
    ImGui::SetNextItemWidth(UI::SettingField("Label (optional)"));
    UI::InputText("##native_label",label,sizeof(label));
    ImGui::SetNextItemWidth(UI::SettingField("API key"));
    UI::InputText("##native_key",key,sizeof(key),ImGuiInputTextFlags_Password);
    if(EnabledAction(editing.empty()?"Validate & link":"Validate & replace key",!actions.busy()&&key[0])){
        actions.link(key,label,editing);editing.clear();label[0]=0;
    }
    // Keep credentials only for the current form; do not overwrite a typed
    // credential or label by opening a different account's edit.
    if(!editing.empty()||key[0]||label[0]){
        UI::SameLineIfActionFits("Cancel edit");
        const bool cancel=UI::AvailableActionButton("Cancel edit",UI::ButtonRole::Standard,!actions.busy(),"Validation in progress.");
        if(UI::DiscardRequested("Discard account input?",cancel,key[0]!=0||label[0]!=0,actions.busy(),
            "Discard the current label and any entered API key?")){
            editing.clear();label[0]=0;SecureZeroMemory(key,sizeof(key));
        }
    }
    for(const auto& a:v->accounts){
        ImGui::PushID(a.id.c_str());ImGui::Separator();ImGui::TextUnformatted(Display(a).c_str());
        if(!a.label.empty())ImGui::TextDisabled("%s",a.name.c_str());
        std::string missing;for(const auto& p:recommended)if(!a.permissions.count(p)){if(!missing.empty())missing+=", ";missing+=p;}
        if(v->blockedCredentials.count(a.id))
            ImGui::TextWrapped("Credential update incomplete; replace the key or unlink this account.");
        else if(missing.empty())ImGui::TextUnformatted("All recommended permissions granted");
        else ImGui::TextWrapped("Missing: %s",missing.c_str());
        const bool canEdit=!actions.busy()&&(editing==a.id||(!key[0]&&!label[0]&&editing.empty()));
        if(UI::AvailableActionButton("Edit",UI::ButtonRole::Standard,canEdit,"Finish or cancel the current account form first.")&&editing!=a.id){
            editing=a.id;snprintf(label,sizeof(label),"%s",a.label.c_str());SecureZeroMemory(key,sizeof(key));
        }
        ImGui::SameLine();if(EnabledAction("Unlink",!actions.busy(),UI::ButtonRole::Destructive)){removing=a.id;ImGui::OpenPopup("Unlink account?");}
        if(UI::BeginConfirmationModal("Unlink account?","Unlink account")){
            ImGui::TextWrapped("Remove %s and its stored credential? Saved Library data is unaffected.",Display(a).c_str());
            const bool valid=removing==a.id;
            const auto action=UI::ConfirmCancel("unlink",valid,"Unlink account","Account changed; review again.",nullptr,actions.busy());
            if(action==UI::EditAction::Save){actions.remove(removing);removing.clear();ImGui::CloseCurrentPopup();}
            else if(action==UI::EditAction::Cancel||UI::EditorEscape()){removing.clear();ImGui::CloseCurrentPopup();}
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    const auto [statusState,status]=actions.status();
    if(actions.busy())RefreshUI::Status(RefreshUI::State::Working,"Working...");
    else if(!status.empty()){
        ImGui::PushTextWrapPos(0.0f);
        RefreshUI::Status(statusState,status);
        ImGui::PopTextWrapPos();
    }
    ImGui::TextWrapped("Keys stay in Windows Credential Manager.");
}
}
