#include "CharacterCoordination.h"
#include "NativeAccounts.h"
#include "CharacterActivity.h"
#include "AutoRefreshPolicy.h"
#include "BackgroundWorkers.h"
#include "LiveRuntime.h"

// Canonical sorter shared by the main roster and every character list.
std::vector<std::string> OrderedCharacterAccounts(){
    std::vector<std::string> out;
    const auto current=AlterEgo::GW2API::GetCurrentAccountName();
    if(!current.empty())out.push_back(current);
    for(const auto& id:AlterEgo::NativeAccounts::LinkedAccountIds())
        if(id!=current)out.push_back(id);
    return out;
}
// A stale cached character row must never resolve to a new owner of its name.
std::optional<AlterEgo::CharacterIdentity::Address> CharacterAddressFor(const AlterEgo::Character& ch){
    const auto address=AlterEgo::NativeAccounts::ResolveCharacterAddress(ch.account_name,ch.name);
    const auto evidence=AlterEgo::CharacterIdentity::Normalize({ch.created,ch.profession,ch.race});
    if(!address||!evidence||!(address->binding.evidence==*evidence))return std::nullopt;
    return address;
}
std::optional<AlterEgo::CharacterIdentity::Address> ResolveSourceIdentity(const AlterEgo::CharacterIdentity::Provenance& provenance){
    if(!provenance.Valid())return std::nullopt;
    const auto address=AlterEgo::NativeAccounts::ResolveCharacterEvidence(provenance.account,provenance.evidence);
    return address&&provenance.Matches(*address)?address:std::nullopt;
}
AlterEgo::CharacterIdentity::Selection SelectCharacterIdentity(const AlterEgo::Character& ch){
    using namespace AlterEgo::CharacterIdentity;
    const auto evidence=Normalize({ch.created,ch.profession,ch.race});
    if(!evidence)return {};
    Selection selected{{ch.account_name,0},*evidence,ch.name,true};
    if(const auto address=CharacterAddressFor(ch))selected.Accept(*address);
    return selected;
}
bool ResolveSelection(AlterEgo::CharacterIdentity::Selection& selected){
    using namespace AlterEgo;
    if(selected.Empty()||selected.ref.account.empty())return false;
    const auto address=selected.ref.Valid()?NativeAccounts::ResolveCharacterAddress(selected.ref):
        NativeAccounts::ResolveCharacterEvidence(selected.ref.account,selected.evidence);
    return address&&selected.Accept(*address);
}
bool MatchesSelection(const AlterEgo::CharacterIdentity::Selection& selected,const AlterEgo::Character& ch){
    using namespace AlterEgo::CharacterIdentity;
    if(selected.Empty())return false;
    if(selected.ref.Valid()){
        const auto address=CharacterAddressFor(ch);
        return address&&selected.Matches(*address);
    }
    const auto evidence=Normalize({ch.created,ch.profession,ch.race});
    return evidence&&selected.MatchesPreview(ch.account_name,ch.name,*evidence);
}
bool SelectionRetired(const AlterEgo::CharacterIdentity::Selection& selected){
    using namespace AlterEgo;
    return selected.ref.Valid()&&NativeAccounts::CharacterReferenceRetired(selected.ref,selected.evidence);
}
std::optional<AlterEgo::Character> BoundCharacter(const std::optional<AlterEgo::CharacterIdentity::Address>& target){
    if(!target)return std::nullopt;
    const auto chars=AlterEgo::GW2API::GetCharacters();
    for(const auto& ch:*chars)if(ch.account_name==target->account&&ch.name==target->name){
        const auto current=CharacterAddressFor(ch);
        if(current&&AlterEgo::CharacterIdentity::SameAddress(*target,*current))return ch;
    }
    return std::nullopt;
}
void FetchDetailsForCharacter(const AlterEgo::Character& ch) {
    std::vector<uint32_t> item_ids;
    std::vector<uint32_t> skin_ids;
    std::vector<uint32_t> spec_ids;
    std::vector<uint32_t> stat_ids;

    // Gear pieces that are cached but missing default_skin: re-fetch them once so
    // the Fashion wardrobe link can resolve default (non-transmuted) appearances.
    std::vector<uint32_t> backfill_ids;
    auto wardrobeSlot = [](const std::string& s) {
        return s == "Helm" || s == "Shoulders" || s == "Coat" || s == "Gloves" ||
               s == "Leggings" || s == "Boots" || s == "Backpack" ||
               s == "WeaponA1" || s == "WeaponA2" || s == "WeaponB1" || s == "WeaponB2";
    };

    for (const auto& eq : ch.equipment) {
        if (eq.id != 0) item_ids.push_back(eq.id);
        if (eq.skin != 0) skin_ids.push_back(eq.skin);
        if (eq.stat_id != 0) stat_ids.push_back(eq.stat_id);
        for (auto u : eq.upgrades) if (u != 0) item_ids.push_back(u);
        for (auto inf : eq.infusions) if (inf != 0) item_ids.push_back(inf);

        if (eq.id != 0 && eq.skin == 0 && wardrobeSlot(eq.slot)) {
            const auto ii = AlterEgo::GW2API::GetItemInfo(eq.id);
            if (ii && ii->default_skin == 0) backfill_ids.push_back(eq.id);
        }
    }

    std::vector<uint32_t> skill_ids;

    for (const auto& bt : ch.build_tabs) {
        for (int i = 0; i < 3; i++) {
            if (bt.specializations[i].spec_id != 0)
                spec_ids.push_back(bt.specializations[i].spec_id);
        }
        // Collect skill IDs
        auto addSkill = [&](uint32_t id) { if (id != 0) skill_ids.push_back(id); };
        addSkill(bt.terrestrial_skills.heal);
        for (int i = 0; i < 3; i++) addSkill(bt.terrestrial_skills.utilities[i]);
        addSkill(bt.terrestrial_skills.elite);
        addSkill(bt.aquatic_skills.heal);
        for (int i = 0; i < 3; i++) addSkill(bt.aquatic_skills.utilities[i]);
        addSkill(bt.aquatic_skills.elite);
    }

    if (!item_ids.empty()) AlterEgo::GW2API::FetchItemDetailsAsync(item_ids);
    if (!backfill_ids.empty()) AlterEgo::GW2API::FetchItemDetailsAsync(backfill_ids, true);
    if (!skin_ids.empty()) AlterEgo::GW2API::FetchSkinDetailsAsync(skin_ids);
    if (!spec_ids.empty()) AlterEgo::GW2API::FetchSpecDetailsAsync(spec_ids);
    if (!skill_ids.empty()) AlterEgo::GW2API::FetchSkillDetailsAsync(skill_ids);
    if (!stat_ids.empty()) AlterEgo::GW2API::FetchItemStatDetailsAsync(stat_ids);

    // Query skin unlock status from native API cache (instant, no API call)
    if (!skin_ids.empty()) AlterEgo::GW2API::QuerySkinUnlocks(skin_ids);

    // Fetch profession icon for equipment panel silhouette
    if (!ch.profession.empty()) AlterEgo::GW2API::FetchProfessionInfoAsync(ch.profession);
}


CharacterFooterInspection DescribeCharacterRefresh(const std::string& account,const std::string& name,const AlterEgo::CharacterScopes::Stamps& stamps,AlterEgo::CharacterScopes::Mask demand,int64_t now,bool autoOnSpec,bool qualified,bool includeFreshness){
    namespace A=AlterEgo::CharacterActivity;
    namespace S=AlterEgo::CharacterScopes;
    namespace R=AlterEgo::RefreshStatus;
    CharacterFooterInspection out;
    const bool enabled=AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Characters);
    const bool linked=AlterEgo::GW2API::GetAccountStatus()==AlterEgo::AccountStatus::Ready;
    const auto access=AlterEgo::NativeAccounts::InspectCharacterAccess(account,name);
    const auto request=AlterEgo::GW2API::InspectCharacterRefresh(account,name,access.generation);
    const auto& work=request.work;out.busy=request.busy;
    S::LiveCoverage live;
    if(qualified)if(const auto address=AlterEgo::NativeAccounts::ResolveCharacterAddress(account,name))
        live=AlterEgo::Live::RuntimeHost::ConfigurationCoverage(*address);
    demand=S::Required(demand,live);
    std::array<A::Inspection,5> rows{};
    {
        std::lock_guard<std::mutex> lock(A::Mutex());
        for(auto s:S::Ordered)if(demand&s)rows[S::Index(s)]=A::State().Inspect(
            {account,name},S::Name(s),stamps[S::Index(s)],now,
            autoOnSpec&&S::SpecSensitive(s));
    }
    const auto scopeLabel=[](S::Scope s)->const char*{
        switch(s){case S::Core:return "Character details";case S::Builds:return "Build tabs";
        case S::Tabs:return "Equipment tabs";case S::Physical:return "Physical equipment";
        default:return "Crafting";}
    };
    const auto scopeAccess=[&](S::Scope s){
        if(!linked)return R::Access::NoAPI;
        if(!qualified||!access.linked||!access.verified)return R::Access::Unverified;
        if(!access.characters||((s==S::Builds||s==S::Tabs)&&!access.builds)||(s==S::Physical&&!access.inventories))
            return R::Access::Denied;
        return R::Access::Allowed;
    };
    for(auto s:S::Ordered)if(demand&s){
        const auto& row=rows[S::Index(s)];
        R::Scope scope;scope.success=row.success;scope.attempt=row.attempt;scope.fresh=row.fresh;
        scope.automatic=enabled;scope.access=scopeAccess(s);scope.eligibility=row.eligibility;
        scope.error=row.error;scope.failed=!scope.error.empty();
        scope.sessionBound=!row.active;
        if(live.Covers(s)){
            scope=R::Observed(live.observed[S::Index(s)],true,enabled);
        }else if(live.pending&s){
            scope.eligibility={};
            scope.phase=R::Phase::Working;
        }else if((work.failed&s)&&work.finished>=scope.success){
            scope.failed=true;if(scope.error.empty())scope.error=work.detail.empty()?"Scope did not complete":work.detail;
        }
        if(!live.Covers(s)&&(work.requested&s)){
            if(work.phase==R::Phase::Working)scope.phase=(work.active&s)?R::Phase::Working:R::Phase::Queued;
            else scope.phase=work.phase;
        }
        out.aggregate.Add(scope,now);
        if(includeFreshness)out.freshness.push_back(R::ScopeRow(std::string(scopeLabel(s))+(live.Covers(s)?" (Live)":""),scope,now));
    }
    out.kind=out.aggregate.Status();
    if(work.finished>0&&now>=work.finished&&now-work.finished<4&&
       (work.verified&demand)==demand&&out.kind==R::Kind::Ready)out.kind=R::Kind::Complete;
    return out;
}

CharacterFooterInspection DescribeCharacterRefresh(const AlterEgo::Character& ch,AlterEgo::CharacterScopes::Mask demand,int64_t now,bool autoOnSpec,bool includeFreshness){
    return DescribeCharacterRefresh(ch.account_name,ch.name,ch.scope_stamps,demand,now,autoOnSpec,true,includeFreshness);
}

std::optional<AlterEgo::CharacterIdentity::Address> DueCharacterAddress(const std::string& account,const std::string& name,const AlterEgo::CharacterScopes::Stamps& stamps,AlterEgo::CharacterScopes::Mask demand,bool autoOnSpec){
    namespace A=AlterEgo::CharacterActivity;
    namespace S=AlterEgo::CharacterScopes;
    if(AlterEgo::Background::Workers().Stopping()||account.empty()||name.empty()||!AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Characters)||
       AlterEgo::GW2API::GetAccountStatus()!=AlterEgo::AccountStatus::Ready||
       AlterEgo::GW2API::GetFetchStatus()==AlterEgo::FetchStatus::InProgress)return std::nullopt;
    const auto access=AlterEgo::NativeAccounts::InspectCharacterAccess(account,name);
    if(!access.linked||!access.verified||AlterEgo::NativeAccounts::VerifiedAccountForCharacter(name)!=account)return std::nullopt;
    const auto address=AlterEgo::NativeAccounts::ResolveCharacterAddress(account,name);
    if(!address)return std::nullopt;
    const auto live=AlterEgo::Live::RuntimeHost::ConfigurationCoverage(*address);
    std::lock_guard<std::mutex> lock(A::Mutex());
    if(!S::Due(A::State(),{account,name},stamps,S::Required(demand,live)&S::Permitted(access.characters,access.builds,access.inventories),
        A::Now(),autoOnSpec,live))return std::nullopt;
    return address;
}
