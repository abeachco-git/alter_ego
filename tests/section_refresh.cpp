#include "../src/SectionRefresh.h"
#include "../src/ClearsReset.h"
#include "../src/LiveVaultPolicy.h"
#include "../src/LiveClearsPolicy.h"
#include "../src/LiveFailurePolicy.h"
#include "../src/VaultAssistance.h"
#include "../src/VaultAutoAlarmCore.h"
#include "../src/LiveGameplayContext.h"
#include "../src/LiveDemandCadence.h"
#include "../src/CharacterActivity.h"
#include "../src/CharacterScopes.h"
#include "../src/RefreshStatusCore.h"
#include "../src/ApiActivity.h"
#include "../src/HttpSafety.h"
#include "../src/ExternalResourceSafety.h"
#include <optional>
#include "../src/ArenaNetAdmission.h"
#include "../src/HttpClient.h"
#include "../src/AutoRefreshPolicy.h"
#include <cassert>
#include <ctime>
#include <vector>

struct Objective { bool claimed = false; };
struct Vault {
    std::vector<Objective> objectives;
    int meta_reward_astral = 0;
    bool meta_reward_claimed = false;
};
struct Clear { bool done = false; };

int case_section_refresh(int, char**) {
    using namespace AlterEgo::SectionRefresh;
    const std::time_t now = 2000000;
    namespace F=AlterEgo::RefreshEngine;
    {
        using Source=F::ObservationSource;
        constexpr int64_t us=F::MicrosPerSecond,start=now*us;
        static_assert(F::PropagationSeconds==600&&F::PrecedenceSeconds==1200);
        for(auto delta:{60*us,600*us,1200*us-1})
            assert(F::PreferredSource(start,start+delta)==Source::InGame);
        assert(F::PreferredSource(start,start+1200*us)==Source::ArenaNetApi);
        assert(F::PreferredSource(start+1199*us,start+1200*us)==Source::InGame);
        assert(F::PreferredSource(start,start-1)==Source::InGame);
        assert(F::PreferredSource(start,start-1,false)==Source::ArenaNetApi);
        assert(!F::PreferredSource(start,0,false)&&!F::PreferredSource(0,0));
        assert(F::PreferInGame(INT64_MAX-1,INT64_MAX));
        namespace C=AlterEgo::CharacterScopes;
        AlterEgo::CharacterActivity::Tracker activity;
        const AlterEgo::CharacterActivity::Key hero{"account","active"},alt{"account","other"};
        activity.Observe(hero.first,hero.second,34,true,now);
        AlterEgo::Live::GameplayContext gameplay;
        const AlterEgo::CharacterIdentity::Address address{"account","active",{1,{"created","Warrior","Human"},1},9};
        const auto tick=std::chrono::steady_clock::now();
        assert(gameplay.Observe(address,"active",1,2,1,0,tick));
        assert(gameplay.AwaitingActivation("account","active",9,true,tick));
        assert(!gameplay.AwaitingActivation("account","other",9,true,tick));
        assert(!gameplay.AwaitingActivation("account","",8,true,tick));
        assert(!gameplay.AwaitingActivation("other","",9,true,tick));
        assert(!gameplay.AwaitingActivation("account","",9,false,tick));
        gameplay.Invalidate();
        assert(!gameplay.AwaitingActivation("account","",9,true,tick));
        C::Stamps api{};api.fill(now-7*86400);
        C::LiveCoverage coverage;coverage.pending=C::Builds;
        assert(C::Due(activity,hero,api,C::Compare,now,false,coverage)==(C::Compare&~C::Builds));
        assert(!C::Fresh(activity,hero,api,C::Builds,now,false,coverage));
        assert(C::Due(activity,alt,api,C::All,now,false)==C::All);
        coverage.pending=0;coverage.current=C::Builds;
        int dispatches=0;
        for(int elapsed=0;elapsed<=86400;elapsed+=5){
            coverage.observed[C::Index(C::Builds)]=now+elapsed;
            if(C::Due(activity,hero,api,C::Builds,now+elapsed,false,coverage))++dispatches;
        }
        assert(dispatches==0);
        const auto last=now+86400;
        assert(!C::Due(activity,hero,api,C::Builds,last+599,false,coverage));
        assert(C::Due(activity,hero,api,C::Builds,last+600,false,coverage)==C::Builds);
        api[C::Index(C::Builds)]=last+600;
        assert(!C::Due(activity,hero,api,C::Builds,last+601,false,coverage));
        assert(F::PreferInGame(last*us,api[C::Index(C::Builds)]*us));
    }
    {
        namespace V=AlterEgo::NativeProgress::LiveVault;
        V::ApiAccess access;
        assert(!access.Denied(0)&&!access.Denied(1)&&!access.Denied(2));
        access.Failed(1,403);assert(!access.Denied(0)&&access.Denied(1)&&!access.Denied(2));
        access.Failed(1,503);assert(access.Denied(1));
        access.Verified(0);assert(access.Denied(1));
        access.Verified(1);assert(!access.Denied(1));
        access.Failed(2,401);assert(access.Denied(0)&&access.Denied(1)&&access.Denied(2));
        access.Verified(2);assert(access.Denied(0)&&access.Denied(1)&&!access.Denied(2));
        // D7.1: test the exact production response admission and retry path.
        // Daily 00:00 UTC; weekly Monday 07:30 UTC; separate Special revision.
        constexpr int64_t dailyEnd=1797120000,weeklyEnd=1797233400,seasonEnd=1807632000;
        const std::array<int64_t,2> requested{dailyEnd-86400,weeklyEnd-604800};
        const std::array<int64_t,2> nextDaily{dailyEnd,requested[1]};
        const std::array<int64_t,2> nextWeekly{weeklyEnd-weeklyEnd%86400,weeklyEnd};
        const auto before=ClearsReset::AdmitVaultResponse(0,200,dailyEnd-1,requested,requested,1,1,seasonEnd,0);
        assert(before.Successful()&&before.now==dailyEnd-1&&before.reset==requested[0]&&before.Elapsed()==86399);
        assert(!VerifiedPeriod(before.now,dailyEnd,dailyEnd));
        const auto crossed=ClearsReset::AdmitVaultResponse(0,200,dailyEnd,requested,nextDaily,1,1,seasonEnd,0);
        assert(!crossed.Successful()&&crossed.status==0&&crossed.periodError&&crossed.now==dailyEnd&&crossed.Elapsed()==0);
        assert(ClearsReset::AdmitVaultResponse(1,200,dailyEnd,requested,nextDaily,1,1,seasonEnd,0).Successful());
        assert(ClearsReset::AdmitVaultResponse(2,200,dailyEnd,requested,nextDaily,1,1,seasonEnd,0).Successful());
        const std::array<int64_t,2> requestedWeekly{nextWeekly[0],requested[1]};
        const auto beforeWeekly=ClearsReset::AdmitVaultResponse(1,200,weeklyEnd-1,requestedWeekly,requestedWeekly,1,1,seasonEnd,0);
        assert(beforeWeekly.Successful()&&beforeWeekly.now==weeklyEnd-1&&beforeWeekly.Elapsed()==604799);
        assert(!VerifiedPeriod(beforeWeekly.now,weeklyEnd,weeklyEnd));
        assert(!ClearsReset::AdmitVaultResponse(1,200,weeklyEnd,requestedWeekly,nextWeekly,1,1,seasonEnd,0).Successful());
        assert(ClearsReset::AdmitVaultResponse(0,200,weeklyEnd,requestedWeekly,nextWeekly,1,1,seasonEnd,0).Successful());
        assert(ClearsReset::AdmitVaultResponse(2,200,weeklyEnd,requestedWeekly,nextWeekly,1,1,seasonEnd,0).Successful());
        const auto beforeSpecial=ClearsReset::AdmitVaultResponse(2,200,seasonEnd-1,requested,requested,1,1,seasonEnd,0);
        assert(beforeSpecial.Successful()&&beforeSpecial.now==seasonEnd-1);
        assert(!ClearsReset::AdmitVaultResponse(2,200,seasonEnd,requested,requested,1,1,seasonEnd,0).Successful());
        assert(!ClearsReset::AdmitVaultResponse(2,200,dailyEnd,requested,nextDaily,1,2,seasonEnd,0).Successful());
        assert(ClearsReset::AdmitVaultResponse(0,200,dailyEnd,nextDaily,nextDaily,1,2,seasonEnd,0).Successful());
        // The existing request admission grace is independent of response
        // period matching; at reset and +59s it still forbids dispatch.
        for(int64_t epoch:{dailyEnd,weeklyEnd,seasonEnd})for(int64_t elapsed:{0,59,60}){
            const auto stamp=epoch+elapsed;
            const auto scope=Inspect(0,stamp,900,0,epoch+60,epoch+60,false,false,0,true,true);
            assert(scope.eligibility.due==(elapsed==60));
            assert(ClearsReset::GracePassed(epoch,stamp)==(elapsed==60));
        }
        const auto graceEnd=ClearsReset::AdmitVaultResponse(0,200,dailyEnd+60,nextDaily,nextDaily,1,1,seasonEnd,0);
        assert(graceEnd.Successful()&&graceEnd.now==dailyEnd+60&&graceEnd.Elapsed()==60);
        // Crossed periods must not hide current-credential authorization
        // evidence. A 403 is section-local; a 401 denies all three.
        for(uint8_t section=0;section<3;++section){
            const int64_t stamp=section==0?dailyEnd:section==1?weeklyEnd:seasonEnd;
            const auto epochs=section==0?nextDaily:section==1?nextWeekly:requested;
            for(int status:{401,403}){
                const auto admission=ClearsReset::AdmitVaultResponse(section,status,stamp,requested,epochs,1,1,seasonEnd,0);
                assert(admission.AuthorizationFailure()&&!admission.Successful()&&admission.status==status&&!admission.periodError);
                V::ApiAccess observedAccess;
                observedAccess.Failed(section,admission.status);
                for(size_t i=0;i<3;++i)assert(observedAccess.Denied(i)==(status==401||i==section));
                ClearsReset::RetryState retry;
                retry.FailVault(1000,admission,"HTTP authorization");
                assert(retry.at==901000&&!retry.Ready(900999)&&retry.Remaining(1000)==900);
                retry.ResetVaultPeriod(2000);
                assert(retry.at==901000&&retry.vaultAuthorization&&retry.failures==0);
                retry.ResetVaultPeriod(901000);assert(retry.at==0&&!retry.vaultAuthorization);
                const auto otherSection=(section+1)%3;
                observedAccess.Verified(otherSection);
                assert(observedAccess.Denied(section)&&!observedAccess.Denied(otherSection));
            }
            const auto obsolete=ClearsReset::AdmitVaultResponse(section,200,stamp,requested,epochs,1,1,seasonEnd,0);
            assert(obsolete.status==0&&obsolete.periodError);
            const auto limited=ClearsReset::AdmitVaultResponse(section,429,stamp,requested,epochs,1,1,seasonEnd,0);
            assert(limited.status==0&&!limited.AuthorizationFailure());
            ClearsReset::RetryState ordinary;
            ordinary.FailVault(1000,obsolete,"Obsolete period");assert(ordinary.at==31000);
            ordinary.ResetVaultPeriod(2000);assert(ordinary.at==0);
        }
        for(int status:{401,403}){
            const auto revision=ClearsReset::AdmitVaultResponse(2,status,dailyEnd,requested,nextDaily,1,2,seasonEnd,0);
            assert(revision.AuthorizationFailure()&&revision.status==status&&!revision.periodError);
        }
        // Rollover confirmation also consumes the captured admission age,
        // never a second clock reading crossing the propagation threshold.
        AlterEgo::NativeProgress::Period resetShaped;
        AlterEgo::NativeProgress::Objective zero;zero.id=1;zero.progress_complete=1;
        resetShaped.objectives.push_back(zero);
        const auto holdAt=ClearsReset::AdmitVaultResponse(0,200,dailyEnd+899,nextDaily,nextDaily,1,1,seasonEnd,0);
        const auto admitAt=ClearsReset::AdmitVaultResponse(0,200,dailyEnd+900,nextDaily,nextDaily,1,1,seasonEnd,0);
        assert(holdAt.Successful()&&ClearsReset::HoldVault(resetShaped,resetShaped,holdAt.Elapsed(),3));
        assert(admitAt.Successful()&&!ClearsReset::HoldVault(resetShaped,resetShaped,admitAt.Elapsed(),3));
        V::DemandEpoch demand;
        const auto first=demand.Begin();assert(demand.Current(first)&&demand.Begin()==first);
        demand.End();assert(!demand.Current(first));
        const auto reopened=demand.Begin();assert(reopened!=first&&demand.Current(reopened)&&!demand.Current(first));
        demand.End();demand.End();assert(!demand.Current(reopened));
        GWL_Context ctx{};ctx.size=sizeof(ctx);ctx.map_id=1;ctx.character[0]='A';
        ctx.session_generation=ctx.account_generation=ctx.character_generation=ctx.credential_generation=1;
        assert(gwl_contract::context(ctx));
        demand.RequestManual(ctx);assert(demand.Manual(ctx));assert(demand.Manual(ctx));
        demand.ConsumeManual();assert(!demand.Manual(ctx));
        demand.RequestManual(ctx);auto changedContext=ctx;++changedContext.character_generation;
        assert(!demand.Manual(changedContext)&&!demand.Manual(ctx));
        demand.RequestManual(ctx);demand.End();assert(!demand.Manual(ctx));
        demand.RequestManual(GWL_Context{});assert(!demand.Manual(ctx));
        using AlterEgo::NativeProgress::Period;
        const auto known=[](uint32_t n){return GWL_U32{GWL_VALUE_KNOWN,n};};
        V::Fence f;f.account="A";f.generation=1;f.epochs={1797033600,1796628600,1807632000};f.eligible={true,true,true};
        constexpr int64_t observed=1797093818;
        auto display=f;display.success={observed,observed,observed};
        assert(V::ApiDisplayCurrent(display,0,1797119999,false));
        assert(!V::ApiDisplayCurrent(display,0,observed-1,false));
        display.epochs[0]=1797120000;
        assert(!V::ApiDisplayCurrent(display,0,1797120000,false));
        assert(!V::ApiDisplayCurrent(display,0,1797120059,false));
        assert(V::ApiDisplayCurrent(display,1,1797120059,false));
        display.success[0]=1797120060;
        assert(V::ApiDisplayCurrent(display,0,1797120060,false));
        assert(!V::ApiDisplayCurrent(display,0,1797120060,true));
        assert(!V::ApiDisplayCurrent(display,2,1807632000,false));
        display.epochs[2]=0;
        assert(V::ApiDisplayCurrent(display,2,observed,false));
        display.success[2]=0;assert(!V::ApiDisplayCurrent(display,2,observed,false));
        GWL_VaultRow row{GWL_VAULT_DAILY,11,known(10),known(7),{},{GWL_VALUE_KNOWN,0,1797119999000ull}};
        auto weekly=row;weekly.group=GWL_VAULT_WEEKLY;weekly.progress=known(9);
        weekly.period_end_unix_ms.value=1797233400000ull;
        auto unknown=row;unknown.objective_id=12;unknown.progress={};
        auto wrong=row;wrong.objective_id=13;wrong.progress=known(11);
        auto claimed=row;claimed.objective_id=14;claimed.claimed=known(1);
        const auto values=V::Qualified({row,weekly,unknown,wrong,claimed},f,observed);
        assert(values.size()==2&&V::Qualified({row,row},f,observed).empty());
        // The selected independent path has no API eligibility or objective keys.
        auto cold=f;cold.eligible={};cold.success={};cold.epochs[2]=0;
        assert(V::SourceAccessAllowed(true,false)&&V::SourceAccessAllowed(true,true));
        assert(!V::SourceAccessAllowed(false,false)&&V::SourceAccessAllowed(false,true));
        assert(V::AcquisitionAllowed(true,false,cold)&&V::AcquisitionAllowed(true,true,cold));
        assert(!V::AcquisitionAllowed(false,false,cold)&&!V::AcquisitionAllowed(false,true,f));
        assert(V::AcquisitionAllowed(false,false,f));
        assert(V::PublicationAllowed(true,true,cold,f,true));
        assert(!V::PublicationAllowed(false,true,cold,f,true));
        assert(!V::PublicationAllowed(true,false,cold,f,true));
        auto otherAccount=f;otherAccount.account="B";
        assert(!V::PublicationAllowed(true,true,cold,otherAccount,false));
        GWL_VaultObservation dailySummary{};dailySummary.group=GWL_VAULT_DAILY;
        dailySummary.membership=GWL_VAULT_MEMBERSHIP_COMPLETE;dailySummary.objective_count=1;
        dailySummary.period_end_unix_ms=row.period_end_unix_ms;
        GWL_VaultObservation dailyRow{};dailyRow.group=dailySummary.group;dailyRow.objective_id=215;
        dailyRow.period_end_unix_ms=dailySummary.period_end_unix_ms;dailyRow.required=known(1);
        dailyRow.progress=known(0);dailyRow.completed=known(0);dailyRow.claimed=known(0);
        GWL_VaultObservation weeklySummary{};weeklySummary.group=GWL_VAULT_WEEKLY;
        GWL_VaultObservation specialSummary{};specialSummary.group=GWL_VAULT_SPECIAL;
        specialSummary.membership=GWL_VAULT_MEMBERSHIP_PARTIAL;specialSummary.objective_count=1;
        specialSummary.period_end_unix_ms={GWL_VALUE_KNOWN,0,1807632000000ull};
        auto specialRow=dailyRow;specialRow.group=GWL_VAULT_SPECIAL;
        specialRow.period_end_unix_ms=specialSummary.period_end_unix_ms;
        specialRow.required={};specialRow.progress={};specialRow.completed={};specialRow.claimed={};
        std::vector<AlterEgo::Live::VaultReadRow> independentRows{dailySummary,dailyRow,weeklySummary,specialSummary,specialRow};
        // Entire unsigned 32-bit provider domain, including values formerly
        // rejected by the arbitrary ceiling or narrowed to signed int32.
        for(const uint32_t target:{1000001u,2147483647u,2147483648u,UINT32_MAX}){
            auto large=row;large.required=known(target);large.progress=known(target-1);large.claimed=known(0);
            Period largeApi;AlterEgo::NativeProgress::Objective objective;
            objective.id=large.objective_id;objective.progress_complete=target;objective.progress_current=0;
            largeApi.objectives.push_back(objective);
            auto expectedLarge=V::Expected(f,{&largeApi,nullptr,nullptr});
            assert(expectedLarge.size()==1&&expectedLarge[0].required==target);
            assert(gwl_contract::vault_reply(expectedLarge.data(),1,&large,1));
            auto progressLarge=V::Qualified({large},f,observed);
            assert(progressLarge.size()==1&&V::Overlay(largeApi,GWL_VAULT_DAILY,progressLarge));
            assert(largeApi.objectives[0].progress_current==int64_t(target)-1&&!largeApi.objectives[0].isDone());
            auto extra=large;extra.objective_id=999;
            const GWL_VaultRow combinedLarge[]={large,extra};
            assert(gwl_contract::vault_reply(expectedLarge.data(),1,combinedLarge,2));
            auto extraProgress=V::Qualified({large,extra},f,observed);
            assert(V::AppendUnresolved(largeApi,GWL_VAULT_DAILY,extraProgress,[](auto&){}));
            assert(largeApi.objectives.back().progress_complete==target);
            auto obs=dailyRow;obs.required=known(target);obs.progress=known(target-1);
            auto groups=V::QualifiedIndependent({dailySummary,obs,weeklySummary,specialSummary,specialRow},cold,observed);
            assert(groups[0]);
            Period projectedLarge;
            V::ReconcileIndependent(projectedLarge,Period{},*groups[0],cold,0,observed,false,[](auto&){});
            const auto& p=projectedLarge.objectives.front();
            assert(p.progress_complete==target&&p.progress_current==int64_t(target)-1&&!p.isDone()&&p.claimKnown&&!p.claimed);
            auto previous=projectedLarge;
            previous.objectives[0].progress_current=target;
            assert(!ClearsReset::LooksUnrotatedVaultPeriod(previous,projectedLarge));
            obs.progress=known(target);obs.completed=known(1);obs.claimed=known(1);
            groups=V::QualifiedIndependent({dailySummary,obs,weeklySummary,specialSummary,specialRow},cold,observed);
            assert(groups[0]);
            V::ReconcileIndependent(projectedLarge,Period{},*groups[0],cold,0,observed,false,[](auto&){});
            assert(projectedLarge.objectives.front().isDone()&&projectedLarge.objectives.front().claimed);
        }
        auto independent=V::QualifiedIndependent(independentRows,cold,observed);
        assert(independent[0]&&!independent[1]&&independent[2]);
        Period stale;AlterEgo::NativeProgress::Objective previousObjective;
        previousObjective.id=11;previousObjective.progress_complete=1;previousObjective.progress_current=1;previousObjective.claimed=true;
        stale.objectives.push_back(previousObjective);stale.meta_reward_claimed=true;stale.meta_reward_astral=30;
        auto projected=stale;
        V::ReconcileIndependent(projected,stale,*independent[0],cold,0,observed,false,[](auto&){});
        assert(projected.objectives.size()==1&&projected.objectives[0].id==215&&
            projected.objectives[0].progressKnown&&projected.objectives[0].progress_current==0&&
            projected.objectives[0].claimKnown&&!projected.objectives[0].claimed&&
            projected.chestUnknown&&!projected.meta_reward_claimed&&!projected.objectives[0].rewardKnown);
        V::ReconcileIndependent(projected,stale,*independent[0],cold,0,observed,true,[](auto&){});
        assert(projected.objectives.size()==1&&projected.objectives[0].id==215&&projected.chestUnknown);
        // Independent API evidence must not inherit transient Live provenance.
        Period matching;
        AlterEgo::NativeProgress::Objective matchingApiRow;
        matchingApiRow.id=dailyRow.objective_id;matchingApiRow.title="Defeat the Fire Elemental World Boss";
        matchingApiRow.track="PvE";matchingApiRow.progress_complete=1;matchingApiRow.progress_current=1;
        matchingApiRow.claimed=true;matchingApiRow.acclaim=10;
        matching.objectives.push_back(matchingApiRow);
        V::ReconcileIndependent(projected,matching,*independent[0],cold,0,observed,true,[](auto&){});
        assert(projected.objectives[0].claimKnown&&!projected.objectives[0].claimed&&
            projected.objectives[0].progress_current==0&&projected.objectives[0].rewardKnown);
        V::ReconcileIndependent(projected,Period{},*independent[2],cold,2,observed,false,[](auto&){});
        assert(projected.membershipPartial&&projected.objectives.size()==1&&
            !projected.objectives[0].progressKnown&&!projected.objectives[0].claimKnown);
        assert(V::IndependentEnd(*independent[0],cold,0)==1797119999);
        // Festival API omission: a successful current API list can be
        // incomplete. Complete Live membership wins, matched rows retain
        // independent API fallback and API-only rows must not reappear.
        auto festival=*independent[2];
        festival.summary.membership=GWL_VAULT_MEMBERSHIP_COMPLETE;
        festival.rows.front().required=known(1);
        festival.rows.front().progress=known(0);
        festival.rows.front().completed=known(0);
        festival.rows.front().claimed=known(0);
        auto matchedFestival=festival.rows.front();matchedFestival.objective_id=223;
        matchedFestival.progress={};matchedFestival.completed={};matchedFestival.claimed={};
        festival.rows.push_back(matchedFestival);festival.summary.objective_count=2;
        auto festivalFence=cold;festivalFence.epochs[2]=1807632000;
        Period festivalApi;
        auto apiMatched=previousObjective;apiMatched.id=223;apiMatched.title="Festival Automaton";
        apiMatched.acclaim=100;apiMatched.progress_complete=1;apiMatched.progress_current=1;
        festivalApi.objectives.push_back(apiMatched);
        V::ReconcileIndependent(projected,festivalApi,festival,festivalFence,2,observed,true,[](auto&){});
        assert(projected.objectives.size()==2&&!projected.membershipPartial&&projected.liveMembership);
        assert(projected.objectives[0].id==223&&projected.objectives[0].claimed&&
            projected.objectives[0].progress_current==1&&projected.objectives[0].rewardKnown&&
            !projected.objectives[0].liveOnly);
        assert(projected.objectives[1].id==215&&!projected.objectives[1].claimed&&
            projected.objectives[1].progressKnown&&!projected.objectives[1].rewardKnown);
        festivalApi.objectives.push_back(previousObjective);
        V::ReconcileIndependent(projected,festivalApi,festival,festivalFence,2,observed,true,[](auto&){});
        assert(projected.objectives.size()==2&&projected.objectives[0].id==223&&projected.objectives[1].id==215);
        festival.rows[1].progress=known(0);festival.rows[1].completed=known(0);festival.rows[1].claimed=known(0);
        V::ReconcileIndependent(projected,festivalApi,festival,festivalFence,2,observed,true,[](auto&){});
        assert(projected.objectives[0].progress_current==0&&!projected.objectives[0].claimed);
        auto wrongSeason=festivalFence;wrongSeason.epochs[2]-=86400;
        festival.rows[1].progress={};festival.rows[1].completed={};festival.rows[1].claimed={};
        V::ReconcileIndependent(projected,festivalApi,festival,wrongSeason,2,observed,true,[](auto&){});
        const auto wrongRow=std::find_if(projected.objectives.begin(),projected.objectives.end(),[](const auto& o){return o.id==223;});
        assert(wrongRow!=projected.objectives.end()&&!wrongRow->progressKnown&&!wrongRow->claimKnown&&wrongRow->rewardKnown);
        // Partial updates retain separately aged omitted rows, never renew the
        // complete membership lease or replace it with a guessed empty group.
        using VaultClock=std::chrono::steady_clock;
        const auto vaultStart=VaultClock::time_point{}+std::chrono::seconds(100);
        const AlterEgo::LiveDemand::Receipt vaultReceipt{F::LiveReadScope::Vault,ctx,vaultStart,1,0};
        {
            V::IndependentGroupState special;
            auto receipt=vaultReceipt;receipt.stamp=observed*F::MicrosPerSecond;
            auto group=festival;
            for(auto& objective:group.rows){
                objective.progress=known(0);objective.required=known(1);
                objective.claimed=known(0);objective.completed=known(0);
            }
            assert(special.Accept(group,festivalFence,2,observed,receipt,vaultStart));
            auto qualified=festivalFence;qualified.eligible[2]=true;
            assert(!special.SpecialCoverage(qualified,Period{},observed,ctx.credential_generation));
            assert(!special.SpecialCoverage(qualified,festivalApi,observed,ctx.credential_generation)); // missing metadata for 215
            auto supplemented=festivalApi;
            auto metadata=previousObjective;metadata.id=215;supplemented.objectives.push_back(metadata);
            assert(special.SpecialCoverage(qualified,supplemented,observed+599,ctx.credential_generation)==observed);
            assert(!special.SpecialCoverage(qualified,supplemented,observed+600,ctx.credential_generation));
            assert(!special.SpecialCoverage(qualified,supplemented,observed,ctx.credential_generation+1));
            assert(!special.SpecialCoverage(wrongSeason,supplemented,observed,ctx.credential_generation));
        }
        V::IndependentGroupState independentOwner;
        assert(!independentOwner.Current(cold,0,observed,ctx,vaultStart));
        auto fullGroup=*independent[0];auto secondRow=fullGroup.rows.front();secondRow.objective_id=216;
        fullGroup.rows.push_back(secondRow);fullGroup.summary.objective_count=2;
        assert(independentOwner.Accept(fullGroup,cold,0,observed,vaultReceipt,vaultStart));
        auto partialGroup=fullGroup;partialGroup.summary.membership=GWL_VAULT_MEMBERSHIP_PARTIAL;
        partialGroup.rows.resize(1);partialGroup.summary.objective_count=1;partialGroup.rows.front().progress=known(1);
        partialGroup.rows.front().completed=known(1);
        auto newerVaultReceipt=vaultReceipt;
        const auto vaultInterval=F::LiveReadSeconds(F::LiveReadScope::Vault);
        assert(vaultInterval==15);
        newerVaultReceipt.received=vaultStart+std::chrono::seconds(vaultInterval);newerVaultReceipt.stamp=2;
        assert(independentOwner.Accept(partialGroup,cold,0,observed+vaultInterval,newerVaultReceipt,newerVaultReceipt.received));
        auto retainedGroup=independentOwner.Current(cold,0,observed+vaultInterval,ctx,newerVaultReceipt.received);
        assert(retainedGroup&&V::IndependentComplete(*retainedGroup,observed+15)&&retainedGroup->rows.size()==2&&retainedGroup->rows[0].progress.value==1);
        const auto vaultExpired=vaultStart+std::chrono::seconds(F::LiveObservationSeconds(F::LiveReadScope::Vault));
        retainedGroup=independentOwner.Current(cold,0,observed+20,ctx,vaultExpired);
        assert(retainedGroup&&!V::IndependentComplete(*retainedGroup,observed+20)&&retainedGroup->rows.size()==1);
        assert(!independentOwner.Current(cold,0,observed+20,changedContext,vaultExpired));
        auto emptyGroup=fullGroup;emptyGroup.rows.clear();emptyGroup.summary.objective_count=0;
        newerVaultReceipt.received=vaultExpired;newerVaultReceipt.stamp=3;
        assert(independentOwner.Accept(emptyGroup,cold,0,observed+20,newerVaultReceipt,vaultExpired));
        retainedGroup=independentOwner.Current(cold,0,observed+20,ctx,vaultExpired);
        assert(retainedGroup&&retainedGroup->rows.empty()&&V::IndependentComplete(*retainedGroup,observed+20));
        V::ReconcileIndependent(projected,matching,*retainedGroup,cold,0,observed+20,true,[](auto&){});
        assert(projected.verifiedEmpty&&projected.objectives.empty()&&projected.chestUnknown);
        // A structurally qualified empty list is a positive observation.
        auto emptyCoverage=V::ProjectDisplay(projected,matching,*retainedGroup,cold,0,observed+20,true,true,[](auto&){});
        assert(emptyCoverage.admitted&&emptyCoverage.complete&&emptyCoverage.liveDeadline);
        assert(projected.verifiedEmpty&&projected.objectives.empty());
        // Deadline-only evidence has its own lease and does not renew old rows.
        auto deadlineSummary=dailySummary;deadlineSummary.membership=GWL_VAULT_MEMBERSHIP_UNKNOWN;
        deadlineSummary.objective_count=0;
        auto deadlines=V::QualifiedIndependent({deadlineSummary,weeklySummary,specialSummary,specialRow},cold,observed);
        assert(deadlines[0]&&deadlines[0]->rows.empty()&&!V::IndependentComplete(*deadlines[0],observed));
        {
            V::IndependentGroupState history;
            assert(history.Accept(fullGroup,cold,0,observed,vaultReceipt,vaultStart));
            auto omitted=partialGroup;
            omitted.rows.front().claimed={};omitted.rows.front().progress={};
            omitted.rows.front().required={};omitted.rows.front().completed={};
            auto update=vaultReceipt;update.received+=std::chrono::seconds(10);update.stamp=2;
            assert(history.Accept(omitted,cold,0,observed+10,update,update.received));
            auto current=history.Current(cold,0,observed+10,ctx,update.received);
            assert(current&&current->rows.front().claimed.state==GWL_VALUE_KNOWN&&!current->rows.front().claimed.value);
            current=history.Current(cold,0,observed+20,ctx,vaultExpired);
            assert(current&&current->rows.front().claimed.state!=GWL_VALUE_KNOWN);
            history.EndDemand();
            assert(!history.Current(cold,0,observed+20,ctx,vaultExpired));
            auto display=history.Display(cold,0,observed+20,ctx.credential_generation);
            assert(display&&display->rows.size()==2&&V::IndependentComplete(*display,observed+20));
            auto prior=matching;prior.objectives.front().claimed=true;
            V::ProjectDisplay(projected,prior,display,cold,0,observed+20,true,true,[](auto&){});
            const auto& first=projected.objectives.front();
            assert(first.claimKnown&&!first.claimed&&first.progressKnown&&!first.progress_current&&first.requiredKnown);
            prior.apiObservedUs=F::PrecedenceUs;
            auto before=history.Select(display,prior);
            assert(before&&before->rows.size()==2);
            ++prior.apiObservedUs;
            auto after=history.Select(display,prior);
            assert(after&&!V::IndependentComplete(*after,observed+20));
            assert(after->rows.size()==1&&after->rows.front().claimed.state!=GWL_VALUE_KNOWN);
            ++prior.apiObservedUs;
            assert(!history.Select(display,prior));
            assert(!history.Display(otherAccount,0,observed+20,ctx.credential_generation));
            assert(!history.Display(cold,0,observed+20,ctx.credential_generation+1));
            assert(!history.Display(cold,0,V::IndependentEnd(*display,cold,0),ctx.credential_generation));
            assert(history.Accept(emptyGroup,cold,0,observed+20,newerVaultReceipt,vaultExpired));
            display=history.Display(cold,0,observed+41,ctx.credential_generation);
            V::ProjectDisplay(projected,prior,display,cold,0,observed+41,true,true,[](auto&){});
            assert(projected.verifiedEmpty&&projected.objectives.empty());
        }
        V::IndependentGroupState deadlineOwner;
        assert(deadlineOwner.Accept(*deadlines[0],cold,0,observed,vaultReceipt,vaultStart));
        auto deadlineOnly=deadlineOwner.Current(cold,0,observed,ctx,vaultStart);
        assert(deadlineOnly&&deadlineOnly->summary.membership==GWL_VAULT_MEMBERSHIP_UNKNOWN);
        V::ReconcileIndependent(projected,matching,*deadlineOnly,cold,0,observed,false,[](auto&){});
        assert(projected.objectives.empty()&&!projected.verifiedEmpty&&projected.membershipPartial&&projected.chestUnknown&&!projected.liveMembership);
        auto compatibleApi=matching;compatibleApi.meta_reward_claimed=true;
        V::ReconcileIndependent(projected,compatibleApi,*deadlineOnly,cold,0,observed,true,[](auto&){});
        assert(projected.objectives.size()==compatibleApi.objectives.size()&&projected.meta_reward_claimed&&!projected.liveMembership);
        assert(deadlineOwner.Accept(fullGroup,cold,0,observed,vaultReceipt,vaultStart));
        auto renewedDeadline=vaultReceipt;renewedDeadline.received=vaultStart+std::chrono::seconds(vaultInterval);renewedDeadline.stamp=2;
        assert(deadlineOwner.Accept(*deadlines[0],cold,0,observed+vaultInterval,renewedDeadline,renewedDeadline.received));
        auto stillFull=deadlineOwner.Current(cold,0,observed+vaultInterval,ctx,renewedDeadline.received);
        assert(stillFull&&V::IndependentComplete(*stillFull,observed+vaultInterval)&&stillFull->rows.size()==2);
        deadlineOnly=deadlineOwner.Current(cold,0,observed+20,ctx,vaultExpired);
        assert(deadlineOnly&&deadlineOnly->rows.empty()&&deadlineOnly->summary.membership==GWL_VAULT_MEMBERSHIP_UNKNOWN);
        auto changedPeriod=*deadlines[0];changedPeriod.summary.period_end_unix_ms.value+=86400000ull;
        assert(deadlineOwner.Accept(changedPeriod,cold,0,observed+20,renewedDeadline,vaultExpired));
        deadlineOnly=deadlineOwner.Current(cold,0,observed+20,ctx,vaultExpired);
        assert(deadlineOnly&&deadlineOnly->rows.empty()&&V::IndependentEnd(*deadlineOnly,cold,0)==V::IndependentEnd(changedPeriod,cold,0));
        assert(!deadlineOwner.Current(cold,0,V::IndependentEnd(changedPeriod,cold,0),ctx,vaultExpired));
        V::IndependentGroupState transitionOwner;
        assert(transitionOwner.Accept(fullGroup,cold,0,observed,vaultReceipt,vaultStart));
        assert(transitionOwner.Accept(changedPeriod,cold,0,observed+vaultInterval,renewedDeadline,renewedDeadline.received));
        auto transitioned=transitionOwner.Current(cold,0,observed+vaultInterval,ctx,renewedDeadline.received);
        assert(transitioned&&transitioned->rows.empty()&&transitioned->summary.membership==GWL_VAULT_MEMBERSHIP_UNKNOWN);
        assert(!transitionOwner.Current(cold,0,observed+40,ctx,renewedDeadline.received+std::chrono::seconds(F::LiveObservationSeconds(F::LiveReadScope::Vault))));
        // Exercise the actual display projection and named automatic schedule
        // path without legacy expected-ID admission. The API-only, Live-only
        // and mixed cases all produce the same qualified objective occurrence.
        namespace VA=AlterEgo::VaultAssist;
        namespace AA=AlterEgo::VaultAutoAlarm;
        namespace ER=AlterEgo::EventReminder;
        auto scheduledApi=matching;
        auto& scheduled=scheduledApi.objectives.front();
        scheduled.title="Defeat the Fire Elemental World Boss";scheduled.track="PvE";
        scheduled.metadataKnown=true;scheduled.progress_current=0;scheduled.claimed=false;
        auto resolveSchedule=[&](auto& o){o.title=scheduled.title;o.track=scheduled.track;o.metadataKnown=true;};
        auto noLegacy=cold;noLegacy.success[0]=observed;
        assert(!noLegacy.eligible[0]&&V::ApiDisplayCurrent(noLegacy,0,observed,false));
        auto apiCoverage=V::ProjectDisplay(projected,scheduledApi,std::nullopt,noLegacy,0,observed,true,true,resolveSchedule);
        assert(apiCoverage.admitted&&apiCoverage.complete&&!apiCoverage.liveDeadline&&V::ReminderObjective(projected.objectives.front()));
        const auto options=VA::ResolveOptions(VA::MatchRaw(scheduled.title,scheduled.track),AlterEgo::WikiEvents::Embedded());
        auto apiAlarm=VA::AutomaticOccurrence(scheduled.title,options,observed,apiCoverage.end);
        assert(apiAlarm&&apiAlarm->label=="Fire Elemental");
        assert(VA::QualifiedReminderStart(options.front(),observed)==apiAlarm->start);
        assert(!VA::AutomaticOccurrence(scheduled.title,options,observed,apiAlarm->start));
        auto nativeCoverage=V::ProjectDisplay(projected,Period{},*independent[0],cold,0,observed,false,false,resolveSchedule);
        assert(nativeCoverage.admitted&&nativeCoverage.complete&&nativeCoverage.liveDeadline&&V::ReminderObjective(projected.objectives.front()));
        auto nativeAlarm=VA::AutomaticOccurrence(projected.objectives.front().title,options,observed,nativeCoverage.end);
        assert(nativeAlarm&&nativeAlarm->start==apiAlarm->start);
        auto mixedCoverage=V::ProjectDisplay(projected,scheduledApi,*deadlines[0],noLegacy,0,observed,true,true,resolveSchedule);
        assert(mixedCoverage.admitted&&mixedCoverage.complete&&mixedCoverage.liveDeadline&&!projected.liveMembership);
        assert(projected.objectives.front().metadataKnown&&V::ReminderObjective(projected.objectives.front()));
        auto deadlineCoverage=V::ProjectDisplay(projected,Period{},*deadlines[0],cold,0,observed,false,false,resolveSchedule);
        assert(deadlineCoverage.liveDeadline&&!deadlineCoverage.admitted&&!deadlineCoverage.complete&&projected.objectives.empty());
        auto deniedCoverage=V::ProjectDisplay(projected,scheduledApi,*deadlines[0],noLegacy,0,observed,true,false,resolveSchedule);
        assert(!deniedCoverage.admitted&&deniedCoverage.liveDeadline&&!projected.objectives.empty());
        ER::State reminders;AA::Policy alarms;alarms.enabled=true;
        AA::Candidate alarm{{noLegacy.account,apiAlarm->label,scheduled.id,0,mixedCoverage.end},*apiAlarm};
        alarms.Sync(reminders,{alarm},observed,noLegacy.account,true);
        assert(reminders.Has(apiAlarm->label,apiAlarm->start));
        alarms.Sync(reminders,{},observed,noLegacy.account,deadlineCoverage.complete);
        assert(reminders.Has(apiAlarm->label,apiAlarm->start)&&!reminders.Records().front().autoAdmitted);
        alarms.Sync(reminders,{alarm},observed,noLegacy.account,true);
        assert(reminders.Records().front().autoAdmitted);
        alarms.SetSuppressed(apiAlarm->label,true);alarms.Sync(reminders,{alarm},observed,noLegacy.account,true);
        assert(!reminders.Has(apiAlarm->label,apiAlarm->start));
        // Weekly and special are independently qualified; a daily reset
        // cannot invalidate the unaffected groups.
        weeklySummary.membership=GWL_VAULT_MEMBERSHIP_COMPLETE;weeklySummary.objective_count=1;
        weeklySummary.period_end_unix_ms=weekly.period_end_unix_ms;
        auto weeklyRow=dailyRow;weeklyRow.group=GWL_VAULT_WEEKLY;weeklyRow.period_end_unix_ms=weeklySummary.period_end_unix_ms;
        independentRows={dailySummary,dailyRow,weeklySummary,weeklyRow,specialSummary,specialRow};
        cold.epochs[0]+=86400;
        independent=V::QualifiedIndependent(independentRows,cold,1797120000);
        assert(!independent[0]&&independent[1]&&independent[2]);
        auto nextWeek=cold;nextWeek.epochs[1]+=604800;
        independent=V::QualifiedIndependent(independentRows,nextWeek,1797233400);
        assert(!independent[0]&&!independent[1]&&independent[2]);
        // Owner capture: game deadline six seconds after calendar midnight.
        constexpr int64_t captureNow=1797307974, nativeEnd=1797379206;
        auto captureFence=cold;captureFence.epochs={1797292800,1797233400,0};
        auto captureSummary=dailySummary;captureSummary.period_end_unix_ms={GWL_VALUE_KNOWN,0,1797379206000ull};
        auto mining=dailyRow;mining.objective_id=128;mining.period_end_unix_ms=captureSummary.period_end_unix_ms;
        mining.required=known(15);mining.progress=known(15);mining.completed=known(1);mining.claimed=known(1);
        auto weeklyCapture=weeklySummary;weeklyCapture.period_end_unix_ms={GWL_VALUE_KNOWN,0,1797838200000ull};
        auto weeklyCaptureRow=weeklyRow;weeklyCaptureRow.period_end_unix_ms=weeklyCapture.period_end_unix_ms;
        independentRows={captureSummary,mining,weeklyCapture,weeklyCaptureRow,specialSummary,specialRow};
        auto captured=V::QualifiedIndependent(independentRows,captureFence,captureNow);
        assert(captured[0]&&captured[1]&&captured[2]&&V::IndependentEnd(*captured[0],captureFence,0)==nativeEnd);
        Period staleMining;auto staleMiningRow=previousObjective;
        staleMiningRow.id=128;staleMiningRow.progress_complete=15;staleMiningRow.progress_current=0;staleMiningRow.claimed=false;
        staleMining.objectives.push_back(staleMiningRow);
        V::ReconcileIndependent(projected,staleMining,*captured[0],captureFence,0,captureNow,true,[](auto&){});
        assert(projected.objectives.size()==1&&projected.objectives[0].progress_current==15&&projected.objectives[0].claimed);
        V::IndependentGroupState captureOwner;
        assert(captureOwner.Accept(*captured[0],captureFence,0,captureNow,vaultReceipt,vaultStart));
        auto wrongCalendar=captureFence;wrongCalendar.epochs[0]=0;
        assert(captureOwner.Current(wrongCalendar,0,captureNow,ctx,vaultStart));
        assert(!captureOwner.Current(captureFence,0,nativeEnd,ctx,vaultStart));
        auto nextNative=*captured[0];nextNative.summary.period_end_unix_ms.value+=86400000ull;
        nextNative.rows.front().period_end_unix_ms=nextNative.summary.period_end_unix_ms;
        nextNative.rows.front().progress=known(0);nextNative.rows.front().completed=known(0);nextNative.rows.front().claimed=known(0);
        assert(captureOwner.Accept(nextNative,captureFence,0,nativeEnd,vaultReceipt,vaultStart));
        auto newPeriod=captureOwner.Current(captureFence,0,nativeEnd,ctx,vaultStart);
        assert(newPeriod&&newPeriod->rows.size()==1&&newPeriod->rows.front().progress.value==0);
        auto noEnd=row;noEnd.period_end_unix_ms={};
        assert(V::Qualified({noEnd},f,observed).empty());
        auto previous=row;previous.period_end_unix_ms.value-=86400000ull;
        assert(V::Qualified({previous,weekly},f,observed).size()==1);
        auto conflict=row;conflict.objective_id=15;conflict.period_end_unix_ms.value+=1000ull;
        assert(V::Qualified({row,conflict,weekly},f,observed).size()==1);
        assert(V::Qualified({row},f,1797119999).empty());
        auto locked=f;locked.eligible={false,false,false};
        assert(V::Qualified({row,weekly},locked,observed).empty());
        auto special=row;special.group=GWL_VAULT_SPECIAL;special.period_end_unix_ms.value=1807632000000ull;
        assert(V::Qualified({special},f,observed).size()==1);
        special.period_end_unix_ms.value-=1000;
        assert(V::Qualified({special},f,observed).empty());
        {
            namespace N=AlterEgo::NativeProgress;
            const auto empty=N::ParseVault(N::Json{{"objectives",N::Json::array()}},true);
            assert(empty.verifiedEmpty&&!Period{}.verifiedEmpty);
            const N::Json objective={{"id",1},{"title","Zero"},{"track","PvE"},{"acclaim",0},{"progress_current",0},{"progress_complete",1},{"claimed",false}};
            auto measured=N::ParseVault(N::Json{{"objectives",N::Json::array({objective})}},true);
            auto sum=N::SummarizeVault(measured);assert(sum.earned==0&&sum.total==0&&sum.claimed==0&&!sum.unknownReward);
            measured.objectives[0].acclaim=INT32_MAX;measured.objectives[0].claimed=true;
            measured.objectives.push_back(measured.objectives[0]);
            measured.meta_reward_astral=INT32_MAX;measured.meta_reward_claimed=true;
            sum=N::SummarizeVault(measured);assert(sum.total==int64_t(INT32_MAX)*3&&sum.earned==sum.total);
            measured.objectives[0].rewardKnown=false;
            sum=N::SummarizeVault(measured);assert(sum.unknownReward&&sum.total==int64_t(INT32_MAX)*2);
        }
        Period period;period.meta_reward_astral=20;period.meta_progress_current=1;
        assert(VaultChest(period)==VaultChestState::Unknown);
        AlterEgo::NativeProgress::Objective o;o.id=11;o.progress_complete=10;o.progress_current=2;
        period.objectives.push_back(o);
        auto chest=period;chest.objectives.front().claimed=true;chest.meta_reward_astral=0;
        assert(!VaultClaimed(chest,true)&&VaultClaimed(chest,false));
        assert(VaultChest(chest)==VaultChestState::Unknown);
        chest.meta_progress_complete=4;assert(VaultChest(chest)==VaultChestState::Incomplete);
        chest.meta_progress_current=4;assert(VaultChest(chest)==VaultChestState::Available&&!VaultClaimed(chest,true));
        chest.meta_progress_current=5;assert(VaultChest(chest)==VaultChestState::Available);
        chest.meta_reward_claimed=true;assert(VaultChest(chest)==VaultChestState::Claimed&&VaultClaimed(chest,true));
        const auto expected=V::Expected(f,{&period,nullptr,nullptr});
        assert(expected.size()==1&&expected[0].objective_id==11&&expected[0].required==10&&expected[0].reset_unix_ms==1797120000000ull);
        assert(gwl_contract::vault_matches(row,expected[0]));
        assert(!gwl_contract::vault_matches(weekly,expected[0]));
        assert(V::Expected(locked,{&period,nullptr,nullptr}).empty());
        auto unresolved=row;unresolved.objective_id=215;unresolved.required=known(1);
        unresolved.progress=known(0);unresolved.claimed=known(0);
        std::vector<GWL_VaultRow> combined{row,unresolved};
        assert(gwl_contract::vault_reply(expected.data(),1,combined.data(),2));
        assert(!gwl_contract::vault_reply(expected.data(),1,&unresolved,1));
        auto additional=V::Qualified(combined,f,observed);
        auto copy=period;
        assert(V::AppendUnresolved(copy,GWL_VAULT_DAILY,additional,[](auto&){}));
        assert(copy.objectives.size()==2&&copy.objectives.back().id==215&&
            copy.objectives.back().progress_current==0&&copy.objectives.back().progress_complete==1&&
            !copy.objectives.back().rewardKnown&&copy.objectives.back().liveOnly);
        assert(copy.objectives.back().title=="Objective 215 - ID not resolved by API yet");
        assert(period.objectives.size()==1);
        assert(!V::AppendUnresolved(copy,GWL_VAULT_DAILY,additional,[](auto&){}));
        copy=period;
        assert(V::AppendUnresolved(copy,GWL_VAULT_DAILY,additional,[](auto& obj){
            obj.title="Resolved objective";obj.rewardKnown=true;obj.acclaim=300;
        }));
        assert(copy.objectives.back().rewardKnown&&copy.objectives.back().acclaim==300);
        Period unanchored;
        assert(!V::AppendUnresolved(unanchored,GWL_VAULT_DAILY,additional,[](auto&){}));
        auto missing=o;missing.id=12;period.objectives.push_back(missing);
        assert(V::Overlay(period,GWL_VAULT_DAILY,values));
        assert(period.objectives[0].progress_current==7&&!period.objectives[0].claimed&&period.objectives[1].progress_current==2);
        assert(period.meta_progress_current==1&&!period.meta_reward_claimed);
        assert(!V::Overlay(period,GWL_VAULT_DAILY,values));
        assert(V::Overlay(period,GWL_VAULT_WEEKLY,values)&&period.objectives[0].progress_current==9);
        auto claim=row;claim.progress=known(10);claim.claimed=known(1);
        const auto claimValues=V::Qualified({claim},f,observed);
        assert(V::Overlay(period,GWL_VAULT_DAILY,claimValues));
        assert(period.objectives[0].claimed&&period.objectives[0].progress_current==10);
        assert(!period.meta_reward_claimed&&period.meta_progress_current==1);
        auto falseClaim=claim;falseClaim.claimed=known(0);
        assert(V::Overlay(period,GWL_VAULT_DAILY,V::Qualified({falseClaim},f,observed)));
        assert(period.objectives[0].progress_current==10&&period.objectives[0].claimKnown&&!period.objectives[0].claimed);
        auto unknownClaim=claim;unknownClaim.claimed={};
        assert(!V::Overlay(period,GWL_VAULT_DAILY,V::Qualified({unknownClaim},f,observed)));
        assert(period.objectives[0].claimKnown&&!period.objectives[0].claimed);
        assert(V::Overlay(period,GWL_VAULT_DAILY,claimValues)&&period.objectives[0].claimed);
        // Controlled Daily claim: a completed unclaimed objective does not
        // advance the group counter; a qualified positive claim does.
        auto dailyCounter=period;
        dailyCounter.meta_progress_current=0;dailyCounter.meta_progress_complete=4;
        dailyCounter.objectives[0].claimed=false;
        assert(!DailyClaimProgressLowerBound(dailyCounter));
        assert(V::Overlay(dailyCounter,GWL_VAULT_DAILY,claimValues));
        assert(DailyClaimProgressLowerBound(dailyCounter)==1);
        assert(dailyCounter.meta_progress_current==0&&!dailyCounter.meta_reward_claimed);
        assert(VaultChest(dailyCounter)==VaultChestState::Incomplete);
        auto extraClaim=dailyCounter.objectives[0];extraClaim.id=99;extraClaim.liveOnly=true;
        dailyCounter.objectives.push_back(extraClaim);
        assert(DailyClaimProgressLowerBound(dailyCounter)==1);
        dailyCounter.objectives.push_back(dailyCounter.objectives[0]);
        assert(!DailyClaimProgressLowerBound(dailyCounter));
        dailyCounter.objectives.pop_back();
        dailyCounter.meta_progress_complete=1;
        assert(DailyClaimProgressLowerBound(dailyCounter)==1);
        assert(VaultChest(dailyCounter)==VaultChestState::Incomplete);
        dailyCounter.meta_progress_current=1;
        assert(!DailyClaimProgressLowerBound(dailyCounter));
        dailyCounter.meta_progress_current=0;dailyCounter.meta_reward_claimed=true;
        assert(!DailyClaimProgressLowerBound(dailyCounter));
        assert(VaultChest(dailyCounter)==VaultChestState::Claimed);
        // A current lower progress replaces the older positive claim, but
        // the legacy reply has no known claim bit: do not invent false.
        assert(V::Overlay(period,GWL_VAULT_DAILY,values));
        assert(period.objectives[0].progress_current==7&&!period.objectives[0].claimed&&!period.objectives[0].claimKnown);
        auto legacyZeroRow=row;legacyZeroRow.progress=known(0);legacyZeroRow.claimed=known(0);
        assert(V::Overlay(period,GWL_VAULT_DAILY,V::Qualified({legacyZeroRow},f,observed)));
        assert(period.objectives[0].progress_current==0&&period.objectives[0].claimKnown&&!period.objectives[0].claimed);
        assert(V::ReminderObjective(period.objectives[0]));
        assert(V::ReminderPeriodCurrent(true,V::ExpectedEnd(f,0),observed));
        assert(!V::ReminderPeriodCurrent(false,V::ExpectedEnd(f,0),observed));
        assert(!V::ReminderPeriodCurrent(true,observed,observed));
        period.objectives[0]=o;
        period.objectives[0].progress_complete=20;
        assert(!V::Overlay(period,GWL_VAULT_DAILY,values));
        period.objectives[0]=o;period.objectives.push_back(o);
        assert(!V::Overlay(period,GWL_VAULT_DAILY,values));
        auto other=f;assert(f==other);++other.epochs[0];assert(!(f==other));
        other=f;++other.success[0];assert(!(f==other));
        other=f;++other.seasonRevision;assert(!(f==other));
    }
    {
        using S=F::LiveReadScope;
        using Clock=std::chrono::steady_clock;
        using namespace std::chrono;
        using F::LiveReadDue;using F::LiveReadSeconds;using F::ArenaNetApiRemainder;
        const auto sample=Clock::time_point{}+seconds(100);
        F::LiveReadDemand d;d.eligible=true;
        for(auto scope:{S::ActiveBuild,S::ActiveEquipment}){
            assert(LiveReadDue(scope,d,{},sample));
            assert(!LiveReadDue(scope,d,sample-seconds(4),sample));
            assert(LiveReadDue(scope,d,sample-seconds(5),sample));
        }
        for(auto scope:{S::Inventory,S::SharedInventory,S::Wallet,S::Bank,S::Materials,S::Vault,S::PetCollection,S::SecondaryCollections,S::InactiveBuild,S::InactiveEquipment}){
            assert(!LiveReadDue(scope,d,{},sample));
            d.demanded=true;assert(LiveReadDue(scope,d,{},sample));
            const auto interval=LiveReadSeconds(scope);
            if(interval){assert(!LiveReadDue(scope,d,sample-seconds(interval-1),sample));assert(LiveReadDue(scope,d,sample-seconds(interval),sample));}
            else assert(!LiveReadDue(scope,d,sample-seconds(100),sample));
            d.newDemand=true;assert(LiveReadDue(scope,d,sample,sample));
            d.pending=true;assert(!LiveReadDue(scope,d,sample,sample));
            d.pending=false;d.newDemand=false;d.demanded=false;
        }
        d.demanded=true;d.newDemand=true;d.needsObservation=false;
        assert(!LiveReadDue(S::Inventory,d,sample,sample));
        assert(!LiveReadDue(S::SecondaryCollections,d,{},sample));
        d.manual=true;assert(LiveReadDue(S::Inventory,d,sample,sample));
        d.pending=true;assert(!LiveReadDue(S::Inventory,d,sample,sample));
        d.pending=false;d.eligible=false;assert(!LiveReadDue(S::Inventory,d,{},sample));
        F::ActiveConfigurationCadence configuration;
        auto due=configuration.Claim(true,true,false,sample);
        assert(due.build&&due.equipment);
        due=configuration.Claim(true,false,true,sample+seconds(2));
        assert(due.build&&!due.equipment);
        due=configuration.Claim(true,true,false,sample+seconds(5));
        assert(!due.build&&due.equipment);
        due=configuration.Claim(true,true,false,sample+seconds(7));
        assert(due.build&&!due.equipment);
        configuration={}; // exact context change resets independent pacing
        due=configuration.Claim(true,true,false,sample+seconds(7));
        assert(due.build&&due.equipment);
        assert(ArenaNetApiRemainder(15,3,0,true)==12);
        assert(ArenaNetApiRemainder(15,15,0,true)==0);
        assert(ArenaNetApiRemainder(15,15,4,true)==4);
        assert(ArenaNetApiRemainder(15,15,0,false)==15);
        assert(ArenaNetApiRemainder(1,0,8,true)==1);
        // The active watcher retains its five-second claims. Independently
        // age each positive receipt from its read completion, not its claim.
        configuration={};
        auto receipt=sample+milliseconds(80);
        assert(configuration.Claim(true,true,false,sample).build);
        for(int i=1;i<=5;++i){
            const auto next=sample+milliseconds(5800*i);
            assert(F::LiveObservationFresh(S::ActiveBuild,receipt,next));
            assert(F::LiveObservationFresh(S::ActiveEquipment,receipt,next+milliseconds(80)));
            assert(configuration.Claim(true,true,false,next).equipment);
            receipt=next+milliseconds(80);
        }
        for(auto scope:{S::ActiveBuild,S::ActiveEquipment,S::InactiveBuild,S::InactiveEquipment}){
            assert(F::LiveObservationSeconds(scope)==10);
            assert(F::LiveObservationFresh(scope,receipt,receipt+seconds(5)));
            assert(F::LiveObservationFresh(scope,receipt,receipt+milliseconds(9999)));
            assert(!F::LiveObservationFresh(scope,receipt,receipt+seconds(10)));
            assert(!F::LiveObservationFresh(scope,receipt,receipt-milliseconds(1)));
        }
        for(auto scope:{S::Inventory,S::SharedInventory,S::Wallet,S::Bank,S::Materials,S::Vault,S::PetCollection}){
            const auto interval=LiveReadSeconds(scope);
            assert(F::LiveObservationSeconds(scope)==interval+5);
            assert(F::LiveObservationFresh(scope,receipt,receipt+seconds(interval)));
            assert(!F::LiveObservationFresh(scope,receipt,receipt+seconds(interval+5)));
        }
        assert(!F::LiveObservationFresh(S::SecondaryCollections,receipt,receipt));
    }
    {
        using C=AlterEgo::LiveDemand::Cadence<F::LiveReadScope::Wallet>;
        using namespace std::chrono;
        const auto t=steady_clock::time_point{}+seconds(100);
        GWL_Context ctx{};ctx.size=sizeof(ctx);ctx.map_id=1;ctx.profession=1;
        ctx.session_generation=ctx.account_generation=ctx.character_generation=ctx.credential_generation=1;
        std::memcpy(ctx.character,"Fixture",8);
        // R4: reproduce the previous 65-second starvation signature, then
        // run the same production cadence with paced busy retry and recovery.
        using Bags=AlterEgo::LiveDemand::Cadence<F::LiveReadScope::Inventory>;
        Bags previous,corrected;
        previous.ObserveDemand(ctx,1,t);corrected.ObserveDemand(ctx,1,t);
        assert(previous.Claim(ctx,false,t)&&corrected.Claim(ctx,false,t));
        previous.Accepted(ctx,1,t);corrected.Accepted(ctx,1,t);
        for(unsigned i=1;i<=6;++i){
            previous.ObserveDemand(ctx,i+1,t+seconds(i*10));
            assert(previous.Claim(ctx,false,t+seconds(i*10)));
        }
        assert(!previous.CurrentStamp(ctx,t+seconds(65))&&previous.DemandOverdue(ctx,t+seconds(65)));
        corrected.ObserveDemand(ctx,2,t+seconds(10));
        assert(corrected.Claim(ctx,false,t+seconds(10)));
        for(int i=10;i<13;++i){
            corrected.Deferred(ctx,t+seconds(i));
            assert(!corrected.Due(ctx,false,t+seconds(i)+milliseconds(999)));
            assert(corrected.Claim(ctx,false,t+seconds(i+1)));
            assert(corrected.CurrentStamp(ctx,t+seconds(i+1))==1);
        }
        corrected.Accepted(ctx,2,t+seconds(13));
        assert(corrected.CurrentStamp(ctx,t+seconds(25))==2);
        assert(!corrected.CurrentStamp(ctx,t+seconds(28)));
        for(int i=23;i<=63;i+=10){
            assert(corrected.Claim(ctx,false,t+seconds(i)));
            corrected.Accepted(ctx,i,t+seconds(i));
            assert(corrected.CurrentStamp(ctx,t+seconds(i+10))==i);
        }
        auto zoned=ctx;zoned.map_id=2;
        assert(!corrected.CurrentStamp(zoned,t+seconds(65)));
        corrected.ObserveDemand(zoned,3,t+seconds(65));
        assert(corrected.Claim(zoned,false,t+seconds(65)));
        corrected.Deferred(zoned,t+seconds(65));
        corrected.RetireUnseen(4);
        assert(!corrected.Demanded(zoned));
        corrected.ObserveDemand(zoned,5,t+seconds(66));
        assert(corrected.Claim(zoned,false,t+seconds(66)));
        corrected.Accepted(zoned,100,t+seconds(66));
        auto switched=zoned;switched.character_generation++;
        assert(!corrected.CurrentStamp(switched,t+seconds(67)));
        // A qualified receipt is evidence independently of the number of rows.
        // Zero complete rows must neither invalidate a committed receipt nor
        // manufacture completeness for an unqualified/omitted observation.
        Bags emptyExtent;
        emptyExtent.ObserveDemand(ctx,1,t);
        assert(emptyExtent.Claim(ctx,false,t));
        assert(!emptyExtent.CurrentStamp(ctx,t));
        emptyExtent.Accepted(ctx,101,t,0);
        assert(emptyExtent.CurrentStamp(ctx,t)==101&&emptyExtent.CurrentCompleteRows(ctx,t)==0);
        emptyExtent.ObserveDemand(ctx,2,t+seconds(10));
        assert(emptyExtent.Claim(ctx,false,t+seconds(10)));
        emptyExtent.Deferred(ctx,t+seconds(10));
        assert(emptyExtent.CurrentStamp(ctx,t+seconds(14))==101);
        assert(!emptyExtent.CurrentStamp(ctx,t+seconds(15)));
        F::ActiveConfigurationCadence active;
        auto first=active.Claim(true,true,false,t);assert(first.build&&first.equipment);
        active.Deferred(true,t);auto paced=active.Claim(true,true,false,t+seconds(1));
        assert(paced.build&&!paced.equipment);
        C wallet;
        const auto old=wallet.ObserveDemand(ctx,10);
        assert(old&&wallet.DemandCurrent(ctx,old)&&wallet.Claim(ctx,false,t));
        wallet.Accepted(ctx,123,t);
        assert(wallet.ObserveDemand(ctx,10)==old);
        assert(wallet.ObserveDemand(ctx,11)==old);
        wallet.RetireUnseen(11);
        assert(wallet.DemandCurrent(ctx,old)&&!wallet.Due(ctx,false,t+seconds(1)));
        wallet.RetireUnseen(12);
        assert(!wallet.DemandCurrent(ctx,old));
        // Retirement cancels work, not an already committed valid receipt.
        assert(wallet.Current(ctx,123,t+seconds(1)));
        const auto next=wallet.ObserveDemand(ctx,13);
        assert(next&&next!=old&&!wallet.DemandCurrent(ctx,old));
        assert(wallet.DemandCurrent(ctx,next)&&wallet.Due(ctx,false,t+seconds(1)));
        auto changed=ctx;++changed.character_generation;
        const auto replacement=wallet.ObserveDemand(changed,13);
        assert(replacement!=next&&!wallet.DemandCurrent(ctx,next));
        wallet.RetireUnseen(14);
        assert(wallet.Claim(changed,true,t+seconds(2))); // explicit manual path
        assert(!wallet.CurrentStamp(changed,t+seconds(2)));
        wallet.Accepted(changed,124,t+seconds(2)+milliseconds(80));
        const auto refresh=t+seconds(12)+milliseconds(700);
        assert(wallet.Claim(changed,false,refresh));
        assert(wallet.Current(changed,124,refresh+milliseconds(80)));
        // A failed attempt does not restamp retained storage. A pending worker
        // cannot extend its receipt past the original hard age limit.
        assert(wallet.Current(changed,124,t+seconds(17)));
        assert(!wallet.CurrentStamp(changed,t+seconds(17)+milliseconds(80)));
        assert(!wallet.CurrentStamp(ctx,refresh));
        // A delayed publication uses the original successful read completion.
        wallet.Accepted(changed,125,refresh+milliseconds(80));
        assert(wallet.Current(changed,125,refresh+seconds(15)));
        assert(!wallet.CurrentStamp(changed,refresh+seconds(15)+milliseconds(80)));
        wallet.Accepted(changed,126,refresh-milliseconds(1)); // invalid read clock
        assert(wallet.Current(changed,125,refresh+seconds(1)));
    }
    {
        // The actual render-frame and queued-dispatch policies are independent
        // of wall-clock expiry and do not retire the background watchers.
        using namespace AlterEgo::Live;
        using namespace std::chrono;
        ConfigurationFrameVisibility frame;
        ConfigurationDemand builds,gear;
        const auto t=ConfigurationDemand::Clock::time_point{}+seconds(100);
        GWL_Context ctx{};ctx.size=sizeof(ctx);ctx.map_id=1;ctx.profession=1;
        ctx.session_generation=ctx.account_generation=ctx.character_generation=ctx.credential_generation=1;
        std::memcpy(ctx.character,"Fixture",8);
        frame.Begin();
        assert(builds.Renew(2,ctx,1,t)&&gear.Renew(3,ctx,1,t));
        frame.buildSeen=frame.equipmentSeen=true;
        auto retired=frame.End(true);
        assert(!retired.build&&!retired.equipment);
        const auto oldGear=gear.Issue(true,ctx,1,t),oldBuild=builds.Issue(true,ctx,1,t);
        assert(gear.Revalidate(oldGear,ctx,1,t).Scope()==GWL_CONFIGURATION_ALL);
        frame.Begin();frame.buildSeen=true;
        retired=frame.End(true);
        assert(!retired.build&&retired.equipment&&gear.Cancel());
        assert(gear.Revalidate(oldGear,ctx,1,t).Scope()==GWL_CONFIGURATION_ACTIVE);
        assert(builds.Revalidate(oldBuild,ctx,1,t).Scope()==GWL_CONFIGURATION_ALL);
        // Reopening the same tab inside the old two-second lease cannot admit
        // work issued for the retired interval.
        frame.Begin();frame.equipmentSeen=true;
        assert(gear.Renew(3,ctx,1,t+milliseconds(1)));
        const auto newGear=gear.Issue(true,ctx,1,t+milliseconds(1));
        assert(newGear.generation!=oldGear.generation);
        assert(gear.Revalidate(oldGear,ctx,1,t+milliseconds(1)).tab==0);
        assert(gear.Revalidate(newGear,ctx,1,t+milliseconds(1)).tab==3);
        retired=frame.End(false);
        assert(retired.build&&retired.equipment);
        assert(builds.Cancel()&&gear.Cancel());
        frame.Begin();retired=frame.End(false);
        assert(!retired.build&&!retired.equipment);
        gear.Renew(3,ctx,1,t);
        const auto issued=gear.Issue(true,ctx,1,t);
        auto changed=ctx;++changed.character_generation;
        assert(gear.Revalidate(issued,changed,1,t).tab==0);
        assert(gear.Revalidate(issued,ctx,2,t).tab==0);
        assert(gear.Revalidate(issued,ctx,1,t+seconds(2)).tab==0);
        assert(gear.Issue(false,ctx,1,t).Scope()==GWL_CONFIGURATION_ACTIVE);
    }
    assert(F::ObjectiveMinutes()==15);
    F::SetObjectiveMinutes(20);assert(F::ObjectiveSeconds()==1200);
    F::SetObjectiveMinutes(15);
    assert(F::Due(now-900,0,now,900));
    assert(!F::Due(now-900,now-1,now,900));
    assert(F::Due(now-900,now-1,now,900,true));
    assert(F::Due(now-10,0,now,900,false,now-5));
    assert(!F::Due(now-900,0,now,900,false,0,30));
    assert(F::Due(now-930,0,now,900,false,0,30));
    assert(F::Offset("account/vault/0")<=45);
    {
        namespace P=AlterEgo::AutoRefreshPolicy;
        const auto oldEnabled=P::PreferenceEnabled();const auto oldAccount=P::AccountAvailable();const auto oldMask=P::GetMask();
        P::SetAccountAvailable(false);P::SetEnabled(false);P::SetMask(P::AllMask);
        assert(!P::Enabled(P::Dataset::Bags)&&P::LiveIncluded(P::Dataset::Bags));
        P::SetIncluded(P::Dataset::Bags,false);assert(!P::LiveIncluded(P::Dataset::Bags));
        P::SetAccountAvailable(true);P::SetEnabled(true);P::SetMask(P::AllMask);
        {
            bool outstanding=true;
            const P::BeforeSend narrow([&]{return outstanding;});
            assert(P::BeforeSend::Needed());
            outstanding=false;
            {const P::BeforeSend manual([]{return true;});assert(P::BeforeSend::Needed());}
            assert(!P::BeforeSend::Needed()&&narrow.Retired());
            const P::Admission queued;
            const P::Dispatch owner(queued,false,P::Dataset::Vault);
            assert(P::Dispatch::Allowed());
            P::SetIncluded(P::Dataset::Vault,false);
            P::SetIncluded(P::Dataset::Vault,true);
            assert(!P::Dispatch::Allowed(true)&&queued.Allows(P::Dataset::Characters));
            P::SetEnabled(false);
            {const P::Dispatch fullSync(queued,true);assert(P::Dispatch::Allowed());}
            P::SetEnabled(true);
            assert(!queued.Allows(P::Dataset::Characters)&&!P::Dispatch::Allowed());
            const P::Admission fresh;
            assert(fresh.Allows(P::Dataset::Vault));
        }
        P::RetryIntent automatic,manual{true};
        assert(automatic.Allowed(true,P::Dataset::Vault));
        assert(!automatic.Allowed(false,P::Dataset::Vault));
        assert(!manual.Allowed(false,P::Dataset::Vault));
        P::SetEnabled(false);
        assert(!automatic.Allowed(true,P::Dataset::Vault));
        assert(manual.Allowed(true,P::Dataset::Vault));
        manual.EndDemand();
        assert(!manual.Allowed(true,P::Dataset::Vault)); // reopen is ordinary eligibility
        P::SetEnabled(true);P::SetIncluded(P::Dataset::Vault,false);
        assert(!automatic.Allowed(true,P::Dataset::Vault));
        manual.manual=true;assert(manual.Allowed(true,P::Dataset::Vault));
        P::SetIncluded(P::Dataset::Vault,true);
        manual.EndDemand();assert(manual.Allowed(true,P::Dataset::Vault));
        P::SetEnabled(oldEnabled);P::SetAccountAvailable(oldAccount);P::SetMask(oldMask);
    }
    // Ordinary retry is independent of the eligibility predicate. A newer
    // confirmed success supersedes the failed attempt; equal seconds are
    // conservative until the owner clears its attempt on success.
    assert(F::RetryUntil(now-1000,now-899,now)==now+1);
    assert(!F::RetryUntil(now-1000,now-900,now));
    assert(!F::RetryUntil(now-10,now-11,now));
    assert(F::RetryUntil(now-10,now-10,now)==now+890);
    assert(!F::RetryUntil(0,now+1,now));
    assert(!F::RetryUntil(0,now-1,now,F::FailureSeconds,true));
    assert(F::Due(now-10,now-11,now,900,false,now-5));
    assert(!F::Due(now-10,now-10,now,900,false,now-5));
    assert(F::TimedEligibility(now-1800,0,now,1800).due);
    assert(!F::TimedEligibility(now-1799,0,now,1800).due);
    assert(F::TimedEligibility(now-1799,0,now,1800).at==now+1);
    assert(F::TimedEligibility(now+1,0,now,1800).due);
    assert(F::TimedEligibility(0,now-899,now,1800).reason==F::WaitReason::Retry);
    for(const auto interval:{600,900,1800})for(const auto age:{0,599,600,900,1800,90000})
        for(const auto offset:{0,30})for(const auto attempt:{int64_t(0),int64_t(now-10)}){
            const auto success=now-age;
            assert(F::Due(success,attempt,now,interval,false,0,offset)==
                F::TimedEligibility(success,attempt,now,interval,false,0,offset).due);
        }
    assert(!F::TimedFresh(now+1,now,900)&&!F::TimedFresh(0,now,900));
    assert(!F::TimedFresh(now-1800,now,1800));
    assert(F::TimedEligibility(now-1800,0,now,1800,false,0,30).reason==F::WaitReason::Stagger);
    assert(F::TimedEligibility(now-10,0,now,1800,false,now-5,30).due);
    assert(F::TimedEligibility(now-900,now-10,now,F::SkinOwnershipSeconds,true).due);
    assert(!F::TimedEligibility(now-900,now-10,now,F::SkinOwnershipSeconds).due);
    assert(F::InventorySeconds("Wallet")==600&&F::InventorySeconds("Delivery box")==600);
    for(const auto* scope:F::AccountStorageScopes){
        const auto interval=std::string(scope)=="Legendary Armory"?1800:600;
        assert(F::ActivitySeconds(true,scope)==interval&&F::InventorySeconds(scope)==interval);
        assert(F::ActiveEligibility(now-interval,0,now,now,interval,45).due);
        assert(!F::ActiveEligibility(now-interval,now-1,now,now,interval,45).due);
    }
    for(const auto* scope:{"Bags","Equipment"})
        assert(F::InventorySeconds(scope)==F::ActivitySeconds(false,scope));
    {
        namespace R=AlterEgo::RefreshStatus;
        R::Scope current;current.success=now-60;current.fresh=true;current.automatic=true;
        R::Scope stale=current;stale.success=now-1800;stale.fresh=false;
        stale.eligibility={F::WaitReason::Due,now,true};
        assert(R::Project(stale,now)==R::Kind::Due);
        stale.access=R::Access::Denied;
        assert(R::Project(stale,now)==R::Kind::Denied);
        assert(R::Describe(stale,now).find("Refresh due")==std::string::npos);
        stale.access=R::Access::Unverified;assert(R::Project(stale,now)==R::Kind::Unverified);
        stale.access=R::Access::NoAPI;assert(R::Project(stale,now)==R::Kind::NoAPI);
        stale.access=R::Access::Allowed;stale.automatic=false;
        assert(R::Project(stale,now)==R::Kind::Disabled);
        stale.automatic=true;stale.demandAllowed=false;
        assert(R::Project(stale,now)==R::Kind::Scheduled);
        assert(R::Describe(stale,now).find("Refresh due")==std::string::npos);
        stale.demandAllowed=true;stale.failed=true;stale.error="Invalid response";
        stale.eligibility={F::WaitReason::Retry,now+30,false};
        assert(R::Project(stale,now)==R::Kind::Failed);
        stale.error="HTTP 503";assert(R::Project(stale,now)==R::Kind::Retry);
        stale.phase=R::Phase::Queued;assert(R::Project(stale,now)==R::Kind::Queued);
        stale.phase=R::Phase::Working;assert(R::Project(stale,now)==R::Kind::Working);
        stale.phase=R::Phase::Idle;R::Aggregate all;all.Add(current,now);all.Add(stale,now);
        assert(all.Timestamp()==now-1800&&all.Status()==R::Kind::Retry&&all.retryAt==now+30);
        assert(all.newest==current.success&&all.oldest==stale.success);
        assert(R::CoverageLabel(all,now)=="Oldest 30m ago");
        assert(R::CoverageDetails(all,now).find("Oldest retained retrieval: 30m ago")!=std::string::npos);
        R::Scope missing;all.Add(missing,now);assert(all.Timestamp()==0);
        assert(R::CoverageLabel(all,now)=="Incomplete retrieval"&&all.newest==current.success);
        assert(R::CoverageDetails(all,now).find("Complete retrieval not confirmed")!=std::string::npos);
        assert(R::OldestGroupRetrieval(all,now)=="; oldest retained: 30m ago (incomplete)");
        R::Aggregate ready;R::Scope offline=current;offline.success=now-38*60;
        ready.Add(offline,now);ready.Add(current,now);
        assert(ready.Timestamp()==offline.success&&ready.newest==current.success);
        assert(R::CoverageLabel(ready,now)=="All scopes current");
        assert(R::OldestGroupRetrieval(ready,now)=="; oldest retained: 38m ago");
        assert(R::FreshnessLabel(ready)=="Up to date");
        const auto storage=ready;
        const auto retainedRow=R::GroupRow("Storage",storage,now);
        assert(retainedRow.value=="Oldest 38m ago"&&retainedRow.tone==R::Tone::Normal);
        R::Aggregate partialStorage=storage;partialStorage.Add(R::Scope{},now);
        assert(partialStorage.failed==0&&partialStorage.missing&&partialStorage.confirmed==storage.confirmed);
        assert(R::GroupRow("Storage",partialStorage,now).value=="Incomplete data");
        assert(R::IndependentActivity(storage.Status(),true,false)==R::Kind::Working);
        assert(R::IndependentActivity(storage.Status(),false,true)==R::Kind::Queued);
        assert(R::IndependentActivity(storage.Status(),false,false)==R::Kind::Ready);
        assert(R::FreshnessLabel(storage)=="Up to date"&&storage.count==ready.count&&storage.Timestamp()==ready.Timestamp());
        assert(R::IndependentActivity(R::Kind::Failed,true,false)==R::Kind::Failed);
        assert(R::IndependentActivity(R::Kind::NoAPI,false,true)==R::Kind::NoAPI);
        auto ownership=R::TimedScope(now-60,0,now,F::SkinOwnershipSeconds,true);
        R::Aggregate required;required.Add(ownership,now);
        auto optional=R::TimedScope(0,0,now,F::BrowseSeconds,true);
        assert(R::FreshnessLabel(required)=="Up to date"&&R::IndependentActivity(required.Status(),false,false)==R::Kind::Ready);
        optional.failed=true;optional.error="HTTP 503";optional.eligibility={F::WaitReason::Retry,now+30,false};
        assert(R::ScopeActivityRow("Optional",optional,now).value.find("Retry in")!=std::string::npos);
        assert(R::FreshnessLabel(required)=="Up to date"&&required.failed==0);
        optional.phase=R::Phase::Working;
        assert(R::ScopeActivityRow("Optional",optional,now).value.find("prior refresh failed")!=std::string::npos);
        assert(R::IndependentActivity(required.Status(),true,false)==R::Kind::Working);
        // Per-ID optional activity does not borrow unrelated owner errors,
        // and an active claim does not hide the retained failure/cooldown.
        R::Aggregate scoped;
        scoped.Add(R::IdScope(now-60,now,900,true,true,true,30,"HTTP 503"),now);
        scoped.Add(R::IdScope(0,now,900,true,false,false,0,"HTTP 503"),now);
        assert(scoped.confirmed==1&&scoped.failed==1&&scoped.queued==1&&scoped.retryDeadline==now+30);
        assert(R::AggregateActivityRow("Scoped",scoped,now).value.find("1 failed")!=std::string::npos);
        assert(R::AggregateActivityRow("Scoped",scoped,now).value.find("retry eligible")!=std::string::npos);
        assert(R::FreshnessLabel(required)=="Up to date");
        R::Aggregate mergedIds;mergedIds.Merge(scoped);assert(mergedIds.retryDeadline==now+30);
        auto receipt=R::NewReceipt();auto unrelated=R::NewReceipt();
        R::Finish(unrelated,true);assert(receipt->load()==R::Completion::Pending);
        R::Finish(receipt,false);assert(receipt->load()==R::Completion::NoUpdate);
        R::Finish(receipt,true);assert(receipt->load()==R::Completion::NoUpdate);
        auto working=current;working.phase=R::Phase::Working;
        R::Aggregate active;active.Add(working,now);
        assert(active.Status()==R::Kind::Working&&R::FreshnessLabel(active)=="Up to date");
        assert(R::CoverageLabel(active,now)=="All scopes current");
        {
            const auto due=F::Eligibility{F::WaitReason::Due,now,true};
            const auto paced=F::PaceDeferred(due,now+5,now);
            assert(!paced.due&&paced.reason==F::WaitReason::Stagger&&paced.at==now+5);
            assert(F::PaceDeferred(due,now+5,now,true).due);
            assert(F::PaceDeferred(due,now+5,now+5).due);
            const auto retry=F::Eligibility{F::WaitReason::Retry,now+3,false};
            assert(F::PaceDeferred(retry,now+5,now).at==retry.at);
        }
        working.phase=R::Phase::Idle;working.failed=true;
        R::Aggregate failedFresh;failedFresh.Add(working,now);
        assert(failedFresh.failed==1&&R::FreshnessLabel(failedFresh)=="Up to date");
        assert(R::CoverageLabel(failedFresh,now)=="All scopes current");
        assert(std::string(R::RetainedWarning(current,now)).empty());
        auto pending=current;pending.phase=R::Phase::Working;
        assert(std::string(R::RetainedWarning(pending,now)).empty());
        assert(std::string(R::RetainedWarning(working,now))=="Refresh failed (cached data retained)");
        auto newer=working;newer.success=now;newer.attempt=now;newer.error="HTTP 503";
        const auto combined=R::WithActivityOutcome(current,newer);
        assert(combined.success==current.success&&combined.fresh&&combined.failed&&combined.error=="HTTP 503");
        auto unavailable=current;unavailable.success=0;unavailable.fresh=false;
        const auto waiting=R::WithActivityOutcome(unavailable,newer);
        assert(waiting.success==0&&!waiting.fresh&&waiting.failed);
        assert(std::string(R::RetainedWarning(waiting,now))=="Unverified data");
        auto denied=current;denied.access=R::Access::Denied;
        assert(std::string(R::RetainedWarning(denied,now))=="Missing permission");
        R::Aggregate mixed; mixed.Merge(active);mixed.Add(missing,now);
        assert(R::FreshnessLabel(mixed)=="Incomplete data"&&mixed.confirmed==1&&mixed.count==2);
        assert(R::FreshnessLabel(all)=="Incomplete data");
        assert(R::ScopeRow("Builds",current,now).value=="1m ago");
        // Explicit lead-authorized correction: the previous Ready assertion
        // concealed overdue and never-retrieved data in ordinary footers.
        using K=R::Kind;
        const std::pair<K,const char*> activityLabels[]={{K::Ready,"Ready"},{K::NoData,"Not retrieved"},
            {K::NoScopes,"No scopes"},{K::Due,"Refresh due"},{K::Scheduled,"Scheduled"},{K::Sync,"Awaiting sync"},
            {K::Disabled,"Auto-refresh off"},{K::Retry,"Retry pending"},{K::Failed,"Refresh failed"},
            {K::NoAPI,"API unavailable"},{K::Unverified,"Unverified"},{K::Denied,"Permission denied"},
            {K::Queued,"Queued"},{K::Working,"Refreshing"},{K::Complete,"Complete"}};
        for(const auto& [kind,label]:activityLabels)assert(R::ActivityLabel(kind)==label);
        assert(R::ActivityLabel(K::Retry,now,now+31)=="Retry in 0m 31s");
        {
            using S=R::ActivityState;
            R::FooterActivity footer;
            footer.SetAccount("one",1);
            assert(footer.Observe(1,1,0,S::Waiting,"Awaiting sync").label=="Awaiting sync");
            assert(footer.Observe(1,2,1,S::Working,"Refreshing").state==S::Waiting);
            assert(footer.Observe(1,3,2.99,S::Working,"Refreshing").label=="Awaiting sync");
            assert(footer.Observe(1,4,3,S::Waiting,"Awaiting sync").state==S::Waiting);
            assert(footer.Observe(1,5,4,S::Working,"Refreshing").state==S::Waiting);
            assert(footer.Observe(1,6,5,S::Working,"Queued").state==S::Waiting);
            assert(footer.Observe(1,7,6,S::Working,"Queued").state==S::Waiting);
            assert(footer.Observe(1,8,7,S::Working,"Queued").label=="Queued");
            for(int i=0;i<4;++i){
                const auto retry=R::ActivityLabel(K::Retry,now+i,now+31);
                const auto& visible=footer.Observe(1,9+i,8+i,S::Waiting,retry.c_str());
                assert(visible.label==(i<2?"Queued":retry));
            }
            // Changing footer, returning after a hidden frame or changing
            // account scope must immediately paint the new initial sample.
            assert(footer.Observe(2,13,12,S::Ready,"Ready").state==S::Ready);
            assert(footer.Observe(2,15,13,S::Error,"Refresh failed").state==S::Error);
            footer.SetAccount("two",1);
            assert(footer.Observe(2,16,14,S::Ready,"Scheduled").label=="Scheduled");
            footer.SetAccount("two",2);
            assert(footer.Observe(2,17,15,S::Ready,"Ready").label=="Ready");
        }
        assert(R::Label(K::Retry,now,now+31)=="Retry in 1m"&&R::Label(K::Retry)=="Retry cooldown");
        assert(R::Label(K::Disabled)=="Auto disabled"&&R::Label(K::Failed)=="Failed"&&R::Label(K::NoAPI)=="No API");
        auto never=R::Scope{};never.automatic=true;
        assert(R::ActivityLabel(R::Project(never,now))=="Not retrieved");
        assert(R::ScopeActivityRow("Never",never,now).value=="Not retrieved");
        assert(R::ActivityLabel(R::Project(R::TimedScope(0,0,now,600,true),now))=="Refresh due");
        assert(R::AvailabilityActivityRow("Map",true,false,false,true,0,now).value=="Available");
        assert(R::AvailabilityActivityRow("Map",false,false,false,true,0,now).value=="Missing; Refresh due");
        const auto mapFailed=R::AvailabilityActivityRow("Map",true,false,true,true,now+30,now,"HTTP 503");
        assert(mapFailed.tone==R::Tone::Warning&&mapFailed.value.find("Available; Retry in")==0);
        const auto deferredMap=R::AvailabilityActivityRow("Map",false,false,false,true,now+30,now);
        assert(deferredMap.tone==R::Tone::Normal&&deferredMap.value=="Missing; Scheduled; eligible in 0m 30s");
        auto pacedFailure=R::TimedScope(now-1000,0,now,600,true);pacedFailure.failed=true;
        pacedFailure.error="Incomplete category coverage";pacedFailure.eligibility={F::WaitReason::Stagger,now+30,false};
        assert(R::ScopeActivityRow("Groups",pacedFailure,now).value=="Refresh failed; eligible in 0m 30s; Incomplete category coverage");
        assert(R::AvailabilityActivityRow("Map",true,true,true,true,now+30,now,"HTTP 503").value.find("Available; Refreshing; prior refresh failed")==0);
        assert(R::AvailabilityActivityRow("Map",true,false,false,false,0,now).value=="Available");
        R::Scope timed=current;timed.eligibility={F::WaitReason::Current,now+60,false};
        R::Aggregate eligible;eligible.Add(timed,now);
        assert(eligible.nextEligible==now+60&&eligible.automatic==1);
        assert(R::ActivityRows(eligible,now,true).size()==2);
        assert(R::CompactIssue("  HTTP 429\n  Retry later\t")=="HTTP 429 Retry later");
        assert(R::CompactIssue(std::string(180,'x')).size()==120);
        assert(R::CompactIssue("").empty());
        R::Scope issue=timed;issue.failed=true;issue.error="HTTP 429";
        R::Aggregate exception;exception.Add(issue,now);
        R::Aggregate merged;merged.Merge(exception);
        assert(merged.firstError=="HTTP 429"&&merged.failed==1);
        timed.demandAllowed=false;R::Aggregate excluded;excluded.Add(timed,now);
        assert(!excluded.nextEligible);
        timed.demandAllowed=true;timed.periodComplete=true;R::Aggregate claimed;claimed.Add(timed,now);
        assert(!claimed.nextEligible);
        assert(R::ScopeRow("Weekly",timed,now).value=="Complete");
        assert(R::GroupRow("Bank",eligible,now).value=="1m ago");
        R::Aggregate none;assert(none.Status()==R::Kind::NoScopes&&none.Timestamp()==0);
        R::Scope future=current;future.success=now+1;future.fresh=false;
        R::Aggregate invalid;invalid.Add(future,now);assert(!invalid.Timestamp()&&!invalid.newest&&!invalid.oldest);
        assert(R::CoverageLabel(invalid,now)=="Not retrieved");
        assert(R::CoverageLabel(none,now)=="No retrieval scopes"&&R::OldestGroupRetrieval(none,now).empty());
        R::CharacterBatch batch;R::CharacterKey a{"account-a","Hero"},b{"account-b","Hero"};
        batch.Queue(a,1,3);batch.Queue(b,2,3);
        assert(batch.Get(a,1).phase==R::Phase::Queued&&batch.Get(a,2).phase==R::Phase::Idle);
        batch.Start(a,1,3);batch.Activate(a,2);
        assert(batch.Get(a,1).phase==R::Phase::Working&&batch.Get(a,1).active==2);
        batch.Finish(a,1,now);assert(batch.Get(a,1).verified==1&&batch.Get(a,1).failed==2);
        assert(batch.Get(a,1).phase==R::Phase::Idle&&batch.Get(a,1).active==0);
        assert(batch.Get(b,2).phase==R::Phase::Queued);
        batch.Stop(now,"Cancelled");assert(batch.Get(b,2).requested==0&&batch.Get(a,1).verified==1);
        R::WorkPhases<std::pair<uint64_t,R::CharacterKey>> shared;
        const auto epochA=std::make_pair(uint64_t(1),a),epochB=std::make_pair(uint64_t(2),a);
        shared.Queue(epochA);shared.Queue(epochA);shared.Queue(epochB);
        shared.Start(epochA);assert(shared.Get(epochA)==R::Phase::Working&&shared.Get(epochB)==R::Phase::Queued);
        shared.Finish(epochA,R::Phase::Working);assert(shared.Get(epochA)==R::Phase::Queued);
        shared.Finish(epochA,R::Phase::Queued);assert(shared.Get(epochA)==R::Phase::Idle&&shared.Get(epochB)==R::Phase::Queued);
        shared.Start(epochB);shared.Finish(epochB,R::Phase::Working);assert(shared.Get(epochB)==R::Phase::Idle);
        batch.Start(b,2,4);batch.Stop(now+1,"Cancelled");
        assert(batch.Get(b,2).phase==R::Phase::Idle&&batch.Get(b,2).failed==4&&batch.Get(b,1).requested==0);
    }
    assert(F::CharacterDue(false,0,now-100000,now-90000,0,now));
    assert(F::CharacterDue(true,now-10,now,now-100000,0,now));
    static_assert(F::CharacterSeconds==600);
    assert(F::CharacterDue(true,now-599,now,0,0,now));
    assert(F::CharacterDue(true,now-600,now,0,0,now));
    assert(F::CharacterDue(true,now-1,now,0,0,now,false,true));
    assert(F::CharacterDue(true,now-600,now,now-100000,0,now));
    assert(F::CharacterDue(true,now-10,now,now-100000,0,now,true));
    static_assert(F::LogoutGraceSeconds==600);
    assert(F::CharacterDue(false,0,now-600,now-1000,0,now));
    assert(!F::CharacterDue(false,0,now-599,now-1000,0,now));
    assert(!F::CharacterDue(false,0,now-599,0,0,now)); // even a missing offline snapshot waits
    assert(F::CharacterDue(false,0,0,0,0,now)); // never observed; initial retrieval
    assert(F::CharacterDue(false,0,now-10,now-1000,0,now,false,true)); // explicit refresh
    assert(!F::CanReconcileLogout(now-599,now));
    assert(F::CanReconcileLogout(now-600,now));
    // An early manual success must not suppress the final eligible fetch.
    assert(F::CharacterDue(false,0,now-600,now-300,0,now,false,false,now-1000));
    assert(!F::CharacterDue(false,0,now-600,now-300,0,now,false,false,now-600));
    assert(!F::CharacterDue(false,0,now-600,now-1000,now-10,now));
    namespace A=AlterEgo::CharacterActivity;
    A::Tracker tracker;const A::Key key{"account-a","Reaper"},other{"account-b","Reaper"};
    A::Tracker logins;
    assert(logins.ImportLogin(key,now-100));
    assert(!logins.ImportLogin(key,now-200));
    assert(logins.LastSeen(key)==0); // migration cannot fabricate freshness activity
    assert(logins.LastLogin(other)==0);
    assert(A::LoginBefore(now,now-100,true)&&A::LoginBefore(now-100,now,false));
    assert(A::LoginBefore(now,0,true)&&A::LoginBefore(now,0,false));
    assert(!A::LoginBefore(0,now,true)&&!A::LoginBefore(0,0,false));
    auto revision=logins.LoginRevision();
    logins.Observe(key.first,key.second,34,true,now);
    assert(logins.LastLogin(key)==now&&logins.LoginRevision()!=revision);
    revision=logins.LoginRevision();
    logins.Observe(key.first,key.second,35,true,now+1);
    assert(logins.LoginRevision()==revision);
    logins.Observe(key.first,key.second,35,false,now+2);
    logins.Observe(key.first,key.second,35,false,now+14);
    assert(logins.LoginRevision()==revision);
    logins.Observe(key.first,key.second,35,true,now+15);
    assert(logins.LastLogin(key)==now+15&&logins.LoginRevision()!=revision);
    A::Tracker loginReload;loginReload.Restore(logins.Capture());
    assert(loginReload.LastLogin(key)==now+15&&loginReload.ActiveKey().first.empty());
    tracker.Observe(key.first,key.second,34,true,now);
    assert(tracker.Due(key,"Bags",0,0,now+1));
    assert(tracker.Due(key,"Bags",0,0,now+600));
    assert(tracker.Due(key,"Bags",0,0,now+1,false,true));
    assert(tracker.Due({key.first,{}}, "Bank",0,0,now+1,false));
    // The account-scoped policy drives both freshness labels and eligibility.
    // Ordinary recurring requests retain their independent deterministic spread.
    {
        A::Tracker storage;
        const A::Key account{key.first,{}};
        storage.Observe(key.first,key.second,34,true,now);
        std::set<int64_t> offsets;
        for(const auto* scope:{"Bank","Shared inventory","Materials","Legendary Armory"}){
            const auto interval=std::string(scope)=="Legendary Armory"?1800:600;
            const auto offset=F::Offset(account.first+"//"+scope);
            if(interval==600)offsets.insert(offset);
            assert(F::ActivitySeconds(true,scope)==interval);
            assert(storage.Due(account,scope,0,0,now+1,false)); // first retrieval unchanged
            // Login must not renew yesterday's verified shared storage or
            // postpone an already-due request; failure cooldown still wins.
            const auto old=now-86400;
            const auto stale=storage.Inspect(account,scope,old,now+1,false);
            assert(!stale.fresh&&stale.eligibility.due&&stale.eligibility.reason==F::WaitReason::Due);
            assert(!storage.Due(account,scope,old,now,now+1,false));
            const auto recent=now-interval+100;
            assert(storage.Fresh(account,scope,recent,now+1,false));
            assert(storage.Eligible(account,scope,recent,0,now+1,false).at==recent+interval+offset);
            assert(!storage.Fresh(account,scope,recent,now+100,false));
            const A::Key otherAccount{"account-b",{}};
            assert(!storage.Fresh(otherAccount,scope,old,now+1,false));
            assert(storage.Due(otherAccount,scope,old,0,now+1,false));
            assert(storage.Fresh(account,scope,now,now+interval-1,false));
            assert(!storage.Fresh(account,scope,now,now+interval,false));
            const auto eligible=storage.Eligible(account,scope,now,0,now+interval,false);
            assert(eligible.at==now+interval+offset);
            assert(!storage.Due(account,scope,now,0,now+interval+offset-1,false));
            assert(storage.Due(account,scope,now,0,now+interval+offset,false));
            assert(!storage.Due(account,scope,now,now+interval+offset,now+interval+offset+1,false));
            assert(storage.Due(account,scope,now,now+interval+offset,now+interval+offset+1,false,true));
        }
        assert(offsets.size()>1); // sample account does not schedule all three together
        storage.Observe(key.first,"Another",34,true,now+100);
        assert(storage.Eligible(account,"Bank",now,0,now+101,false).at==now+600+F::Offset(account.first+"//Bank"));
        storage.Finish(now+200);
        for(const auto* scope:{"Bank","Shared inventory","Materials","Legendary Armory"}){
            assert(!storage.Due(account,scope,now,0,now+799,false));
            assert(storage.Due(account,scope,now,0,now+800,false));
            const auto ticket=storage.Begin(account,scope,now+800);
            storage.Success(account,scope,ticket,now+801);
            assert(!storage.Fresh(account,scope,now+801,now+99999,false));
            assert(storage.Due(account,scope,now+801,0,now+99999,false));
        }
    }
    assert(tracker.Due(key,"Bags",now-90000,0,now+10));
    assert(tracker.Due(key,"Bags",now-90000,0,now+646));
    assert(!tracker.Fresh(other,"Bags",now-90000,now+646));
    tracker.Observe(key.first,key.second,35,true,now+20);
    assert(!tracker.Due(key,"Character",now-100,0,now+27));
    assert(tracker.Due(key,"Character",now-100,0,now+28));
    assert(!tracker.Due(key,"Bags",now-100,0,now+28,false));
    tracker.Observe(key.first,key.second,35,false,now+40);
    tracker.Observe(key.first,key.second,35,true,now+45); // transient map load
    assert(tracker.ActiveKey()==key);
    tracker.Observe(key.first,key.second,35,false,now+60);
    tracker.Observe(key.first,key.second,35,false,now+72);
    assert(tracker.ActiveKey().first.empty());
    assert(!tracker.Due(key,"Bags",now-100,0,now+659));
    auto early=tracker.Begin(key,"Bags",now+300);
    tracker.Success(key,"Bags",early,now+301);
    assert(!tracker.Fresh(key,"Bags",now+301,now+660));
    assert(tracker.Due(key,"Bags",now+301,0,now+660));
    auto late=tracker.Begin(key,"Bags",now+660);tracker.Success(key,"Bags",late,now+661);
    assert(!tracker.Fresh(key,"Bags",now+661,now+999999));
    assert(tracker.Due(key,"Bags",now+661,0,now+999999));
    assert(tracker.Due(key,"Equipment",now-100,0,now+999999));
    A::Tracker restored;restored.Restore(tracker.Capture());
    assert(!restored.Fresh(key,"Bags",now+661,now+999999));
    assert(restored.Due(key,"Equipment",now-100,0,now+999999));
    // A snapshot timestamp that advanced without its matching verification
    // ledger must never be treated as a verified legacy snapshot.
    assert(!restored.Fresh(key,"Bags",now+900,now+1000));
    assert(restored.Due(key,"Bags",now+900,0,now+1000));
    auto interrupted=tracker.Capture();
    interrupted.rows.at(key).scopes.clear();
    A::Tracker missingScope;missingScope.Restore(std::move(interrupted));
    assert(!missingScope.Fresh(key,"Bags",now+661,now+1000));
    assert(missingScope.Due(key,"Bags",now+661,0,now+1000));
    A::Tracker failed;
    failed.Observe(key.first,key.second,34,true,now);
    failed.Finish(now+10);
    failed.Begin(key,"Bags",now+20);
    assert(!failed.Fresh(key,"Bags",now+620,now+1000));
    // Unknown account identity during a brief transition preserves the
    // session; a long observation gap resets active freshness.
    A::Tracker gaps;
    gaps.Observe(key.first,key.second,34,true,now);
    gaps.Observe("",key.second,34,true,now+100);
    assert(gaps.ActiveKey()==key);
    gaps.Observe(key.first,key.second,34,true,now+101);
    assert(gaps.Due(key,"Character",now-100,0,now+646));
    gaps.Observe("",key.second,34,true,now+700);
    gaps.Observe(key.first,key.second,34,true,now+713);
    assert(gaps.Due(key,"Character",now-100,0,now+714));
    // An offline response that overlaps a resumed session cannot cover it.
    gaps.Finish(now+720);
    auto pending=gaps.Begin(key,"Bags",now+1320);
    gaps.Observe(key.first,key.second,34,true,now+1321);
    gaps.Finish(now+1322);
    gaps.Success(key,"Bags",pending,now+1323);
    assert(!gaps.Fresh(key,"Bags",now+1323,now+1922));
    assert(gaps.Due(key,"Bags",now+1323,0,now+1922));
    auto a=F::ClaimIds("skills",{1,1,2});assert(a->ids.size()==2);
    auto b=F::ClaimIds("skills",{2,3},true);assert(b->ids==std::vector<uint32_t>{3});
    a->MarkAttempted(a->ids.begin(),a->ids.begin()+1);
    a.reset();assert(F::ClaimIds("skills",{1})->ids.empty());
    assert(F::ClaimIds("skills",{2})->ids.size()==1); // never attempted
    auto abandonedClaim=F::ClaimIds("cancel-test",{7,8});
    abandonedClaim.reset();
    auto replacementClaim=F::ClaimIds("cancel-test",{7,8});
    assert(replacementClaim->ids.size()==2);
    replacementClaim->MarkAttempted(replacementClaim->ids.begin(),replacementClaim->ids.begin()+1);
    replacementClaim.reset();
    assert(F::ClaimIds("cancel-test",{7,8})->ids==std::vector<uint32_t>{8});
    auto manualCancelled=F::ClaimIds("cancel-test",{7},true);
    assert(manualCancelled->ids.size()==1);
    manualCancelled.reset();
    assert(F::ClaimIds("cancel-test",{7})->ids.empty()); // preserve original cooldown
    assert(F::ClaimIds("skills",{1},true)->ids.size()==1);
    assert(F::ClaimIds("items",{1})->ids.size()==1);
    auto joined=F::ClaimIds("join-test",{42});
    assert(!F::WaitForIds("join-test",{42},[]{return false;},std::chrono::milliseconds(1)));
    assert(!F::WaitForIds("join-test",{42},[]{return true;}));
    assert(F::WaitForIds("join-test",{43},[]{return false;}));
    joined.reset();
    assert(F::WaitForIds("join-test",{42},[]{return false;}));
    namespace S=AlterEgo::CharacterScopes;
    // Footer reasons use the exact scheduler eligibility, never a parallel timer.
    {
        using W=A::WaitReason;
        A::Tracker explain;
        const A::Key hero{"account-explain","Hero"};
        explain.Observe(hero.first,hero.second,34,true,now);
        auto waiting=explain.Inspect(hero,"Core",0,now+1);
        assert(waiting.active&&!waiting.fresh&&waiting.eligibility.due);
        assert(waiting.eligibility.reason==W::Due&&waiting.eligibility.at==now+1);
        assert(explain.Due(hero,"Core",0,0,now+1));
        assert(!explain.Due(hero,"Core",now-100,0,now+1)); // recent retrieval retains only remaining lifetime
        auto attempt=explain.Begin(hero,"Core",now+600);
        explain.Failure(hero,"Core",attempt,"HTTP 503");
        auto retry=explain.Inspect(hero,"Core",0,now+601);
        assert(retry.eligibility.reason==W::Retry&&retry.eligibility.at==now+1500);
        assert(retry.error=="HTTP 503"&&!retry.eligibility.due);
        auto newer=explain.Begin(hero,"Core",now+602);
        explain.Failure(hero,"Core",attempt,"obsolete");
        assert(explain.Inspect(hero,"Core",0,now+602).error.empty());
        explain.Success(hero,"Core",newer,now+603);
        auto current=explain.Inspect(hero,"Core",now+603,now+604);
        assert(current.fresh&&current.error.empty()&&current.eligibility.reason==W::Current);
        explain.Observe(hero.first,hero.second,35,true,now+605);
        auto spec=explain.Inspect(hero,"BuildTabs",now+603,now+606);
        assert(spec.eligibility.reason==W::SpecDebounce&&spec.eligibility.at==now+613);
        explain.Finish(now+620);
        auto offline=explain.Inspect(hero,"Core",now+603,now+621);
        assert(!offline.active&&!offline.fresh&&offline.eligibility.reason==W::LogoutGrace);
        assert(offline.eligibility.at==now+1220);
        assert(explain.Due(hero,"Core",now+603,0,now+1220));
        auto finalPull=explain.Begin(hero,"Core",now+1220);
        explain.Success(hero,"Core",finalPull,now+1221);
        assert(explain.Inspect(hero,"Core",now+1221,now+99999).eligibility.due);
    }
    A::Tracker scoped;S::Stamps stamps{};
    assert(S::Visible(1)==(S::Core|S::Crafting|S::Builds));
    assert((S::Compare&S::Crafting)==0);
    scoped.Observe(key.first,key.second,34,true,now);
    assert(S::Due(scoped,key,stamps,S::Visible(1),now+1,false)==S::Visible(1));
    assert(S::Due(scoped,key,stamps,S::All,now+1,false)==S::All);
    assert(S::OpportunisticSummary(S::Due(scoped,key,stamps,S::All,now+1,false)));
    {
        S::LiveCoverage live;live.current=S::Builds|S::Tabs;
        live.observed[S::Index(S::Builds)]=now;
        live.observed[S::Index(S::Tabs)]=now;
        assert(S::Due(scoped,key,stamps,S::Builds|S::Tabs,now+1,false,live)==0);
        assert(S::Fresh(scoped,key,stamps,S::Builds|S::Tabs,now+1,false,live));
        assert(S::Due(scoped,key,stamps,S::All,now+1,false,live)==(S::Core|S::Physical|S::Crafting));
        assert(!S::OpportunisticSummary(S::Due(scoped,key,stamps,S::All,now+1,false,live)));
        live.current=S::Builds;
        assert(S::Due(scoped,key,stamps,S::Compare,now+1,false,live)==(S::Core|S::Tabs|S::Physical));
        live.reconciliation=S::Builds;
        assert(S::Due(scoped,key,stamps,S::Builds,now+1,false,live)==S::Builds);
        live={}; // disabled, expired, or changed identity at dispatch
        assert(S::Due(scoped,key,stamps,S::All,now+1,false,live)==S::All);
    }
    stamps.fill(now-100);
    assert(!S::Due(scoped,key,stamps,S::All,now+10,true));
    scoped.Observe(key.first,key.second,35,true,now+20);
    assert(S::Due(scoped,key,stamps,S::All,now+28,true)==(S::Builds|S::Tabs|S::Physical));
    assert(!S::OpportunisticSummary(S::Due(scoped,key,stamps,S::All,now+28,true)));
    // An unrelated stale API scope is narrow demand, even when the
    // visible page originally requested all scopes.
    auto unrelated=stamps;
    unrelated.fill(now+28);
    unrelated[S::Index(S::Crafting)]=now-1000;
    const auto narrow=S::Due(scoped,key,unrelated,S::All,now+28,false);
    assert(narrow==S::Crafting&&!S::OpportunisticSummary(narrow));
    assert(!S::Due(scoped,key,stamps,S::Visible(1),now+28,false));
    assert(S::Due(scoped,key,stamps,S::Visible(1),now+28,true)==S::Builds);
    assert(!S::Fresh(scoped,key,stamps,S::Visible(1),now+28,true));
    const auto buildTicket=scoped.Begin(key,S::Name(S::Builds),now+29);
    scoped.Success(key,S::Name(S::Builds),buildTicket,now+30);
    stamps[S::Index(S::Builds)]=now+30;
    assert(S::Fresh(scoped,key,stamps,S::Visible(1),now+31,true));
    assert(S::Oldest(stamps,S::Builds)==now+30);
    assert(S::Oldest(stamps,S::Compare)==now-100);
    assert(S::Due(scoped,key,stamps,S::Compare,now+31,true)==(S::Tabs|S::Physical));
    // Missing detail bootstrap remains visible-demand scoped, honors retry,
    // and an early offline result cannot cover pending logout reconciliation.
    A::Tracker bootstrap;
    bootstrap.Observe(key.first,key.second,34,true,now);
    auto first=bootstrap.Begin(key,S::Name(S::Builds),now+1);
    bootstrap.Failure(key,S::Name(S::Builds),first,"HTTP 503");
    assert(!bootstrap.Due(key,S::Name(S::Builds),0,0,now+2,false));
    assert(bootstrap.Due(key,S::Name(S::Builds),0,0,now+2,false,true));
    bootstrap.Finish(now+10);
    assert(bootstrap.Due(key,S::Name(S::Tabs),0,0,now+11,false));
    auto initial=bootstrap.Begin(key,S::Name(S::Tabs),now+11);
    bootstrap.Success(key,S::Name(S::Tabs),initial,now+12);
    assert(!bootstrap.Fresh(key,S::Name(S::Tabs),now+12,now+13,false));
    assert(!bootstrap.Due(key,S::Name(S::Tabs),now+12,0,now+609,false));
    assert(bootstrap.Due(key,S::Name(S::Tabs),now+12,0,now+610,false));
    assert(!bootstrap.Due(key,"Bags",0,0,now+11,false));
    // A coalesced response obtained before the grace cannot cover logout,
    // even if the supplement consumer joined after the grace expired.
    A::Tracker joinedActivity;
    joinedActivity.Observe(key.first,key.second,34,true,now);
    joinedActivity.Finish(now+10);
    auto joinedTicket=joinedActivity.Begin(key,S::Name(S::Physical),now+610);
    joinedTicket.verificationStarted=now+609;
    joinedActivity.Success(key,S::Name(S::Physical),joinedTicket,now+611);
    assert(!joinedActivity.Fresh(key,S::Name(S::Physical),now+611,now+612));
    assert(joinedActivity.Due(key,S::Name(S::Physical),now+611,0,now+612));
    A::Tracker cancelling;
    cancelling.Observe(key.first,key.second,34,true,now);
    cancelling.Finish(now+10);
    auto abandoned=cancelling.Begin(key,"Bags",now+610);
    auto replacement=cancelling.Begin(key,"Bags",now+611);
    cancelling.Cancel(key,"Bags",abandoned);
    assert(!cancelling.Due(key,"Bags",0,0,now+612));
    cancelling.Cancel(key,"Bags",replacement);
    assert(cancelling.Due(key,"Bags",0,0,now+612));
    auto sameSecondOld=cancelling.Begin(key,"Bags",now+612);
    auto sameSecondNew=cancelling.Begin(key,"Bags",now+612);
    cancelling.Cancel(key,"Bags",sameSecondOld);
    cancelling.Success(key,"Bags",sameSecondOld,now+612);
    assert(!cancelling.Due(key,"Bags",0,0,now+612));
    cancelling.Cancel(key,"Bags",sameSecondNew);
    assert(cancelling.Due(key,"Bags",0,0,now+612));
    auto success=cancelling.Begin(key,"Bags",now+613);
    cancelling.Success(key,"Bags",success,now+614);
    cancelling.Cancel(key,"Bags",success);
    assert(cancelling.Fresh(key,"Bags",now+614,now+615));
    // Local queue admission is not an HTTP outcome.
    {
        using namespace AlterEgo::ArenaNet;
        using H=Skinventory::HttpDisposition;
        Admission full(0);
        assert(full.AcquireDetailed([]{return false;},std::chrono::milliseconds(1))==AdmissionResult::Full);
        Admission gate(1);
        assert(gate.AcquireDetailed([]{return true;},std::chrono::milliseconds(1))==AdmissionResult::Cancelled);
        assert(gate.AcquireDetailed([]{return false;},std::chrono::milliseconds(0))==AdmissionResult::Expired);
        assert(gate.Acquire([]{return false;},std::chrono::milliseconds(100)));
        gate.Release();
        for(auto disposition:{H::Deferred,H::Cancelled,H::SetupFailure,H::Attempted}){
            const Skinventory::HttpResponse response{0,{},disposition==H::Attempted,disposition};
            assert(response.Neutral()==(disposition==H::Deferred||disposition==H::Cancelled));
        }
        A::Tracker tr;
        auto initial=tr.Begin(key,"Core",now);tr.Success(key,"Core",initial,now+1);
        auto failed=tr.Begin(key,"Core",now+2000);
        tr.Failure(key,"Core",failed,"Transport failed or cancelled");
        auto local=tr.Begin(key,"Core",now+2001);
        tr.Defer(key,"Core",local,now+2001);
        const auto retained=tr.Inspect(key,"Core",now+1,now+2002);
        assert(retained.attempt==failed.started&&retained.error=="Transport failed or cancelled");
        auto recovered=tr.Begin(key,"Core",now+2003);
        tr.Success(key,"Core",recovered,now+2004);
        assert(tr.Inspect(key,"Core",now+2004,now+2005).error.empty());
        A::Tracker missing;
        auto unverified=missing.Begin(key,"Core",now);
        missing.Defer(key,"Core",unverified,now);
        assert(!missing.Due(key,"Core",0,0,now+1)&&missing.Due(key,"Core",0,0,now+1,true,true));
        assert(missing.Due(key,"Core",0,0,now+5));
        assert(missing.Capture().rows.at(key).scopes.at("Core").attempt==0);
        AlterEgo::RefreshStatus::CharacterBatch work;
        work.Start(key,1,7);
        work.Finish(key,1,now,{},2);
        const auto inspection=work.Get(key,1);
        assert(inspection.verified==1&&inspection.failed==4&&!inspection.active);
    }
    {
        namespace R=AlterEgo::RefreshStatus;
        using F=AlterEgo::FetchStatus;
        assert(R::RosterOutcome(F::Idle)==R::RosterCompletion::None);
        assert(R::RosterOutcome(F::InProgress)==R::RosterCompletion::None);
        assert(R::RosterOutcome(F::Success)==R::RosterCompletion::Updated);
        assert(R::RosterOutcome(F::Error)==R::RosterCompletion::Failed);
        R::RosterNotice roster;
        roster.Begin("A");roster.Sync(F::InProgress,"Working",now);
        assert(roster.fetching&&!roster.finished);
        roster.Sync(F::Idle,"Roster request deferred",now+1);
        assert(!roster.fetching&&!roster.failed&&!roster.finished&&roster.notice.empty());
        roster.Begin("A");roster.Sync(F::Error,"HTTP 503",now+2);
        roster.Begin("A");roster.Sync(F::Idle,"Roster request deferred",now+3);
        assert(!roster.fetching&&roster.failed&&roster.finished==now+2&&roster.notice=="HTTP 503");
        roster.Begin("B");roster.Sync(F::Idle,"Roster request deferred",now+4);
        assert(!roster.fetching&&!roster.failed&&!roster.finished&&roster.notice.empty());
        roster.Begin("A");roster.Sync(F::Success,"Character list received",now+5);
        assert(!roster.failed&&roster.finished==now+5);
        assert(R::ProjectRosterNotice(R::Kind::Failed,roster,"A",now+5,true).kind==R::Kind::Failed);
        assert(R::ProjectRosterNotice(R::Kind::Ready,roster,"B",now+5,true).kind==R::Kind::Ready);
        assert(R::ProjectRosterNotice(R::Kind::Ready,roster,"A",now+5,true).kind==R::Kind::Complete);
        assert(R::ProjectRosterNotice(R::Kind::Ready,roster,"",now+5,false).kind==R::Kind::Ready);
        R::RosterNotice active;active.Begin("A");
        assert(R::ProjectRosterNotice(R::Kind::Ready,active,"A",now+5,true).kind==R::Kind::Working);
        assert(R::ProjectRosterNotice(R::Kind::Failed,active,"A",now+5,true).kind==R::Kind::Failed);
        assert(R::ProjectRosterNotice(R::Kind::Ready,active,"B",now+5,true).kind==R::Kind::Ready);
        active.Sync(F::Error,"HTTP 503",now+5);
        assert(R::ProjectRosterNotice(R::Kind::Ready,active,"A",now+5,true).kind==R::Kind::Failed);
        R::DisplayRows rosterRows;R::AppendRosterActivity(rosterRows,active,"B",now+5);assert(rosterRows.empty());
        R::AppendRosterActivity(rosterRows,active,"A",now+5);assert(rosterRows.size()==1&&rosterRows[0].tone==R::Tone::Warning);
        roster.Begin("A");roster.Sync(F::Idle,"Roster request deferred",now+6);
        assert(!roster.finished&&!roster.failed&&roster.notice.empty());
    }
    // Missing combined crafting field followed by a deferred narrow repair.
    // The old failure must survive overlapping tickets and periodic snapshots.
    for(const auto* scope:{"Core","BuildTabs","EquipmentTabs","PhysicalSupplement","Crafting","Bags","Equipment"}){
        A::Tracker tr;tr.Observe(key.first,key.second,34,true,now);
        auto verified=tr.Begin(key,scope,now);
        tr.Success(key,scope,verified,now+1);
        auto failed=tr.Begin(key,scope,now+2000);
        tr.Failure(key,scope,failed,"HTTP 503");
        tr.Cancel(key,scope,failed); // shutdown cleanup cannot undo a terminal failure
        auto combined=tr.Begin(key,scope,now+2001);
        auto narrow=tr.Begin(key,scope,now+2001); // same-second supersession
        auto during=tr.Capture();
        assert(during.rows.at(key).scopes.at(scope).attempt==failed.started);
        tr.Cancel(key,scope,combined);
        tr.Defer(key,scope,narrow,now+2002);
        const auto retained=tr.Inspect(key,scope,now+1,now+2003);
        assert(retained.attempt==failed.started&&retained.error=="HTTP 503");
        assert(retained.eligibility.reason==F::WaitReason::Retry&&retained.eligibility.at==failed.started+F::FailureSeconds);
        assert(!tr.Due(key,scope,now+1,0,now+2003));
        auto saved=tr.Capture();
        assert(saved.rows.at(key).scopes.at(scope).attempt==failed.started);
        auto retry=tr.Begin(key,scope,now+2004);
        tr.Success(key,scope,retry,now+2005);
        tr.Cancel(key,scope,combined);
        assert(tr.Inspect(key,scope,now+2005,now+2006).error.empty());
        assert(tr.Capture().rows.at(key).scopes.at(scope).attempt==0);
    }
    {
        A::Tracker fresh;
        auto first=fresh.Begin(key,"Crafting",now);
        auto second=fresh.Begin(key,"Crafting",now+1);
        assert(fresh.Capture().rows.at(key).scopes.at("Crafting").attempt==0);
        fresh.Cancel(key,"Crafting",first);
        fresh.Defer(key,"Crafting",second,now+2);
        assert(fresh.Capture().rows.at(key).scopes.at("Crafting").attempt==0);
    }
    // Persistence failure is terminal for the owning attempt but keeps
    // its normal cooldown, previous success and logout coverage.
    for(const auto* scope:{"Core","BuildTabs","EquipmentTabs","PhysicalSupplement","Crafting","Bags","Equipment"}){
        A::Tracker tr;tr.Observe(key.first,key.second,34,true,now);
        auto initial=tr.Begin(key,scope,now);
        tr.Success(key,scope,initial,now+1);
        auto failed=tr.Begin(key,scope,now+2000);
        const auto prior=tr.Capture().rows.at(key).scopes.at(scope);
        tr.PersistenceFailure(key,scope,failed);
        tr.Cancel(key,scope,failed);
        tr.Success(key,scope,failed,now+2001);
        const auto retained=tr.Capture().rows.at(key).scopes.at(scope);
        assert(retained.success==prior.success&&retained.covered==prior.covered&&retained.specCovered==prior.specCovered);
        assert(retained.attempt==failed.started&&!tr.Due(key,scope,now+1,0,now+2001));
        assert(tr.Due(key,scope,now+1,0,now+2001,true,true));
        A::Tracker reloaded;reloaded.Restore(tr.Capture());
        assert(!reloaded.Due(key,scope,now+1,0,now+2001));
        auto retry=tr.Begin(key,scope,now+2002);
        tr.PersistenceFailure(key,scope,failed); // obsolete failure
        assert(tr.Inspect(key,scope,now+1,now+2002).error.empty());
        tr.Success(key,scope,retry,now+2003);
        assert(tr.Inspect(key,scope,now+2003,now+2004).fresh);
    }
    A::Tracker missingAtShutdown;
    missingAtShutdown.Observe(key.first,key.second,34,true,now);
    missingAtShutdown.Observe("",{},0,false,now+10);
    missingAtShutdown.Finish(now+20);
    assert(missingAtShutdown.LastSeen(key)==now+10);
    namespace D=AlterEgo::ApiActivity;
    assert(D::ApiEndpoint("/v2/characters")==D::Endpoint::Roster);
    assert(D::ApiEndpoint("/v2/characters?v=2024-04-01T00:00:00.000Z")==D::Endpoint::Roster);
    assert(D::ApiEndpoint("/v2/characters?ids=Private%20Name&v=2024-04-01T00:00:00.000Z")==D::Endpoint::Characters);
    assert(D::ApiEndpoint("/v2/characters?v=2024-04-01T00:00:00.000Z&ids=Private%20Name")==D::Endpoint::Characters);
    assert(D::ApiEndpoint("/v2/characters?notids=1&x=ids=2")==D::Endpoint::Roster);
    assert(D::ApiEndpoint("/v2/characters/Private%20Name/core")==D::Endpoint::Characters);
    assert(D::ApiEndpoint("/v2/characters/Private%20Name/crafting")==D::Endpoint::Crafting);
    assert(D::ApiEndpoint("/v2/characters/Private%20Name/equipment")==D::Endpoint::Equipment);
    assert(D::ApiEndpoint("/v2/characters/Private%20Name/buildtabs")==D::Endpoint::Builds);
    assert(D::ApiEndpoint("/v2/characters/Private%20Name/equipmenttabs?tabs=all")==D::Endpoint::Equipment);
    assert(D::ApiEndpoint("/v2/characters/Private%20Name/inventory")==D::Endpoint::Bags);
    assert(D::ApiEndpoint("/v2/account/achievements?access_token=secret")==D::Endpoint::AchProgress);
    assert(D::WikiUrl("https://wiki.guildwars2.com/api.php?action=query"));
    assert(!D::WikiUrl("https://wiki.guildwars2.com.example.org/api.php"));
    assert(D::RenderUrl("https://render.guildwars2.com/file/a/123.png"));
    assert(!D::RenderUrl("https://render.guildwars2.com.example.org/file/a/123.png"));
    assert(D::Source(D::Endpoint::RenderArtwork)==2);
    assert(D::Priority(D::Reason::Manual)>D::Priority(D::Reason::Objective));
    assert(D::CurrentReason()==D::Reason::Unclassified);
    {D::ReasonScope outer(D::Reason::Manual);
        assert(D::CurrentReason()==D::Reason::Manual);
        {D::ReasonScope inner(D::Reason::Background);assert(D::CurrentReason()==D::Reason::Background);}
        assert(D::CurrentReason()==D::Reason::Manual);}
    assert(D::CurrentReason()==D::Reason::Unclassified);
    D::Recorder rec;
    rec.Start(D::Endpoint::Equipment,100);rec.Finish(D::Endpoint::Equipment,200,true);
    rec.Start(D::Endpoint::Equipment,100);rec.Finish(D::Endpoint::Equipment,429,false);
    rec.Start(D::Endpoint::WikiApi,101,D::Reason::Objective);rec.Finish(D::Endpoint::WikiApi,200,false);
    rec.Start(D::Endpoint::RenderArtwork,101,D::Reason::Visible);rec.Finish(D::Endpoint::RenderArtwork,200,true);
    rec.Start(D::Endpoint::Bags,700);
    rec.Shared(false);rec.Shared(true);
    rec.MetadataClaim(2,3,4,true);rec.MetadataClaim(1,0,5,false);
    // Typed reference claims, terminal dispositions and retained data are
    // independent of the logical HTTP, ID and achievement counters.
    rec.ScopeAdmission(1,36,3,2,1);
    for(size_t i=0;i<D::ScopeOutcomeCount;++i)
        for(size_t j=0;j<=i;++j)
            rec.ScopeFinished(1,static_cast<D::ScopeOutcome>(i),i==static_cast<size_t>(D::ScopeOutcome::Partial)||
                i==static_cast<size_t>(D::ScopeOutcome::Cancelled));
    rec.ScopeAdmission(0,1,0,0,0);
    rec.ScopeFinished(0,D::ScopeOutcome::Empty,false);
    auto diag=rec.Read(700);
    const auto& wikiScopes=diag.scopes[1];
    assert(wikiScopes.owned==36&&wikiScopes.coalesced==3&&wikiScopes.cooldown==2&&wikiScopes.bounded==1);
    assert(wikiScopes.retained==8);
    for(size_t i=0;i<D::ScopeOutcomeCount;++i)assert(wikiScopes.outcomes[i]==i+1);
    assert(diag.scopes[0].owned==1&&diag.scopes[0].outcomes[static_cast<size_t>(D::ScopeOutcome::Empty)]==1);
    assert(diag.scopes[2].owned==0&&diag.scopes[2].retained==0);
    // Sampling for either disclosure is observational, not an admission or finish.
    for(int i=0;i<120;++i){
        const auto read=rec.Read(700);
        assert(read.scopes[1].outcomes==wikiScopes.outcomes&&read.scopes[1].owned==wikiScopes.owned&&
            read.scopes[1].retained==wikiScopes.retained&&read.scopes[1].coalesced==wikiScopes.coalesced&&
            read.scopes[1].cooldown==wikiScopes.cooldown&&read.scopes[1].bounded==wikiScopes.bounded);
        assert(read.endpoints[static_cast<size_t>(D::Endpoint::WikiApi)].started==1);
    }
    assert(diag.last10[0]==1&&diag.last10[1]==1&&diag.last60[0]==3);
    assert(diag.peak[0]==2&&diag.peak[1]==1&&diag.peak[2]==1);
    assert(diag.last10[2]==1&&diag.reasons[1][static_cast<size_t>(D::Reason::Objective)]==1);
    assert(diag.reasons[2][static_cast<size_t>(D::Reason::Visible)]==1);
    auto eq=diag.endpoints[static_cast<size_t>(D::Endpoint::Equipment)];
    assert(eq.started==2&&eq.success==1&&eq.failed==1&&eq.limited==1&&!eq.active);
    assert(diag.endpoints[static_cast<size_t>(D::Endpoint::Bags)].active==1);
    assert(diag.sharedHits==1&&diag.sharedCoalesced==1);
    assert(diag.metadataOwned==3&&diag.metadataManual==2&&diag.metadataCoalesced==3&&diag.metadataCooldown==9);
    assert(rec.Read(3700).last60[0]==1);
    rec.Start(D::Endpoint::Catalog,3700);
    assert(rec.Read(3700).last60[0]==2);
    rec.Start(D::Endpoint::Catalog,3700);rec.Finish(D::Endpoint::Catalog,0,false,true);
    const auto cancelled=rec.Read(3700).endpoints[static_cast<size_t>(D::Endpoint::Catalog)];
    assert(cancelled.cancelled==1&&cancelled.failed==0&&cancelled.active==1);
    {
        using Skinventory::HttpResponse;
        const auto endpoint=D::Endpoint::WikiApi;
        const auto index=static_cast<size_t>(endpoint);
        const auto before=D::Session().Read();
        int reserved=0;
        bool allowed=false;
        {
            D::ReasonScope reason(D::Reason::Manual);
            HttpResponse r;
            std::optional<D::Attempt> attempt;
            const auto enter=[&]{++reserved;attempt.emplace(endpoint);};
            assert(!r.TryTransportEntry([&]{return allowed;},enter));
            assert(!r.CancelledResult().attempted&&reserved==0&&!attempt);
            assert(D::Session().Read().endpoints[index].started==before.endpoints[index].started);
            allowed=true;
            assert(r.TryTransportEntry([&]{return allowed;},enter));
            assert(r.TryTransportEntry([&]{return allowed;},enter)); // redirect hop
            assert(reserved==1&&r.attempted&&attempt);
            allowed=false;
            assert(!r.TryTransportEntry([&]{return allowed;},enter));
            attempt->Status(429);attempt->Cancel();
            const auto stopped=r.CancelledResult();
            assert(stopped.attempted&&stopped.Neutral()&&!stopped.HasFailureEvidence()&&stopped.body.empty());
        }
        const auto after=D::Session().Read();
        const auto& a=after.endpoints[index];const auto& b=before.endpoints[index];
        assert(a.started==b.started+1&&a.cancelled==b.cancelled+1&&a.limited==b.limited+1);
        assert(a.active==b.active&&a.failed==b.failed);
        assert(after.reasons[1][static_cast<size_t>(D::Reason::Manual)]==before.reasons[1][static_cast<size_t>(D::Reason::Manual)]+1);
        {
            HttpResponse r;D::Attempt attempt(endpoint);
            r.MarkTransportEntry();r.status_code=200;r.body="complete";
            attempt.Status(200);attempt.Complete();attempt.Cancel();
            const auto neutral=r.CancelledResult();
            assert(neutral.attempted&&!neutral.HasFailureEvidence()&&neutral.status_code==0&&neutral.body.empty());
        }
        const auto complete=D::Session().Read().endpoints[index];
        assert(complete.success==a.success+1&&complete.cancelled==a.cancelled);
        {
            HttpResponse r;D::Attempt attempt(endpoint);
            r.MarkTransportEntry();attempt.Status(503);
            const auto failure=r.Incomplete();
            assert(failure.attempted&&failure.HasFailureEvidence()&&!failure.Neutral());
        }
        const auto failed=D::Session().Read().endpoints[index];
        assert(failed.failed==complete.failed+1&&failed.active==complete.active);
        // Actual bounded admission rejection never reaches the entry helper.
        namespace N=AlterEgo::ArenaNet;
        N::Admission gate(1);
        HttpResponse queued;
        assert(gate.AcquireDetailed([]{return false;},std::chrono::seconds(1))==N::AdmissionResult::Acquired);
        assert(gate.AcquireDetailed([]{return true;},std::chrono::seconds(1))==N::AdmissionResult::Cancelled);
        assert(gate.AcquireDetailed([]{return false;},std::chrono::milliseconds(0))==N::AdmissionResult::Expired);
        gate.Release();
        assert(!queued.attempted&&reserved==1);
        namespace H=AlterEgo::HttpSafety;
        // Drive the production pacing loop with a synthetic clock and stop.
        // Rejection during pacing must not consume an attempt or reservation.
        for(bool cancelDuringPacing:{true,false}){
            auto tick=H::Deadline{};const auto due=tick+std::chrono::milliseconds(75);
            bool stopped=false;int waits=0,entries=0;
            HttpResponse response;
            assert(gate.AcquireDetailed([]{return false;},std::chrono::seconds(1))==N::AdmissionResult::Acquired);
            const auto admitted=H::WaitForPacing(due,[&]{return tick;},[&]{return stopped;},[&]{
                ++waits;tick+=std::chrono::milliseconds(25);
                stopped=cancelDuringPacing&&waits==1;return true;
            });
            assert(admitted==!cancelDuringPacing);
            assert(response.TryTransportEntry([&]{return admitted&&!stopped;},[&]{++entries;})==admitted);
            assert(entries==(admitted?1:0)&&response.attempted==admitted&&waits==(admitted?3:1));
            gate.Release();
        }
        assert(!H::Ready(H::Deadline::min()));
        // Drive the same pre-entry classifier used by the unkeyed session
        // setup and final checked-open admission. Neither local setup error
        // nor expiry reserves pacing or starts the activity recorder.
        using HD=Skinventory::HttpDisposition;
        for(int mode=0;mode<5;++mode){
            HttpResponse response;
            int entries=0;
            const auto beforeEntry=D::Session().Read().endpoints[index];
            std::optional<D::Attempt> activity;
            const bool entered=response.TryTransportEntry([&]{
                return H::CheckRequestReady(response,mode==3,mode!=2,mode==1,mode!=0);
            },[&]{++entries;activity.emplace(endpoint);});
            assert(entered==(mode==4)&&response.attempted==entered&&entries==(entered?1:0));
            const auto expected=mode<2?HD::SetupFailure:mode==2?HD::Deferred:mode==3?HD::Cancelled:HD::Attempted;
            assert(response.disposition==expected&&response.timedOut==(mode==1));
            assert(response.HasFailureEvidence()==(mode<2||mode==4));
            assert(response.CompletedTransportAttempt()==entered);
            assert(D::Session().Read().endpoints[index].started==beforeEntry.started+(entered?1:0));
            if(activity){activity->Status(200);activity->Complete();}
        }
        {
            HttpResponse response;response.MarkTransportEntry();
            assert(!H::CheckRequestReady(response,false,true,true));
            assert(response.timedOut&&response.CompletedTransportAttempt()&&response.disposition==HD::Attempted);
        }
        namespace R=AlterEgo::ExternalResource;
        assert(R::SafeRedirect("https://snowcrows.com/a","https://www.snowcrows.com/b"));
        assert(!R::SafeRedirect("https://snowcrows.com/a","https://www.snowcrows.com/b",true));
        assert(R::SafeRedirect("https://wiki.guildwars2.com/api.php","https://wiki.guildwars2.com/a",true));
        assert(!R::SafeRedirect("https://wiki.guildwars2.com/images/a.png","https://wiki.guildwars2.com/a",true));
        assert(!R::SafeRedirect("https://wiki.guildwars2.com/a","https://render.guildwars2.com/a",false));
        // Exercise the exact portable read loop used by WinINet with an
        // injected synchronous read, cancellation, EOF, limits and deadline.
        for(int mode=0;mode<6;++mode){
            bool ready=mode!=0;int reads=0;std::string body;
            const auto ok=AlterEgo::HttpSafety::ReadBodyChunks([&]{return ready;},
                [&](char* buffer,std::size_t,std::size_t& count){
                    ++reads;count=reads==1?1:0;buffer[0]='x';
                    if(mode==1)ready=false; // cancel during first read
                    if(mode==2&&reads==2)ready=false; // cancel during EOF
                    return mode!=3; // genuine incomplete transport
                },[&](const char* data,std::size_t count){body.append(data,count);},mode==4?0u:1u);
            assert(ok==(mode==5));
            if(mode==0)assert(reads==0&&body.empty());
            if(mode==1||mode==3||mode==4)assert(reads==1&&body.empty());
            if(mode==2||mode==5)assert(reads==2&&body=="x");
        }
    }
    {
        namespace R=AlterEgo::RefreshStatus;
        const auto section=[&](int64_t stamp,bool complete,bool retry=false,int64_t remaining=0,int64_t epoch=0,int64_t readyAt=0){
            return Inspect(stamp,now,900,0,epoch,readyAt,complete,retry,remaining,true);
        };
        assert(section(0,false).eligibility.due);
        assert(section(now-900,false).eligibility.due);
        assert(section(now+1,false).eligibility.due);
        assert(!section(now-10,false).eligibility.due);
        auto claimed=section(now-18*3600,true);
        assert(claimed.periodComplete&&claimed.fresh&&!claimed.eligibility.due);
        R::Aggregate agg;agg.Add(claimed,now);agg.Add(section(now-10,false),now);
        assert(R::CoverageLabel(agg,now)=="All scopes current");
        assert(!section(now-1000,true,false,0,now-100).periodComplete);
        assert(section(now-1000,true,false,0,now-100).eligibility.due);
        assert(!section(now-1000,true,false,0,now-10,now+50).eligibility.due);
        // Protected reset-sensitive exception: ordinary retained-data changes
        // must not alter existing section retry or rollover invalidation.
        const auto resetRetry=section(now-10,true,true,30);
        assert(resetRetry.eligibility.reason==F::WaitReason::Retry&&!resetRetry.fresh&&!resetRetry.periodComplete);
        assert(section(now-10,true,true).eligibility.due);
        assert(F::WalletDemand("",false)&&F::WalletDemand("Wallet",false));
        assert(F::WalletDemand("Items",true)&&!F::WalletDemand("Items",false));
        assert(!F::WalletDemand(F::StatisticsDemand,true)&&!F::WalletDemand("Bank",true));
        using C=F::AccountStorageCandidate;
        std::vector<C> candidates{
            {"Bank",true,true,true,{F::WaitReason::Due,now,true}},
            {"Wallet",true,false,true,{F::WaitReason::Current,now+40,false}},
            {"Shared inventory",true,false,true,{F::WaitReason::Stagger,now+10,false}},
            {"Materials",true,false,true,{F::WaitReason::Retry,now+10,false}},
            {"Delivery box",true,false,false,{F::WaitReason::Due,now,true}},
            {"Legendary Armory",true,false,true,{F::WaitReason::Current,now+1000,false}},
            {"Bags",true,true,true,{F::WaitReason::Due,now,true}}};
        assert((F::PlanAccountStorage(candidates,now)==std::set<std::string>{"Bank"}));
        candidates[1].eligibility={F::WaitReason::Due,now,true};
        assert((F::PlanAccountStorage(candidates,now)==std::set<std::string>{"Bank","Wallet"}));
        candidates[0].eligibility={F::WaitReason::Current,now+1,false};
        assert(F::PlanAccountStorage(candidates,now).empty());
        for(const auto* scope:{"Core","BuildTabs","EquipmentTabs","PhysicalSupplement","Crafting","Bags","Equipment"}){
            A::Tracker tr;tr.Observe(key.first,key.second,34,true,now);
            assert(!tr.Fresh(key,scope,now-2040,now+1));
            assert(tr.Due(key,scope,now-2040,0,now+1));
            assert(tr.Fresh(key,scope,now-480,now+1));
            assert(!tr.Due(key,scope,now-480,0,now+1));
            assert(!tr.Due(key,scope,now-2040,now,now+1));
            tr.Finish(now+10);
            assert(!tr.Due(key,scope,now-2040,0,now+11));
            assert(tr.Due(key,scope,now-2040,0,now+610));
        }
    }
    {
        namespace L=AlterEgo::LiveClears;
        constexpr int64_t us=F::MicrosPerSecond,start=now*us;
        L::Category cat;
        GWL_AchievementPage page{};page.size=sizeof(page);page.category_id=88;page.count=page.total=2;
        const GWL_AchievementQuery query{sizeof(query),88,0,GWL_MAX_ACHIEVEMENT_PAGE};
        auto& tier=page.rows[0];tier.position_state=GWL_SLOT_OCCUPIED;tier.achievement_id={1,6953};
        tier.required={1,1};tier.progress={1,4};tier.completed={1,1};
        tier.definition_extent={1,1};tier.objective_word_count={1,1};tier.objective_bits[0]=15;
        auto& rec=page.rows[1];rec.position_state=GWL_SLOT_OCCUPIED;rec.achievement_id={1,2329};
        rec.required={1,1};rec.progress={1,0};rec.completed={1,0};
        assert(gwl_contract::achievement_reply(query,page,GWL_OK));
        assert(cat.Accept(page,GWL_OK,now-100,start));
        assert(L::Covered(cat,0,now)); // labels are not account-completion demand
        for(auto id:{6953u,2329u}){L::Entry e;e.id=id;e.name="Known";cat.definitions[id]=e;}
        assert(L::Covered(cat,0,now));
        assert(!L::Covered(cat,0,now+600));
        L::Entry t=cat.definitions[6953];assert(L::Overlay(t,cat.rows[6953],start+60*us,true,0)&&t.done&&t.current==4);
        t.done=false;t.current=0;assert(L::Overlay(t,cat.rows[6953],start+1200*us,true,0)&&!t.done);
        L::Entry r=cat.definitions[2329];r.done=true;assert(L::Overlay(r,cat.rows[2329],start+us,true,0)&&!r.done);
        rec={};tier.progress={};tier.completed={};tier.definition_extent={};tier.objective_word_count={};tier.objective_bits[0]=0;
        assert(gwl_contract::achievement_reply(query,page,GWL_PARTIAL));
        assert(cat.Accept(page,GWL_PARTIAL,now-100,start+us));
        assert(cat.membership.value.size()==2&&cat.membership.stamp==start);
        assert(cat.rows[6953].completed.stamp==start&&cat.rows[2329].completed.value==0);
        // Explicit empty, not unknown, retires prior membership and rows.
        tier={};page.total=page.count=0;
        assert(cat.Accept(page,GWL_OK,now-100,start+2*us)&&cat.rows.empty()&&cat.membership.value.empty());
        assert(L::Covered(cat,0,now+2));
        // Weekly encounter 11/13 from the owner capture.
        page.category_id=477;page.count=page.total=1;
        tier.position_state=GWL_SLOT_OCCUPIED;tier.achievement_id={1,9125};tier.required={1,13};
        tier.progress={1,11};tier.completed={1,0};tier.definition_extent={1,13};
        tier.objective_word_count={1,1};tier.objective_bits[0]=2047;
        assert(cat.Accept(page,GWL_OK,now,start+3*us));
        L::Entry w;w.id=9125;w.name="Weekly Raid Encounters";w.bitNames.resize(13);
        cat.definitions[w.id]=w;
        assert(L::Covered(cat,3,now+3)&&L::Overlay(w,cat.rows[9125],0,false,3));
        assert(w.bitDone.size()==13&&w.bitDone[10]&&!w.bitDone[11]&&!w.done);
        w.bitNames.resize(14);assert(!L::Overlay(w,cat.rows[9125],0,false,3));
        // Independent capability admission must not affect Vault.
        AlterEgo::Live::FailurePolicy failures;
        const auto tick=AlterEgo::Live::FailurePolicy::Clock::now();
        assert(failures.Claim(GWL_CAP_ACHIEVEMENTS,tick)==GWL_OK);
        assert(failures.Admission(GWL_CAP_VAULT,tick)==GWL_OK);
        assert(!(failures.Available(GWL_CAP_ACHIEVEMENTS,tick)&GWL_CAP_ACHIEVEMENTS));
    }
    Vault vault;
    assert(!VaultClaimed(vault)); // missing response must refresh
    vault.objectives = {{true}, {false}};
    assert(!VaultClaimed(vault));
    vault.objectives[1].claimed = true;
    assert(VaultClaimed(vault));
    vault.meta_reward_astral = 50;
    assert(!VaultClaimed(vault)); // objective complete is not reward claimed
    vault.meta_reward_claimed = true;
    assert(VaultClaimed(vault));
    std::vector<Clear> entries;
    assert(!ClearsDone(entries));
    entries = {{true}, {false}};
    assert(!ClearsDone(entries));
    entries[1].done = true;
    assert(ClearsDone(entries));
    {
        namespace R=AlterEgo::RefreshStatus;
        using AlterEgo::RefreshEngine::WaitReason;
        const int64_t now=1000;
        auto current=R::TimedScope(900,0,now,600,true);
        auto observed=R::DeferAutomaticForLive(current,true);
        assert(observed.fresh&&observed.success==900&&observed.phase==R::Phase::Idle);
        R::Aggregate fresh;fresh.Add(observed,now);assert(R::RetainedFreshnessLabel(fresh)=="Up to date");
        auto due=R::TimedScope(100,0,now,600,true);
        assert(due.eligibility.due);
        const auto waiting=R::DeferAutomaticForLive(due,true);
        assert(!waiting.fresh&&!waiting.eligibility.due&&waiting.success==100&&waiting.phase==R::Phase::Working);
        assert(R::DeferAutomaticForLive(due,false).eligibility.due);
        R::Aggregate cached;cached.Add(waiting,now);assert(R::RetainedFreshnessLabel(cached)=="Cached data");
        due.eligibility={WaitReason::LogoutGrace,1100,false};
        auto grace=R::DeferAutomaticForLive(due,true);
        assert(grace.eligibility.at==1100&&grace.eligibility.reason==WaitReason::LogoutGrace&&grace.phase==R::Phase::Idle);
        due.eligibility={WaitReason::Retry,1100,false};due.failed=true;due.error="HTTP 429";
        auto retry=R::DeferAutomaticForLive(due,true);
        assert(retry.failed&&retry.error==due.error&&retry.eligibility.at==1100&&retry.eligibility.reason==WaitReason::Retry);
    }
    return 0;
}
