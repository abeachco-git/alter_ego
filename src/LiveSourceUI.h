#pragma once
#include "LiveHealthPresentation.h"
#include "LiveRuntime.h"
#include "UIControls.h"
#include "GW2API.h"
namespace AlterEgo::Live::SourceUI {
inline ImVec4 Color(bool problem){
    return problem?UI::DestructiveText:ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
}
inline bool Problem(const RuntimeHost::Snapshot& status,uint64_t capability,bool applicable,bool usesApi){
    return Health::SourceProblem(status.enabled,status.active,status.sharedLayoutSuspended,
        !status.activationFailure.empty(),status.capabilities,status.degradedOperations,capability,applicable,usesApi);
}
inline Health::SourceLabel Label(const RuntimeHost::Snapshot& status,uint64_t capability,
    bool applicable,bool usesLive,bool usesApi){
    return {usesLive?(usesApi?"Live + API":"Live"):(usesApi?"API":nullptr),
        Problem(status,capability,applicable,usesApi)};
}
inline void Text(Health::SourceLabel label,const char* prefix=""){
    if(label.text)ImGui::TextColored(Color(label.problem),"%s%s",prefix,label.text);
}
inline bool CurrentCharacter(const std::string& account,const std::string& name){
    return GW2API::IsCurrentCharacter(account,name);
}
inline bool CurrentAccount(const std::string& account){
    return !account.empty()&&GW2API::GetCurrentAccountName()==account;
}
}
