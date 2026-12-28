#include "../src/LiveStateStore.h"
#include "../src/LiveInterface.h"
#include "../src/LiveFailurePolicy.h"
#include "../src/LiveHealthPresentation.h"
#include "../src/LiveGameplayContext.h"
#include "../src/LiveDiagnostics.h"
#include "../src/LiveProviderLog.h"
#include "../src/LiveStartupSchedule.h"
#ifdef _WIN32
#include "../src/LiveWindowsFiles.h"
#endif
#include <chrono>
#include <filesystem>
#include <cassert>
#include <iostream>
#include <thread>
#include <atomic>
using namespace AlterEgo::Live;
namespace {
template<class F>void Reject(const char* expected,F f){
    try{f();}catch(const std::runtime_error& e){assert(std::string_view(e.what())==expected);return;}
    assert(false&&"unexpected acceptance");
}
}
namespace {
GWL_Status GWL_CALL FixtureInitialize(std::uint32_t* token){if(!token)return GWL_INVALID_ARGUMENT;*token=1;return GWL_OK;}
GWL_Status GWL_CALL FixtureEcho(std::uint32_t token,std::uint64_t value,std::uint64_t* out){
    if(token!=1||!out)return GWL_INVALID_ARGUMENT;
    *out=value;return GWL_OK;
}
GWL_Status GWL_CALL FixtureShutdown(std::uint32_t token){return token==1?GWL_OK:GWL_STALE_SESSION;}
GWL_Status GWL_CALL FixtureDiscover(std::uint32_t major,std::uint32_t minor,std::uint32_t capacity,GWL_Api* out){
    if(!out||capacity<sizeof(GWL_Api))return GWL_INVALID_ARGUMENT;
    if(major!=GWL_ABI_MAJOR||minor!=GWL_ABI_MINOR)return GWL_INCOMPATIBLE_ABI;
    GWL_Api api{};
    api.size=sizeof(GWL_Api);api.abi_major=major;api.abi_minor=minor;
    api.info.size=sizeof(GWL_Info);api.info.product_minor=1;api.info.capabilities=GWL_CAP_BENIGN_ECHO;
    std::fill_n(api.info.commit,40,'0');
    api.initialize=FixtureInitialize;api.echo=FixtureEcho;api.shutdown=FixtureShutdown;
    *out=api;return GWL_OK;
}
GWL_Status GWL_CALL IncompatibleDiscover(std::uint32_t,std::uint32_t,std::uint32_t,GWL_Api*){
    return GWL_INCOMPATIBLE_ABI;
}
GWL_Status GWL_CALL FixtureReadWallet(uint32_t,const GWL_Request*,GWL_Result*,GWL_WalletRow*,uint32_t){
    return GWL_UNAVAILABLE;
}
GWL_Status GWL_CALL ObservationWallet(uint32_t token,const GWL_Request* q,GWL_Result* out,GWL_WalletRow* rows,uint32_t capacity){
    assert(token==1&&q&&out&&rows&&capacity==2);
    out->size=sizeof(*out);out->request_id=q->request_id;out->context=q->context;
    out->count=2;rows[0]={1,0,{GWL_VALUE_KNOWN,0,0}};
    rows[1]={2,0,{GWL_VALUE_UNKNOWN,0,0}};
    switch(q->request_id){
    case 2:out->count=3;break;
    case 3:rows[1].currency_id=1;break;
    case 4:rows[1].balance.value=42;break;
    case 5:++out->context.character_generation;break;
    case 6:return GWL_UNAVAILABLE;
    case 7:++out->request_id;break;
    case 8:out->count=0;return GWL_OK;
    case 9:return GWL_OK;
    }
    return GWL_PARTIAL;
}
void QualifyLogoutRecovery(){
    using namespace std::chrono;
    using namespace AlterEgo::CharacterIdentity;
    const auto now=GameplayContext::Clock::time_point{}+seconds(10);
    Address a{"account-a","Hero",{3,{"2026-01-01T00:00:00Z","Guardian","Human"},1},7};
    Address b=a;b.name="Another";b.binding.id=4;
    GameplayContext gameplay;
    FailurePolicy failures;
    const auto observe=[&](const Address& address,uint32_t map,uint32_t spec,auto at){
        bool fresh=false;
        assert(gameplay.Observe(address,address.name,map,1,2,spec,at,&fresh));
        if(fresh)failures.RecoverGameplay();
        return fresh;
    };
    const auto fail=[&](uint64_t bit,auto at,GWL_Status status=GWL_UNAVAILABLE,bool malformed=false){
        assert(failures.Claim(bit,at)==GWL_OK);
        failures.Finish(bit,status,at,malformed);
    };
    assert(observe(a,10,0,now));
    for(int i=0;i<3;++i){
        fail(GWL_CAP_BUILD,now+seconds(i));
        fail(GWL_CAP_BANK,now+seconds(i));
        fail(GWL_CAP_WALLET,now+seconds(i),GWL_UNAVAILABLE,true);
        fail(GWL_CAP_FAST_LOAD,now+seconds(i));
    }
    fail(GWL_CAP_EQUIPMENT,now+seconds(2),GWL_INCOMPATIBLE_LAYOUT);
    const auto old=*gameplay.Current(now+seconds(2));
    const auto previous=gameplay.Request(old,now+seconds(2));assert(previous);
    assert(failures.Cooling(now+seconds(2))&GWL_CAP_BUILD);
    gameplay.InvalidateChanged(a.name,11,1,2,0);
    assert(!observe(a,11,0,now+seconds(3))); // map alone does not waive backoff
    assert(failures.Admission(GWL_CAP_BUILD,now+seconds(3))==GWL_BUSY);
    gameplay.Invalidate();
    assert(!gameplay.Current(now+seconds(3))&&!gameplay.Request(old,now+seconds(3)));
    assert(observe(a,11,0,now+seconds(4))); // same-character relogin
    assert(!gameplay.Matches(previous->context,now+seconds(4)));
    assert(failures.Admission(GWL_CAP_BUILD,now+seconds(4))==GWL_OK);
    assert(failures.Admission(GWL_CAP_BANK,now+seconds(4))==GWL_OK);
    assert(failures.Admission(GWL_CAP_EQUIPMENT,now+seconds(4))==GWL_INCOMPATIBLE_LAYOUT);
    assert(failures.Admission(GWL_CAP_WALLET,now+seconds(4))==GWL_BUSY);
    assert(failures.Admission(GWL_CAP_FAST_LOAD,now+seconds(4))==GWL_BUSY);
    assert(!(failures.Accepted()&GWL_CAP_BUILD));
    assert(Health::Entry(failures.Entries(),GWL_CAP_BUILD).lastFailure==now+seconds(2));
    // A direct switch also clears the prior character's ordinary failures.
    for(int i=0;i<3;++i)fail(GWL_CAP_BANK,now+seconds(4+i));
    assert(failures.Admission(GWL_CAP_BANK,now+seconds(6))==GWL_BUSY);
    assert(failures.Claim(GWL_CAP_BUILD,now+seconds(6))==GWL_OK);
    const auto stale=*gameplay.Current(now+seconds(6));
    assert(observe(b,11,0,now+seconds(7)));
    assert(!gameplay.Matches(stale.wire,now+seconds(7)));
    assert(failures.Admission(GWL_CAP_BANK,now+seconds(7))==GWL_OK);
    assert(failures.Admission(GWL_CAP_BUILD,now+seconds(7))==GWL_BUSY); // old lease still owns the claim
    failures.Finish(GWL_CAP_BUILD,GWL_CONTEXT_CHANGED,now+seconds(7));
    for(int i=0;i<3;++i)fail(GWL_CAP_BUILD,now+seconds(7+i));
    assert(failures.Admission(GWL_CAP_BUILD,now+seconds(9))==GWL_BUSY);
    assert(!observe(b,11,0,now+seconds(9)));
    assert(failures.Admission(GWL_CAP_BUILD,now+seconds(9))==GWL_BUSY);
    fail(GWL_CAP_BANK,now+seconds(9),GWL_INCOMPATIBLE_SHARED_LAYOUT);
    failures.RecoverGameplay();assert(failures.SharedSuspended());
}
void QualifyGameplayContext(){
    using Clock=GameplayContext::Clock;
    const auto now=Clock::time_point{}+std::chrono::seconds(10);
    using namespace AlterEgo::CharacterIdentity;
    Address a{"account-a","Hero",{3,{"2026-01-01T00:00:00Z","Guardian","Human"},1},7};
    GameplayContext fence;
    assert(!fence.Current(now)&&!fence.AccountEstablished(7));
    assert(!fence.Observe({},"Hero",10,1,2,0,now));
    assert(fence.Observe(a,"Hero",10,1,2,0,now));
    assert(fence.AccountMatches(a));
    const auto first=*fence.Current(now);
    const auto req=fence.Request(first,now);
    assert(req&&gwl_contract::request(*req)&&req->request_id==1);
    assert(fence.Observe(a,"Hero",10,1,2,0,now+std::chrono::seconds(1)));
    assert(gwl_contract::same_context(first.wire,fence.Current(now+std::chrono::seconds(1))->wire));
    assert(fence.Request(first,now+std::chrono::seconds(1))->request_id==2);
    fence.InvalidateChanged("Hero",10,1,2,3);
    assert(!fence.Current(now+std::chrono::seconds(1)));
    assert(fence.Observe(a,"Hero",10,1,2,3,now+std::chrono::seconds(1)));
    auto second=*fence.Current(now+std::chrono::seconds(1));
    assert(!gwl_contract::same_context(first.wire,second.wire)&&!fence.Request(first,now+std::chrono::seconds(1)));
    assert(!fence.Current(now+std::chrono::seconds(4)));
    assert(fence.Observe(a,"Hero",10,1,2,3,now+std::chrono::seconds(4)));
    assert(!fence.Request(second,now+std::chrono::seconds(4)));
    ++a.credentialGeneration;
    assert(fence.Observe(a,"Hero",10,1,2,3,now+std::chrono::seconds(5)));
    assert(fence.Current(now+std::chrono::seconds(5))->wire.credential_generation==8);
    fence.Invalidate();
    assert(!fence.Current(now+std::chrono::seconds(5)));
    assert(!fence.Observe(a,"Other",10,1,2,3,now+std::chrono::seconds(6)));
    assert(!fence.Observe(a,"Hero",0,1,2,3,now+std::chrono::seconds(6)));
    assert(fence.Observe(a,"Hero",10,1,2,3,now+std::chrono::seconds(6)));
    const auto prior=*fence.Current(now+std::chrono::seconds(6));
    ++a.binding.revision;
    assert(fence.Observe(a,"Hero",10,1,2,3,now+std::chrono::seconds(7)));
    assert(!fence.Request(prior,now+std::chrono::seconds(7)));
    const auto beforeSelection=*fence.Current(now+std::chrono::seconds(7));
    fence.Invalidate();
    const auto later=now+std::chrono::hours(3);
    assert(fence.AccountMatches(a)&&!fence.Current(later)&&!fence.Matches(beforeSelection.wire,later));
    assert(!fence.Request(beforeSelection,later));
    assert(!fence.Observe({},"",0,0,0,0,later)&&fence.AccountMatches(a));
    Address next=a;next.name="Another";next.binding.id=4;
    assert(fence.Observe(next,next.name,10,1,2,0,later));
    assert(fence.AccountMatches(a)&&fence.AccountMatches(next)&&!fence.Request(beforeSelection,later));
    fence.Invalidate();
    fence.ReconcileCredentials(9);
    assert(!fence.AccountEstablished(8)&&!fence.AccountEstablished(9)&&!fence.Current(later));
    next.account="account-b";next.credentialGeneration=9;
    assert(fence.Observe(next,next.name,10,1,2,0,later));
    assert(!fence.AccountMatches(a)&&fence.AccountMatches(next));
}
GWL_Status GWL_CALL ScopedBuildFixture(uint32_t token,const GWL_Request* q,GWL_ConfigurationScope scope,GWL_Result* out,GWL_BuildRow* rows,uint32_t cap){
    assert(token==1&&q&&out&&rows&&cap==2);
    assert(gwl_contract::configuration_scope(scope));
    out->size=sizeof(*out);out->request_id=q->request_id;out->context=q->context;
    out->count=scope==GWL_CONFIGURATION_ACTIVE?1:2;
    rows[0].index=2;rows[0].active={GWL_VALUE_KNOWN,1};
    if(out->count==2){rows[1].index=3;rows[1].active={GWL_VALUE_KNOWN,0};}
    if(q->request_id==2){out->count=2;rows[1].index=3;rows[1].active={GWL_VALUE_KNOWN,0};}
    if(q->request_id==3)rows[0].active.value=0;
    if(q->request_id==4)++out->context.character_generation;
    return GWL_PARTIAL;
}
GWL_Status GWL_CALL ScopedEquipmentFixture(uint32_t token,const GWL_Request* q,GWL_ConfigurationScope scope,GWL_Result* out,GWL_EquipmentRow* rows,uint32_t cap){
    assert(token==1&&q&&out&&rows&&cap==2&&scope==GWL_CONFIGURATION_ACTIVE);
    out->size=sizeof(*out);out->request_id=q->request_id;out->context=q->context;out->count=2;
    rows[0].template_index=2;rows[0].active={GWL_VALUE_KNOWN,1};rows[0].slot=GWL_EQUIP_COAT;
    rows[1]=rows[0];rows[1].slot=GWL_EQUIP_BOOTS;
    if(q->request_id==2)rows[1].template_index=3;
    if(q->request_id>=3){
        rows[0].state=GWL_SLOT_OCCUPIED;rows[0].item_id={GWL_VALUE_KNOWN,100};
        rows[0].stat_id={GWL_VALUE_KNOWN,10};
        // Old and new peers share this optional wire field.
        if(q->request_id==4)rows[0].skin_id={GWL_VALUE_KNOWN,200};
        if(q->request_id==5)rows[1].skin_id={GWL_VALUE_KNOWN,201};
    }
    return GWL_PARTIAL;
}
GWL_Status GWL_CALL AppearanceFixture(uint32_t token,const GWL_Request* q,GWL_ConfigurationScope scope,GWL_Result* out,GWL_EquipmentAppearanceRow* rows,uint32_t cap){
    assert(token==1&&q&&out&&rows&&cap==2&&scope==GWL_CONFIGURATION_ACTIVE);
    out->size=sizeof(*out);out->request_id=q->request_id;out->context=q->context;out->count=1;
    auto& row=rows[0];row.equipment.template_index=2;row.equipment.active={GWL_VALUE_KNOWN,1};
    row.equipment.slot=GWL_EQUIP_COAT;row.equipment.state=GWL_SLOT_OCCUPIED;
    row.equipment.item_id={GWL_VALUE_KNOWN,100};row.equipment.skin_id={GWL_VALUE_KNOWN,200};
    row.dyes[0].dye_id={GWL_VALUE_KNOWN,42};row.dyes[1].dye_id={GWL_VALUE_KNOWN,1};
    row.dyes[2].dye_id={GWL_VALUE_KNOWN,42};row.dyes[3].applicability=GWL_DYE_INAPPLICABLE;
    if(q->request_id==2)row.equipment.skin_id={};
    if(q->request_id==3)row.dyes[3].dye_id={GWL_VALUE_KNOWN,1};
    if(q->request_id==4){out->count=2;rows[1]=row;}
    if(q->request_id==5)row.dyes[1].dye_id.value=0;
    return GWL_PARTIAL;
}
namespace ManualFixture {
unsigned submissions=0;
enum class Failure { None, Partial, DuplicateName, DuplicateId, MissingActive, BadReceipt, Busy, SharedRoster, SharedSubmit };
Failure failure=Failure::None;
GWL_Status GWL_CALL Roster(uint32_t token,const GWL_Request* request,GWL_Result* result,
    GWL_RosterRow* rows,uint32_t capacity){
    assert(token==1&&capacity==GWL_MAX_ROSTER);
    if(failure==Failure::SharedRoster)return GWL_INCOMPATIBLE_SHARED_LAYOUT;
    result->size=sizeof(*result);
    result->count=2;
    result->context=request->context;
    result->request_id=request->request_id;
    rows[0].selection_id=12;
    rows[1].selection_id=failure==Failure::DuplicateId?12:13;
    std::memcpy(rows[0].character,"Fixture",8);
    if(failure==Failure::MissingActive)rows[0].character[0]='X';
    std::memcpy(rows[1].character,failure==Failure::DuplicateName?"Fixture":"Another",8);
    return failure==Failure::Partial?GWL_PARTIAL:GWL_OK;
}
GWL_Status GWL_CALL Submit(uint32_t token,const GWL_LoadRequest* request,GWL_LoadReceipt* receipt){
    ++submissions;
    assert(token==1&&request->roster_request_id==1&&request->request.request_id==2);
    assert(request->selection_id==13&&std::strcmp(request->target,"Another")==0);
    if(failure==Failure::Busy)return GWL_BUSY;
    if(failure==Failure::SharedSubmit)return GWL_INCOMPATIBLE_SHARED_LAYOUT;
    receipt->size=sizeof(*receipt);
    receipt->request_id=failure==Failure::BadReceipt?1:2;
    return GWL_OK;
}
void Check(GWL_Request roster){
    auto action=roster;
    ++action.request_id;
    GWL_ApiV1_1 api{};
    api.base.info.capabilities=GWL_CAP_FAST_LOAD|GWL_CAP_BENIGN_ECHO;
    api.read_load_roster=Roster;
    unsigned samples=0,expire=0;
    auto current=[&]()->std::optional<GWL_Context>{
        if(++samples==expire)return {};
        return roster.context;
    };
    auto issue=[&](std::string_view target){
        samples=0;
        return Detail::InvokeManualLoad(api,1,roster,action,target,current);
    };
    assert(issue("Another")==GWL_UNAVAILABLE);
    api.fast_load=Submit;
    assert(issue("Fixture")==GWL_INVALID_ARGUMENT);
    assert(issue("Missing")==GWL_INELIGIBLE);
    for(auto mode:{Failure::Partial,Failure::DuplicateName,Failure::DuplicateId,Failure::MissingActive}){
        failure=mode;
        assert(issue("Another")!=GWL_OK);
    }
    failure=Failure::None;
    expire=3;
    assert(issue("Another")==GWL_CONTEXT_CHANGED&&submissions==0);
    expire=0;
    assert(issue("Another")==GWL_OK&&submissions==1);
    failure=Failure::BadReceipt;
    assert(issue("Another")==GWL_NOT_CONFIRMED&&submissions==2);
    failure=Failure::Busy;
    assert(issue("Another")==GWL_BUSY&&submissions==3);
    failure=Failure::SharedRoster;
    assert(issue("Another")==GWL_INCOMPATIBLE_SHARED_LAYOUT&&submissions==3);
    failure=Failure::SharedSubmit;
    assert(issue("Another")==GWL_INCOMPATIBLE_SHARED_LAYOUT&&submissions==4);
}
}
void QualifyScopedObservation(GWL_Request q){
    auto current=[&]()->std::optional<GWL_Context>{return q.context;};
    auto build=[&](GWL_ConfigurationScope scope){
        return Detail::InvokeScopedRead<GWL_BuildRow,GWL_MAX_TEMPLATES>(ScopedBuildFixture,1,q,scope,2,current);
    };
    q.request_id=1;
    const auto active=build(GWL_CONFIGURATION_ACTIVE);
    assert(active.disposition==ReadDisposition::Accepted&&active.rows.size()==1&&active.rows[0].index==2);
    const auto all=build(GWL_CONFIGURATION_ALL);
    assert(all.disposition==ReadDisposition::Accepted&&all.rows.size()==2);
    assert(build(0).disposition==ReadDisposition::InvalidPayload);
    for(auto id:{2u,3u,4u}){
        q.request_id=id;
        const auto bad=build(GWL_CONFIGURATION_ACTIVE);
        assert(bad.disposition==ReadDisposition::InvalidPayload&&bad.rows.empty());
    }
    q.request_id=1;
    const auto missing=Detail::InvokeScopedRead<GWL_BuildRow,GWL_MAX_TEMPLATES>(nullptr,1,q,GWL_CONFIGURATION_ACTIVE,2,current);
    assert(missing.disposition==ReadDisposition::Unavailable&&missing.rows.empty());
    auto gear=[&]{return Detail::InvokeScopedRead<GWL_EquipmentRow,GWL_MAX_EQUIPMENT_ROWS>(
        ScopedEquipmentFixture,1,q,GWL_CONFIGURATION_ACTIVE,2,current);};
    assert(gear().disposition==ReadDisposition::Accepted);
    q.request_id=2;
    assert(gear().disposition==ReadDisposition::InvalidPayload);
    q.request_id=3;
    const auto legacy=gear();
    q.request_id=4;
    const auto appearance=gear();
    assert(legacy.disposition==ReadDisposition::Accepted&&appearance.disposition==ReadDisposition::Accepted);
    assert(legacy.rows.size()==2&&appearance.rows.size()==2);
    assert(legacy.rows[0].item_id.value==appearance.rows[0].item_id.value&&legacy.rows[0].stat_id.value==appearance.rows[0].stat_id.value);
    assert(legacy.rows[0].skin_id.state==GWL_VALUE_UNKNOWN&&appearance.rows[0].skin_id.state==GWL_VALUE_KNOWN&&appearance.rows[0].skin_id.value==200);
    q.request_id=5;
    assert(gear().disposition==ReadDisposition::InvalidPayload); // skin on an unknown position
    auto dyeRead=[&]{return Detail::InvokeScopedRead<GWL_EquipmentAppearanceRow,GWL_MAX_EQUIPMENT_ROWS>(
        AppearanceFixture,1,q,GWL_CONFIGURATION_ACTIVE,2,current);};
    q.request_id=1;const auto colors=dyeRead();
    assert(colors.disposition==ReadDisposition::Accepted&&colors.rows.size()==1&&colors.rows[0].dyes[1].dye_id.value==1);
    for(auto id:{2u,3u,4u,5u}){q.request_id=id;assert(dyeRead().disposition==ReadDisposition::InvalidPayload);}
    unsigned samples=0;
    auto changing=[&]()->std::optional<GWL_Context>{auto c=q.context;if(++samples==2)++c.character_generation;return c;};
    q.request_id=1;
    const auto changed=Detail::InvokeScopedRead<GWL_BuildRow,GWL_MAX_TEMPLATES>(
        ScopedBuildFixture,1,q,GWL_CONFIGURATION_ACTIVE,2,changing);
    assert(changed.disposition==ReadDisposition::ContextChanged&&changed.rows.empty());
}
void QualifyObservation(GWL_Request q){
    auto current=[&]()->std::optional<GWL_Context>{return q.context;};
    auto read=[&](uint32_t capacity=2){
        return Detail::InvokeRead<GWL_WalletRow,GWL_MAX_CURRENCIES>(ObservationWallet,1,q,capacity,current);
    };
    auto r=read();
    assert(r.disposition==ReadDisposition::Accepted&&r.status==GWL_PARTIAL&&r.rows.size()==2);
    assert(r.rows[0].balance.state==GWL_VALUE_KNOWN&&r.rows[0].balance.value==0);
    assert(r.rows[1].balance.state==GWL_VALUE_UNKNOWN);
    for(auto id:{2u,3u,4u,5u,7u}){
        q.request_id=id;r=read();
        assert(r.disposition==ReadDisposition::InvalidPayload&&r.rows.empty()&&r.result.size==0);
    }
    q.request_id=6;r=read();
    assert(r.disposition==ReadDisposition::ProviderStatus&&r.status==GWL_UNAVAILABLE&&r.rows.empty());
    q.request_id=8;r=read();
    assert(r.disposition==ReadDisposition::Accepted&&r.status==GWL_OK&&r.rows.empty());
    q.request_id=9;r=read();assert(r.disposition==ReadDisposition::Accepted&&r.status==GWL_OK&&r.rows.size()==2);
    assert(read(0).disposition==ReadDisposition::InvalidPayload);
    assert(read(GWL_MAX_CURRENCIES+1).disposition==ReadDisposition::InvalidPayload);
    unsigned samples=0;
    auto changes=[&]()->std::optional<GWL_Context>{
        auto c=q.context;if(++samples==2)++c.account_generation;return c;
    };
    r=Detail::InvokeRead<GWL_WalletRow,GWL_MAX_CURRENCIES>(ObservationWallet,1,q,2,changes);
    assert(samples==2&&r.disposition==ReadDisposition::ContextChanged&&r.rows.empty());
    auto absent=[]()->std::optional<GWL_Context>{return {};};
    r=Detail::InvokeRead<GWL_WalletRow,GWL_MAX_CURRENCIES>(ObservationWallet,1,q,2,absent);
    assert(r.disposition==ReadDisposition::ContextChanged&&r.rows.empty());
    r=Detail::InvokeRead<GWL_WalletRow,GWL_MAX_CURRENCIES>(nullptr,1,q,2,current);
    assert(r.disposition==ReadDisposition::Unavailable&&r.rows.empty());
}
GWL_Status GWL_CALL ObservationArmory(uint32_t token,const GWL_Request* q,GWL_Result* out,GWL_ArmoryRow* rows,uint32_t capacity){
    assert(token==1&&q&&out&&rows&&capacity==3);
    out->size=sizeof(*out);out->request_id=q->request_id;out->context=q->context;
    out->count=3;
    rows[0]={10,0,{GWL_VALUE_KNOWN,0}};
    rows[1]={20,0,{GWL_VALUE_UNKNOWN,0}};
    rows[2]={30,0,{GWL_VALUE_KNOWN,7}};
    switch(q->request_id){
    case 2:out->count=2;return GWL_PARTIAL;
    case 3:rows[1].item_id=10;break;
    case 4:rows[1].unlocked.value=42;break;
    case 5:out->count=0;break;
    case 6:++out->context.account_generation;break;
    }
    return GWL_OK;
}
void QualifyArmoryObservation(GWL_Request q){
    auto current=[&]()->std::optional<GWL_Context>{return q.context;};
    auto read=[&]{return Detail::InvokeArmoryRead(ObservationArmory,1,q,3,current);};
    const auto legacy=NegotiateArmoryInterface(FixtureDiscover);
    assert(legacy.achievements.instances.vault.extended.location.appearance.scoped.observation.base.abi_minor==GWL_ABI_MINOR);
    assert(!legacy.read_armory);
    auto r=read();
    assert(r.disposition==ReadDisposition::Accepted&&r.status==GWL_OK&&r.rows.size()==3);
    assert(r.rows[0].unlocked.state==GWL_VALUE_KNOWN&&r.rows[0].unlocked.value==0);
    assert(r.rows[1].unlocked.state==GWL_VALUE_UNKNOWN);
    assert(r.rows[2].unlocked.state==GWL_VALUE_KNOWN&&r.rows[2].unlocked.value==7);
    q.request_id=2;r=read();
    assert(r.disposition==ReadDisposition::Accepted&&r.status==GWL_PARTIAL&&r.rows.size()==2);
    for(auto id:{3u,4u,5u,6u}){
        q.request_id=id;r=read();
        assert(r.disposition==ReadDisposition::InvalidPayload&&r.rows.empty());
    }
    assert(Detail::InvokeArmoryRead(nullptr,1,q,3,current).disposition==ReadDisposition::Unavailable);
    FailurePolicy failure;
    const auto now=FailurePolicy::Clock::time_point{}+std::chrono::seconds(1);
    assert(failure.Claim(GWL_CAP_LEGENDARY_ARMORY,now)==GWL_OK);
    failure.Finish(GWL_CAP_LEGENDARY_ARMORY,GWL_INCOMPATIBLE_LAYOUT,now);
    const uint64_t advertised=GWL_CAP_LEGENDARY_ARMORY|GWL_CAP_BANK;
    assert(failure.EvidenceMask(advertised)==GWL_CAP_BANK);
    assert(failure.Available(advertised,now)==GWL_CAP_BANK);
}
// Manifest-independent negotiation must retain the same capability policy.
unsigned localProbeCalls=0;
GWL_Status GWL_CALL LocalMalformedDiscover(uint32_t major,uint32_t minor,uint32_t capacity,GWL_Api* out){
    ++localProbeCalls;
    if(minor==GWL_ABI_LOCATION_MINOR)return GWL_OK; // malformed zero prefix
    return FixtureDiscover(major,minor,capacity,out);
}
GWL_Status GWL_CALL LocalErrorDiscover(uint32_t major,uint32_t minor,uint32_t capacity,GWL_Api* out){
    ++localProbeCalls;
    if(minor==GWL_ABI_LOCATION_MINOR)return GWL_INVALID_ARGUMENT;
    return FixtureDiscover(major,minor,capacity,out);
}
GWL_Status GWL_CALL LocalScopedDiscover(uint32_t major,uint32_t minor,uint32_t capacity,GWL_Api* out){
    if(minor!=GWL_ABI_SCOPED_MINOR)return GWL_INCOMPATIBLE_ABI;
    if(capacity!=sizeof(GWL_ApiV1_2))return GWL_INVALID_ARGUMENT;
    GWL_ApiV1_2 api{};
    if(FixtureDiscover(major,GWL_ABI_MINOR,sizeof(GWL_Api),&api.observation.base)!=GWL_OK)return GWL_INVALID_ARGUMENT;
    api.observation.base.size=sizeof(api);api.observation.base.abi_minor=minor;
    std::memcpy(out,&api,sizeof(api));return GWL_OK;
}
GWL_Status GWL_CALL LocalUnknownMaskDiscover(uint32_t major,uint32_t minor,uint32_t capacity,GWL_Api* out){
    const auto status=LocalScopedDiscover(major,minor,capacity,out);
    if(status==GWL_OK)out->info.capabilities|=UINT64_C(1)<<63;
    return status;
}
void QualifyLocalNegotiation(){
    const auto legacy=NegotiateCompatibleInterface(FixtureDiscover);
    assert(legacy.appearance.scoped.observation.base.abi_minor==GWL_ABI_MINOR);
    assert(!legacy.appearance.scoped.read_scoped_build&&!legacy.appearance.read_scoped_appearance&&!legacy.read_locations);
    const auto scoped=NegotiateCompatibleInterface(LocalScopedDiscover);
    assert(scoped.appearance.scoped.observation.base.abi_minor==GWL_ABI_SCOPED_MINOR);
    Reject("interface_export",[]{NegotiateCompatibleInterface(nullptr);});
    Reject("interface_discovery",[]{NegotiateCompatibleInterface(IncompatibleDiscover);});
    localProbeCalls=0;
    Reject("interface_abi",[]{NegotiateCompatibleInterface(LocalMalformedDiscover);});
    assert(localProbeCalls==1);
    localProbeCalls=0;
    Reject("interface_discovery",[]{NegotiateCompatibleInterface(LocalErrorDiscover);});
    assert(localProbeCalls==1);
    Reject("interface_capabilities",[]{NegotiateCompatibleInterface(LocalUnknownMaskDiscover);});
}
// Exercise the same prefix and capability validation primitives used by negotiation.
void ValidateScoped(const GWL_ApiV1_2& api,uint64_t mask){
    ValidateInterfacePrefix(api.observation.base,sizeof(api),GWL_ABI_SCOPED_MINOR,mask);
    Require(ScopedAdmittedMask(mask)&&gwl_contract::capabilities(api,mask),"interface_capabilities");
}
void ValidateTyped(const GWL_ApiV1_1& api,uint64_t mask){
    ValidateInterfacePrefix(api.base,sizeof(api),GWL_ABI_OBSERVATION_MINOR,mask);
    Require(mask==TypedAdmittedMask&&gwl_contract::capabilities(api,mask),"interface_capabilities");
}

namespace ExtendedHostFixture {
GWL_ApiV1_6 fixture{};
uint32_t maxMinor=6, probes=0, calls=0;
bool malformedDiscovery=false;
GWL_Status GWL_CALL Discover(uint32_t major,uint32_t minor,uint32_t cap,GWL_Api* out){
    ++probes;
    if(major!=GWL_ABI_MAJOR||minor>maxMinor||minor<4)return GWL_INCOMPATIBLE_ABI;
    auto api=fixture;auto& base=api.extended.location.appearance.scoped.observation.base;
    const auto size=minor==6?sizeof(api):minor==5?sizeof(api.extended):sizeof(api.extended.location);
    if(cap!=size)return GWL_INVALID_ARGUMENT;
    base.size=static_cast<uint32_t>(size);base.abi_minor=minor;
    if(minor<6)base.info.capabilities&=~GWL_CAP_INDEPENDENT_VAULT;
    if(minor<5)base.info.capabilities&=~GWL_CAP_EXTENDED_FIELDS;
    if(malformedDiscovery)base.info.capabilities|=UINT64_C(1)<<63;
    std::memcpy(out,&api,size);return GWL_OK;
}
void Receipt(const GWL_Request* q,GWL_Result* out,uint32_t n){
    ++calls;out->size=sizeof(*out);out->request_id=q->request_id;out->context=q->context;out->count=n;
}
void Check(GWL_ApiV1_4 legacy,GWL_Request q){
    fixture={};fixture.extended.location=legacy;
    auto& ext=fixture.extended;auto& base=ext.location.appearance.scoped.observation.base;
    base.info.capabilities=LocationMask|GWL_CAP_EXTENDED_FIELDS|GWL_CAP_INDEPENDENT_VAULT;
    ext.read_extended_build=[](uint32_t,const GWL_Request* q,GWL_ConfigurationScope,GWL_Result* out,GWL_ExtendedBuildRow* r,uint32_t)->GWL_Status{
        Receipt(q,out,1);if(q->request_id==4)return GWL_BUSY;
        r->build.index=2;r->build.active={GWL_VALUE_KNOWN,1};r->build.skills[0]={GWL_VALUE_KNOWN,42};
        r->aquatic.applicability=GWL_APPLICABLE;r->aquatic.skills[0]={GWL_VALUE_KNOWN,0};
        if(q->request_id==2)r->aquatic.skills[1].value=9;
        if(q->request_id==3){r->ranger.applicability=GWL_APPLICABLE;r->ranger.pets[0]={GWL_VALUE_KNOWN,0};}
        return GWL_PARTIAL;
    };
    ext.read_extended_equipment=[](uint32_t,const GWL_Request* q,GWL_ConfigurationScope,GWL_Result* out,GWL_ExtendedEquipmentRow* r,uint32_t)->GWL_Status{
        Receipt(q,out,2);auto& e=r[0].appearance.equipment;
        e.template_index=2;e.active={GWL_VALUE_KNOWN,1};e.slot=GWL_EQUIP_COAT;
        e.state=GWL_SLOT_OCCUPIED;e.item_id={GWL_VALUE_KNOWN,100};
        e.upgrades[0]={GWL_VALUE_KNOWN,0};r[0].sockets.upgrades[0]=GWL_APPLICABLE;
        e.upgrades[1]={GWL_VALUE_KNOWN,9};e.infusions[0]={GWL_VALUE_KNOWN,0};
        r[0].sockets.infusions[1]=GWL_INAPPLICABLE;
        auto& empty=r[1].appearance.equipment;empty.template_index=2;empty.active=e.active;
        empty.slot=GWL_EQUIP_RELIC;empty.state=GWL_SLOT_EMPTY;
        if(q->request_id==2)r[0].sockets.upgrades[1]=GWL_INAPPLICABLE;
        if(q->request_id==3)r[1]=r[0];
        return GWL_PARTIAL;
    };
    ext.read_bound_inventory=[](uint32_t,const GWL_Request* q,GWL_Result* out,GWL_BoundItemRow* r,uint32_t)->GWL_Status{
        Receipt(q,out,q->request_id>=5?0:2);
        if(q->request_id==4)return GWL_UNAVAILABLE;
        if(q->request_id>=5)return q->request_id==5?GWL_OK:GWL_PARTIAL;
        auto& i=r[0].item;i.kind=GWL_BAG_POSITION;i.state=GWL_SLOT_OCCUPIED;
        i.item_id={GWL_VALUE_KNOWN,100};i.quantity={GWL_VALUE_KNOWN,1};
        auto& b=r[0].binding;b.account_bound=b.character_bound=b.acquire_policy={GWL_VALUE_KNOWN,0};
        b.owner_state=GWL_OWNER_INAPPLICABLE;r[1].item.kind=GWL_ITEM_POSITION;r[1].item.state=GWL_SLOT_EMPTY;
        if(q->request_id==2)b.owner_state=GWL_OWNER_KNOWN;
        if(q->request_id==3)r[1]=r[0];
        return GWL_PARTIAL;
    };
    ext.read_bound_shared_inventory=ext.read_bound_bank=ext.read_bound_inventory;
    ext.read_extended_pets=[](uint32_t,const GWL_Request* q,GWL_Result* out,GWL_PetRow* r,uint32_t)->GWL_Status{
        Receipt(q,out,3);r[0]={GWL_PET_ROSTER,0,{GWL_VALUE_KNOWN,1},{GWL_VALUE_KNOWN,1}};
        r[1]={GWL_PET_ROSTER,0,{GWL_VALUE_KNOWN,2},{GWL_VALUE_KNOWN,0}};
        r[2]={GWL_PET_EQUIPPED,0,{GWL_VALUE_KNOWN,0},{}};
        if(q->request_id==2)r[1].pet_id=r[0].pet_id;
        return GWL_PARTIAL;
    };
    fixture.read_independent_vault=[](uint32_t,const GWL_Request* q,GWL_Result* out,GWL_VaultObservation* r,uint32_t)->GWL_Status{
        Receipt(q,out,4);r[0].group=GWL_VAULT_DAILY;r[0].membership=GWL_VAULT_MEMBERSHIP_COMPLETE;
        r[0].objective_count=1;r[0].period_end_unix_ms={GWL_VALUE_KNOWN,0,400000};
        r[1].group=GWL_VAULT_DAILY;r[1].objective_id=10;r[1].period_end_unix_ms=r[0].period_end_unix_ms;
        r[1].required={GWL_VALUE_KNOWN,5};r[1].progress=r[1].completed=r[1].claimed={GWL_VALUE_KNOWN,0};
        r[2].group=GWL_VAULT_WEEKLY;r[2].membership=GWL_VAULT_MEMBERSHIP_COMPLETE;r[2].period_end_unix_ms=r[0].period_end_unix_ms;
        r[3].group=GWL_VAULT_SPECIAL;
        if(q->request_id==2)r[0].objective_count=2;
        if(q->request_id==3)r[1].claimed.value=1;
        return GWL_PARTIAL;
    };
    maxMinor=6;probes=0;malformedDiscovery=false;
    auto api=NegotiateHostInterface(Discover);assert(probes==1&&Detail::Advertised(api)==base.info.capabilities);
    maxMinor=5;probes=0;assert(!NegotiateHostInterface(Discover).read_independent_vault&&probes==2);
    maxMinor=4;probes=0;auto old=NegotiateHostInterface(Discover);assert(probes==3&&!old.extended.read_extended_build);
    maxMinor=6;probes=0;malformedDiscovery=true;Reject("interface_capabilities",[]{NegotiateHostInterface(Discover);});assert(probes==1);
    malformedDiscovery=false;auto saved=ext.read_extended_build;ext.read_extended_build=nullptr;
    Reject("interface_capabilities",[]{NegotiateHostInterface(Discover);});ext.read_extended_build=saved;
    auto current=[&]()->std::optional<GWL_Context>{return q.context;};
    auto build=[&](const auto& a){return Detail::ReadBuildSelected(a,1,q,GWL_CONFIGURATION_ACTIVE,2,current);};
    calls=0;auto b=build(api);assert(calls==1&&b.disposition==ReadDisposition::Accepted&&b.rows.size()==1);
    assert(ObservedValue(b.rows[0].aquatic.skills[0])==std::optional<uint32_t>{0});
    assert(!ObservedValue(b.rows[0].aquatic.skills[1])&&ObservedValue(b.rows[0].build.skills[0])==uint32_t{42});
    auto prior=build(old);assert(calls==1&&prior.disposition==ReadDisposition::Accepted&&!prior.extensionCapabilities);
    assert(!ObservedValue(prior.rows[0].aquatic.skills[0]));
    q.request_id=2;assert(build(api).malformedReply);q.request_id=4;assert(build(api).status==GWL_BUSY&&calls==3);
    auto subset=api;subset.extended.location.appearance.scoped.observation.base.info.capabilities&=~GWL_CAP_RANGER_SELECTIONS;
    q.request_id=3;assert(build(subset).malformedReply);q.request_id=1;
    auto gear=[&](const auto& a){return Detail::ReadEquipmentSelected(a,1,q,GWL_CONFIGURATION_ACTIVE,2,current);};
    auto g=gear(api);assert(g.disposition==ReadDisposition::Accepted&&g.rows.size()==2);
    const auto& e=g.rows[0];assert(InterpretSocket(e.sockets.upgrades[0],e.appearance.equipment.upgrades[0])==SocketEvidence::Unused);
    assert(InterpretSocket(e.sockets.upgrades[1],e.appearance.equipment.upgrades[1])==SocketEvidence::Installed);
    assert(InterpretSocket(e.sockets.infusions[0],e.appearance.equipment.infusions[0])==SocketEvidence::Unknown);
    assert(InterpretSocket(e.sockets.infusions[1],e.appearance.equipment.infusions[1])==SocketEvidence::Inapplicable);
    assert(g.rows[1].appearance.equipment.state==GWL_SLOT_EMPTY&&gear(old).disposition==ReadDisposition::Accepted);
    q.request_id=2;assert(gear(api).malformedReply);q.request_id=3;assert(gear(api).malformedReply);q.request_id=1;
    for(auto bit:{GWL_CAP_INVENTORY_BINDING,GWL_CAP_SHARED_BINDING,GWL_CAP_BANK_BINDING}){
        auto items=[&](const auto& a){return Detail::ReadItemsSelected(a,1,bit,a.extended.read_bound_inventory,
            a.extended.location.appearance.scoped.observation.read_inventory,q,2,current);};
        auto i=items(api);assert(i.disposition==ReadDisposition::Accepted&&i.rows.size()==2);
        auto binding=DecodeBinding(i.rows[0].binding);assert(binding&&binding->accountBound==std::optional<bool>{false});
        assert(binding->characterBound==std::optional<bool>{false}&&binding->acquirePolicy==std::optional<uint32_t>{0});
        assert(!binding->usePolicy&&!binding->owner&&binding->ownerState==GWL_OWNER_INAPPLICABLE);
        assert(i.rows[1].item.state==GWL_SLOT_EMPTY&&items(old).status==GWL_UNAVAILABLE);
        q.request_id=2;assert(items(api).malformedReply);q.request_id=3;assert(items(api).malformedReply);
        q.request_id=4;assert(items(api).status==GWL_UNAVAILABLE);
        q.request_id=5;assert(CompleteEmpty(items(api)));q.request_id=6;assert(!CompleteEmpty(items(api)));q.request_id=1;
    }
    auto pets=Detail::ReadPetsSelected(api,1,q,4,current);assert(pets.disposition==ReadDisposition::Accepted&&pets.rows.size()==3);
    assert(ObservedFlag(pets.rows[1].unlocked)==std::optional<bool>{false});
    assert(ObservedValue(pets.rows[2].pet_id)==std::optional<uint32_t>{0});
    q.request_id=2;assert(Detail::ReadPetsSelected(api,1,q,4,current).malformedReply);q.request_id=1;
    auto v=Detail::ReadVaultSelected(api,1,q,{},current);assert(v.disposition==ReadDisposition::Accepted&&v.rows.size()==4);
    const auto& objective=std::get<GWL_VaultObservation>(v.rows[1]);
    assert(ObservedValue(objective.progress)==std::optional<uint32_t>{0}&&ObservedFlag(objective.claimed)==std::optional<bool>{false});
    const auto& empty=std::get<GWL_VaultObservation>(v.rows[2]);
    assert(CurrentCompleteVaultMembership(empty,399000)&&!CurrentCompleteVaultMembership(empty,400000));
    assert(!CurrentCompleteVaultMembership(std::get<GWL_VaultObservation>(v.rows[3]),399000));
    const std::vector<GWL_VaultExpected> expected{{GWL_VAULT_DAILY,10,5,0,400000}};
    auto compat=Detail::ReadVaultCompatible(api,1,q,expected,2,current);
    assert(compat.disposition==ReadDisposition::Accepted&&compat.rows.size()==1&&compat.rows[0].progress.value==0);
    assert(Detail::ReadVaultSelected(old,1,q,expected,current).status==GWL_UNAVAILABLE);
    q.request_id=2;assert(Detail::ReadVaultSelected(api,1,q,{},current).malformedReply);
    q.request_id=3;assert(Detail::ReadVaultSelected(api,1,q,{},current).malformedReply);q.request_id=1;
    unsigned samples=0;
    auto retired=[&]()->std::optional<GWL_Context>{return ++samples==1?std::optional<GWL_Context>{q.context}:std::nullopt;};
    assert(Detail::ReadBuildSelected(api,1,q,GWL_CONFIGURATION_ACTIVE,2,retired).disposition==ReadDisposition::ContextChanged);
    assert(Detail::ReadBuildSelected(api,0,q,GWL_CONFIGURATION_ACTIVE,2,current).disposition==ReadDisposition::Unavailable);
    FailurePolicy failures;const auto now=FailurePolicy::Clock::now();
    assert(failures.Claim(GWL_CAP_BUILD,now)==GWL_OK&&failures.Claim(GWL_CAP_AQUATIC_SKILLS,now)==GWL_BUSY);
    failures.RetireClaims();assert(failures.Claim(GWL_CAP_AQUATIC_SKILLS,now)==GWL_OK);
    failures.Finish(GWL_CAP_BUILD,GWL_INCOMPATIBLE_LAYOUT,now);
    assert(!failures.Available(GWL_CAP_EXTENDED_BUILD|GWL_CAP_BUILD,now));
}
} // namespace ExtendedHostFixture

void QualifyInterface(){
    QualifyLocalNegotiation();
    auto api=NegotiateCompatibleInterface(FixtureDiscover).appearance.scoped.observation.base;
    auto wrong=api;wrong.size-=1;
    Reject("interface_abi",[&]{ValidateInterfacePrefix(wrong,sizeof(GWL_Api),GWL_ABI_MINOR,GWL_CAP_BENIGN_ECHO);});
    wrong=api;wrong.abi_minor+=1;
    Reject("interface_abi",[&]{ValidateInterfacePrefix(wrong,sizeof(GWL_Api),GWL_ABI_MINOR,GWL_CAP_BENIGN_ECHO);});
    wrong=api;wrong.reserved=1;
    Reject("interface_abi",[&]{ValidateInterfacePrefix(wrong,sizeof(GWL_Api),GWL_ABI_MINOR,GWL_CAP_BENIGN_ECHO);});
    wrong=api;wrong.info.capabilities|=UINT64_C(2);
    Reject("interface_info",[&]{ValidateInterfacePrefix(wrong,sizeof(GWL_Api),GWL_ABI_MINOR,GWL_CAP_BENIGN_ECHO);});
    wrong=api;wrong.info.reserved[6]=1;
    Reject("interface_info",[&]{ValidateInterfacePrefix(wrong,sizeof(GWL_Api),GWL_ABI_MINOR,GWL_CAP_BENIGN_ECHO);});
    wrong=api;wrong.info.commit[40]='0';
    Reject("interface_identity",[&]{ValidateInterfacePrefix(wrong,sizeof(GWL_Api),GWL_ABI_MINOR,GWL_CAP_BENIGN_ECHO);});
    wrong=api;wrong.info.commit[0]='G';
    Reject("interface_identity",[&]{ValidateInterfacePrefix(wrong,sizeof(GWL_Api),GWL_ABI_MINOR,GWL_CAP_BENIGN_ECHO);});
    wrong=api;wrong.echo=nullptr;
    Reject("interface_functions",[&]{ValidateInterfacePrefix(wrong,sizeof(GWL_Api),GWL_ABI_MINOR,GWL_CAP_BENIGN_ECHO);});
    GWL_ApiV1_1 extended{};extended.base=api;
    extended.base.size=sizeof(extended);extended.base.abi_minor=GWL_ABI_OBSERVATION_MINOR;

    const auto scoped=GWL_CAP_BENIGN_ECHO;
    GWL_ApiV1_2 v2{};v2.observation.base=api;
    v2.observation.base.size=sizeof(v2);v2.observation.base.abi_minor=GWL_ABI_SCOPED_MINOR;
    ValidateScoped(v2,scoped);
    v2.read_scoped_build=ScopedBuildFixture;
    Reject("interface_capabilities",[&]{ValidateScoped(v2,scoped);});

    const auto config=ScopedConfigurationMask;
    v2.observation.base.info.capabilities=ScopedConfigurationMask;
    Reject("interface_capabilities",[&]{ValidateScoped(v2,config);});
    v2.read_scoped_equipment=ScopedEquipmentFixture;
    ValidateScoped(v2,config);
    Reject("interface_info",[&]{ValidateScoped(v2,scoped);});
    v2.observation.base.info.capabilities|=GWL_CAP_INVENTORY;
    Reject("interface_info",[&]{ValidateScoped(v2,config);});

    const auto initial=ScopedInitialMask;
    v2.observation.base.info.capabilities=ScopedInitialMask;
    v2.observation.read_inventory=[](uint32_t,const GWL_Request*,GWL_Result*,GWL_ItemRow*,uint32_t)->GWL_Status{return GWL_UNAVAILABLE;};
    v2.observation.read_load_roster=ManualFixture::Roster;
    Reject("interface_capabilities",[&]{ValidateScoped(v2,initial);});
    v2.observation.fast_load=ManualFixture::Submit;
    ValidateScoped(v2,initial);
    Reject("interface_info",[&]{ValidateScoped(v2,config);});

    const auto storage=ScopedStorageMask;
    v2.observation.base.info.capabilities=ScopedStorageMask;
    Reject("interface_capabilities",[&]{ValidateScoped(v2,storage);});
    v2.observation.read_bank=v2.observation.read_inventory;
    Reject("interface_capabilities",[&]{ValidateScoped(v2,storage);});
    v2.observation.read_shared_inventory=v2.observation.read_inventory;
    ValidateScoped(v2,storage);
    Reject("interface_info",[&]{ValidateScoped(v2,initial);});

    const auto material=ScopedMaterialMask;
    v2.observation.base.info.capabilities=ScopedMaterialMask;
    Reject("interface_capabilities",[&]{ValidateScoped(v2,material);});
    v2.observation.read_materials=[](uint32_t,const GWL_Request*,GWL_Result*,GWL_MaterialRow*,uint32_t)->GWL_Status{return GWL_UNAVAILABLE;};
    ValidateScoped(v2,material);
    Reject("interface_info",[&]{ValidateScoped(v2,storage);});

    const auto pets=ScopedPetMask;
    v2.observation.base.info.capabilities=ScopedPetMask;
    Reject("interface_capabilities",[&]{ValidateScoped(v2,pets);});
    v2.observation.read_pets=[](uint32_t,const GWL_Request*,GWL_Result*,GWL_PetRow*,uint32_t)->GWL_Status{return GWL_UNAVAILABLE;};
    ValidateScoped(v2,pets);
    Reject("interface_info",[&]{ValidateScoped(v2,material);});

    const auto walletManifest=ScopedWalletMask;
    v2.observation.base.info.capabilities=ScopedWalletMask;
    Reject("interface_capabilities",[&]{ValidateScoped(v2,walletManifest);});
    v2.observation.read_wallet=FixtureReadWallet;
    ValidateScoped(v2,walletManifest);

    const auto vaultManifest=ScopedVaultMask;
    v2.observation.base.info.capabilities=ScopedVaultMask;
    Reject("interface_capabilities",[&]{ValidateScoped(v2,vaultManifest);});
    v2.observation.read_vault=[](uint32_t,const GWL_Request*,const GWL_VaultExpected*,uint32_t,GWL_Result*,GWL_VaultRow*,uint32_t)->GWL_Status{return GWL_UNAVAILABLE;};
    ValidateScoped(v2,vaultManifest);
    GWL_ApiV1_3 v3{};v3.scoped=v2;
    v3.scoped.observation.base.size=sizeof(v3);v3.scoped.observation.base.abi_minor=GWL_ABI_APPEARANCE_MINOR;
    v3.scoped.observation.base.info.capabilities=AppearanceMask;
    v3.read_scoped_appearance=AppearanceFixture;
    assert(!gwl_contract::capabilities(v3,AppearanceMask));
    v3.scoped.read_scoped_equipment=nullptr;
    assert(gwl_contract::capabilities(v3,AppearanceMask));
    GWL_ApiV1_4 v4{};v4.appearance=v3;
    v4.appearance.scoped.observation.base.info.capabilities=LocationMask;
    assert(!gwl_contract::capabilities(v4,LocationMask));
    v4.read_locations=[](uint32_t,const GWL_Request*,GWL_Result*,GWL_LocationRow*,uint32_t)->GWL_Status{return GWL_UNAVAILABLE;};
    assert(gwl_contract::capabilities(v4,LocationMask));
    assert(!gwl_contract::capabilities(v4,AppearanceMask));
    {
        GWL_Request q{};q.size=sizeof(q);q.request_id=1;q.context.size=sizeof(q.context);
        q.context.map_id=42;q.context.session_generation=q.context.account_generation=q.context.character_generation=q.context.credential_generation=1;
        std::memcpy(q.context.character,"Active",6);
        unsigned calls=0;
        auto current=[&]()->std::optional<GWL_Context>{++calls;return q.context;};
        assert(Detail::InvokeLocationRead(nullptr,1,q,2,current).disposition==ReadDisposition::Unavailable&&calls==0);
        auto good=[](uint32_t,const GWL_Request* request,GWL_Result* result,GWL_LocationRow* rows,uint32_t)->GWL_Status{
            result->size=sizeof(*result);result->request_id=request->request_id;result->context=request->context;result->count=2;
            rows[0]={};std::memcpy(rows[0].character,"Active",6);rows[0].state=GWL_LOCATION_KNOWN;rows[0].map_id=42;
            rows[1]={};std::memcpy(rows[1].character,"Other",5);rows[1].state=GWL_LOCATION_KNOWN;rows[1].map_id=5;
            return GWL_PARTIAL;
        };
        auto accepted=Detail::InvokeLocationRead(good,1,q,2,current);
        assert(accepted.disposition==ReadDisposition::Accepted&&accepted.rows.size()==2&&calls==2);
        auto changed=[&]()->std::optional<GWL_Context>{auto c=q.context;++c.character_generation;return c;};
        assert(Detail::InvokeLocationRead(good,1,q,2,changed).disposition==ReadDisposition::ContextChanged);
    }
    Reject("interface_info",[&]{ValidateScoped(v2,walletManifest);});
    v2.observation.base.info.capabilities=ScopedWalletMask;
    Reject("interface_capabilities",[&]{ValidateScoped(v2,walletManifest);});
    v2.observation.read_vault=nullptr;
    ValidateScoped(v2,walletManifest);
    Reject("interface_info",[&]{ValidateScoped(v2,pets);});
    v2.observation.base.info.capabilities=ScopedPetMask;
    Reject("interface_capabilities",[&]{ValidateScoped(v2,pets);});
    v2.observation.read_wallet=nullptr;
    ValidateScoped(v2,pets);
    v2.observation.base.info.capabilities=ScopedMaterialMask;
    Reject("interface_capabilities",[&]{ValidateScoped(v2,material);});
    v2.observation.read_pets=nullptr;
    ValidateScoped(v2,material);
    v2.observation.base.info.capabilities=ScopedStorageMask;
    Reject("interface_capabilities",[&]{ValidateScoped(v2,storage);});
    v2.observation.read_materials=nullptr;
    ValidateScoped(v2,storage);
    v2.observation.read_bank=nullptr;
    Reject("interface_capabilities",[&]{ValidateScoped(v2,storage);});
    v2.observation.read_shared_inventory=nullptr;
    v2.observation.base.info.capabilities=ScopedInitialMask;
    v2.observation.read_inventory=nullptr;
    Reject("interface_capabilities",[&]{ValidateScoped(v2,initial);});

    const auto typed=TypedAdmittedMask;
    ValidateTyped(extended,typed);
    Reject("interface_abi",[&]{ValidateInterfacePrefix(extended.base,sizeof(GWL_Api),GWL_ABI_MINOR,GWL_CAP_BENIGN_ECHO);});
    extended.read_wallet=FixtureReadWallet;
    Reject("interface_capabilities",[&]{ValidateTyped(extended,typed);});
    extended.base.info.capabilities|=GWL_CAP_WALLET;
    Reject("interface_info",[&]{ValidateTyped(extended,typed);});
    extended.read_wallet=nullptr;
    extended.base.info.capabilities=GWL_CAP_BENIGN_ECHO;
    ValidateTyped(extended,typed);
    // Reject stale identity and malformed result extent before adoption.
    GWL_Request q{};q.size=sizeof(q);q.request_id=1;q.context.size=sizeof(q.context);
    q.context.map_id=1;q.context.session_generation=1;q.context.account_generation=2;
    q.context.character_generation=3;q.context.credential_generation=4;
    std::memcpy(q.context.character,"Fixture",8);
    GWL_Result observation{};observation.size=sizeof(observation);observation.count=1;
    observation.request_id=q.request_id;observation.context=q.context;
    assert(gwl_contract::result(GWL_PARTIAL,q,q.context,observation,1,GWL_MAX_CURRENCIES));
    auto changed=q.context;++changed.account_generation;
    assert(!gwl_contract::result(GWL_PARTIAL,q,changed,observation,1,GWL_MAX_CURRENCIES));
    assert(!gwl_contract::result(GWL_OK,q,q.context,observation,0,GWL_MAX_CURRENCIES));
    assert(!gwl_contract::result(GWL_UNAVAILABLE,q,q.context,observation,1,GWL_MAX_CURRENCIES));
    GWL_WalletRow wallet{1,0,{GWL_VALUE_UNKNOWN,0,0}};
    assert(gwl_contract::row(wallet)&&wallet.balance.state==GWL_VALUE_UNKNOWN);
    wallet.balance={GWL_VALUE_KNOWN,0,0};assert(gwl_contract::row(wallet));
    QualifyObservation(q);
    QualifyArmoryObservation(q);
    QualifyScopedObservation(q);
    ExtendedHostFixture::Check(v4,q);
    ManualFixture::Check(q);
    QualifyGameplayContext();
    QualifyLogoutRecovery();
}
} // namespace
int case_live_release_policy(int,char**){
    {
        namespace D=AlterEgo::Live::Diagnostic;
        D::History history;D::Event e;e.capability=GWL_CAP_BUILD;e.stage=D::Stage::Recovery;
        history.Read(e);assert(history.reads.count==0);
        e.stage=D::Stage::ProviderStatus;e.request=1;history.Read(e);
        e.stage=D::Stage::Recovery;e.request=2;history.Read(e);history.Read(e);
        assert(history.reads.count==2&&history.reads.At(0).request==1&&history.reads.At(1).request==2);
        for(uint64_t n=0;n<100;++n){e.request=n;history.Lifecycle(e);}
        assert(history.lifecycle.count==24&&history.lifecycle.At(0).request==76&&history.lifecycle.At(23).request==99);
        namespace L=AlterEgo::Live::ProviderLog;
        const std::string line="2026-12-28T20:01:02.123Z pid=42 start=101 commit=0123456789012345678901234567890123456789 req=12 gen=3 status=7 stage=8 flags=2";
        uint64_t stage=0,flags=0;
        assert(L::Parse(line,42,101,stage,flags)&&stage==8&&flags==2);
        assert(!L::Parse(line,42,102,stage,flags)&&!L::Parse(line,43,101,stage,flags)&&!L::Parse(line+" secret",42,101,stage,flags));
        std::vector<std::string> rows;
        for(int n=0;n<50;++n)L::Collect(rows,line+"\r\n",42,101,false);
        assert(rows.size()==L::MaxRows&&rows.back().find("context ambiguous")!=std::string::npos);
        L::Collect(rows,"incomplete\n"+line,42,101,true);assert(rows.size()==L::MaxRows);
    }

    {
        using namespace std::chrono;
        CaptureQueue queue;
        std::mutex orderMutex;
        std::vector<uint64_t> order;
        std::vector<std::thread> workers;
        std::atomic<unsigned> inside{0};
        const std::vector<uint64_t> domains{GWL_CAP_INVENTORY,GWL_CAP_WALLET,GWL_CAP_BUILD,GWL_CAP_EQUIPMENT,GWL_CAP_VAULT,GWL_CAP_RANGER_PETS,GWL_CAP_SHARED_INVENTORY,GWL_CAP_MATERIALS,GWL_CAP_CHARACTER_LOCATION,GWL_CAP_LEGENDARY_ARMORY};
        {
            CaptureQueue::Lease held(queue,GWL_CAP_BANK);
            uint64_t waiting=0;
            for(const auto bit:domains){
                workers.emplace_back([&,bit]{
                    CaptureQueue::Lease lease(queue,bit);
                    assert(++inside==1);
                    {std::lock_guard lock(orderMutex);order.push_back(bit);}
                    assert(--inside==0);
                });
                waiting|=bit;
                const auto deadline=steady_clock::now()+seconds(5);
                while(queue.WaitingMask()!=waiting&&steady_clock::now()<deadline)std::this_thread::yield();
                assert(queue.WaitingMask()==waiting);
            }
            CaptureQueue::Lease render(queue,GWL_CAP_FAST_LOAD,false);assert(!render);
        }
        for(auto& worker:workers)worker.join();
        assert(order==domains&&queue.WaitingMask()==0);
        FailurePolicy failure;
        const auto t=steady_clock::time_point{}+seconds(100);
        const auto bit=GWL_CAP_INVENTORY;
        assert(failure.Claim(bit,t)==GWL_OK);failure.Finish(bit,GWL_PARTIAL,t);
        for(int i=1;i<=6;++i){assert(failure.Claim(bit,t+seconds(i*10))==GWL_OK);failure.Finish(bit,GWL_BUSY,t+seconds(i*10));}
        const auto& e=Health::Entry(failure.Entries(),bit);
        assert(e.lastSuccess==t&&e.lastAttempt==t+seconds(60)&&e.lastAttemptOutcome==GWL_BUSY&&e.consecutive==0);
        assert(!failure.Degraded()&&!failure.Suspended()&&Health::Classify(e,false,false)==Health::OperationHealth::Operational);
        Continuity c;c.Add(bit,true,false,false,true);
        assert(c.starved==bit&&std::string_view(Health::ContinuityLabel(c,bit,0,e))=="Current receipt missing; capture deferred");
        Continuity idle;idle.Add(bit,false,false,false,true);assert(!idle.starved&&!Health::ContinuityLabel(idle,bit,0,e));
        // Cooling is not evidence invalidation, including capability extensions.
        const uint64_t mask=bit|GWL_CAP_INVENTORY_BINDING;
        for(int i=1;i<=3;++i){const auto at=t+seconds(66+i);assert(failure.Claim(bit,at)==GWL_OK);failure.Finish(bit,GWL_UNAVAILABLE,at);}
        const auto cooling=t+seconds(70);
        assert(failure.Cooling(cooling)&bit);
        assert(!(failure.Available(mask,cooling)&mask));
        assert(failure.EvidenceMask(mask)==mask);
        assert(failure.Available(mask,t+seconds(100))==mask);
        assert(failure.Claim(bit,t+seconds(100))==GWL_OK);failure.Finish(bit,GWL_INCOMPATIBLE_LAYOUT,t+seconds(100));
        assert(!failure.EvidenceMask(mask));
        Continuity recovered;recovered.Add(bit,true,true,true,true);assert(!recovered.starved&&!Health::ContinuityLabel(recovered,bit,0,e));
    }
    {
        using namespace std::chrono;
        const auto launch=StartupSchedule::Clock::time_point{};
        StartupSchedule timing(launch);
        assert(!timing.Ready(launch+seconds(19),true,true));
        assert(!timing.Ready(launch+seconds(20),false,true));
        assert(!timing.Ready(launch+seconds(20),true,false));
        assert(timing.Ready(launch+seconds(20),true,true));
        timing.Complete(launch+seconds(21),false);
        assert(!timing.Ready(launch+seconds(320),true,true));
        assert(timing.Ready(launch+seconds(321),true,true));
        timing.Complete(launch+seconds(322),true);
        assert(!timing.Ready(launch+hours(48),true,true));
        StartupSchedule reloaded(launch+hours(48));
        assert(reloaded.Ready(launch+hours(48)+seconds(20),true,true));
    }
    {
        using namespace std::chrono;
        FailurePolicy failures;
        const auto now=FailurePolicy::Clock::time_point{}+seconds(1);
        const auto bank=GWL_CAP_BANK,inventory=GWL_CAP_INVENTORY;
        const auto fail=[&](uint64_t bit,auto at,GWL_Status status){
            assert(failures.Claim(bit,at)==GWL_OK);
            assert(failures.Claim(bit,at)==GWL_BUSY);
            failures.Finish(bit,status,at);
        };
        fail(bank,now,GWL_UNAVAILABLE);fail(bank,now+seconds(15),GWL_UNAVAILABLE);
        fail(bank,now+seconds(30),GWL_UNAVAILABLE);
        assert(failures.Admission(bank,now+seconds(59))==GWL_BUSY);
        assert(failures.Cooling(now+seconds(59))==bank);
        assert(failures.Degraded()==bank&&failures.Accepted()==0);
        assert(Health::Classify(Health::Entry(failures.Entries(),bank),false,true)==Health::OperationHealth::Degraded);
        assert(Health::Classify(Health::Entry(failures.Entries(),inventory),false,false)==Health::OperationHealth::NotChecked);
        assert(failures.Degraded()==bank); // cooling expiry alone is not recovery
        assert(!Health::SourceProblem(false,true,false,false,bank,bank,bank,true,true));
        assert(!Health::SourceProblem(true,true,false,false,bank,bank,bank,false,true));
        assert(!Health::SourceProblem(true,true,false,false,bank,bank,bank,true,false));
        assert(Health::SourceProblem(true,true,false,false,bank,bank,bank,true,true));
        assert(!Health::SourceProblem(true,true,false,false,bank|inventory,bank,inventory,true,true));
        assert(!Health::SourceProblem(true,true,false,false,bank,0,bank,true,true));
        assert(Health::SourceProblem(true,false,false,true,0,0,bank,true,true));
        assert(Health::HeaderSource(false,true,false,false,bank,bank).problem==false);
        assert(std::string_view(Health::HeaderSource(false,true,false,false,bank,bank).text)=="API");
        assert(std::string_view(Health::HeaderSource(true,true,false,false,bank|inventory,bank).text)=="Live / API");
        assert(std::string_view(Health::HeaderSource(true,true,true,false,bank|inventory,0).text)=="API");
        assert(std::string_view(Health::HeaderSource(true,true,false,false,bank,0).text)=="Live");
        Health::Notifications notices;
        assert(notices.Update(true,true,bank,0,false,false)==Health::Notice::Reduced);
        assert(notices.Update(true,true,bank,0,false,false)==Health::Notice::None);
        assert(notices.Update(true,true,0,inventory,false,false)==Health::Notice::None);
        assert(notices.Update(true,true,0,bank|inventory,false,false)==Health::Notice::Restored);
        assert(notices.Update(true,true,0,bank|inventory,false,false)==Health::Notice::None);
        assert(failures.Available(bank|inventory,now+seconds(59))==inventory);
        fail(inventory,now+seconds(59),GWL_PARTIAL);
        fail(bank,now+seconds(60),GWL_UNAVAILABLE);
        assert(failures.Admission(bank,now+seconds(119))==GWL_BUSY);
        fail(bank,now+seconds(120),GWL_UNAVAILABLE);
        assert(failures.Admission(bank,now+seconds(239))==GWL_BUSY);
        fail(bank,now+seconds(240),GWL_UNAVAILABLE);
        assert(failures.Admission(bank,now+seconds(539))==GWL_BUSY);
        fail(bank,now+seconds(540),GWL_PARTIAL);
        assert(failures.Degraded()==0&&failures.Accepted()==(bank|inventory));
        assert(Health::Classify(Health::Entry(failures.Entries(),bank),false,false)==Health::OperationHealth::Operational);
        assert(Health::Classify(Health::Entry(failures.Entries(),bank),true,false)==Health::OperationHealth::Suspended);
        FailurePolicy::Entry complete;complete.sampled=true;complete.lastStatus=GWL_OK;
        assert(Health::Classify(complete,false,false)==Health::OperationHealth::Operational);
        // Exercise the same presentation selection used by every diagnostic row.
        for(const auto& domain:Health::Domains){
            const auto bit=domain.bit;
            using H=FailurePolicy::HostAdmission;
            FailurePolicy policy;
            Continuity missing,current,expired,unpublished;
            missing.Add(bit,true,false,false,false);
            current.Add(bit,true,true,true,false);
            expired.Add(bit,true,false,false,true);
            unpublished.Add(bit,true,true,false,true);
            auto read=[&](uint64_t request){
                assert(policy.Claim(bit,now)==GWL_OK);
                policy.Finish(bit,GWL_OK,now);
                policy.AwaitAdmission(bit,request);
            };
            auto entry=[&]()->const FailurePolicy::Entry&{return Health::Entry(policy.Entries(),bit);};
            auto ok=[&](const Continuity& c){return Health::DiagnosticOperational(entry(),policy.SharedSuspended(),(policy.Degraded()&bit)!=0,c,bit);};
            read(1);
            assert(!ok(missing));
            assert(std::string_view(Health::HostAdmissionLabel(entry()))=="Accepted; host pending");
            policy.ReportAdmission(bit,1,H::Admitted);
            assert(ok(current));
            read(2);
            assert(ok(current)&&!ok(expired)&&!ok(unpublished));
            assert(entry().hostAdmission==H::Pending);
            assert(std::string_view(Health::HostAdmissionLabel(entry()))=="Accepted; host pending");
            policy.ReportAdmission(bit,2,H::Admitted);
            assert(ok(current));
            read(3);
            policy.ReportAdmission(bit,3,H::Withheld);
            assert(!ok(current));
            read(4);
            policy.ReportAdmission(bit,4,H::NoFacts);
            assert(!ok(current));
            assert(policy.Claim(bit,now)==GWL_OK);
            policy.Finish(bit,GWL_INCOMPATIBLE_LAYOUT,now);
            assert(!ok(current));
            policy=FailurePolicy{};
            read(5);
            assert(!ok(missing));
            policy.ReportAdmission(bit,5,H::Admitted);
            assert(ok(current));
        }
        using Admission=FailurePolicy::HostAdmission;
        failures.AwaitAdmission(bank,100);
        auto entry=Health::Entry(failures.Entries(),bank);
        assert(!Health::HostAdmissionOperational(entry)&&entry.hostAdmission==Admission::Pending);
        failures.ReportAdmission(bank,99,Admission::Admitted);
        assert(Health::Entry(failures.Entries(),bank).hostAdmission==Admission::Pending);
        failures.ReportAdmission(bank,100,Admission::Withheld);
        entry=Health::Entry(failures.Entries(),bank);
        assert(!Health::HostAdmissionOperational(entry)&&entry.consecutive==0&&!failures.Degraded());
        assert(std::string_view(Health::HostAdmissionLabel(entry))=="Accepted; host withheld");
        failures.AwaitAdmission(bank,101);failures.ReportAdmission(bank,101,Admission::Admitted);
        assert(Health::HostAdmissionOperational(Health::Entry(failures.Entries(),bank)));
        assert(Health::Entry(failures.Entries(),bank).lastSuccess==now+seconds(540));
        fail(bank,now+seconds(541),GWL_UNAVAILABLE);
        assert(failures.Admission(bank,now+seconds(542))==GWL_OK);
        fail(bank,now+seconds(542),GWL_CONTEXT_CHANGED);
        fail(bank,now+seconds(543),GWL_BUSY);
        fail(bank,now+seconds(544),GWL_INCOMPATIBLE_LAYOUT);
        assert(failures.Suspended()==bank);
        assert(failures.Admission(bank,now+hours(24))==GWL_INCOMPATIBLE_LAYOUT);
        assert(failures.Available(bank|inventory,now+hours(24))==inventory);
        fail(inventory,now+hours(24),GWL_PARTIAL);
        assert(failures.Suspended()==bank);
        fail(GWL_CAP_CHARACTER_LOCATION,now,GWL_INCOMPATIBLE_LAYOUT);
        assert(failures.Admission(GWL_CAP_FAST_LOAD,now)==GWL_OK);
        assert(failures.Suspended()==(bank|GWL_CAP_CHARACTER_LOCATION));
        FailurePolicy newSession;
        assert(newSession.Available(bank|inventory,now)==(bank|inventory));
        assert(newSession.Claim(bank,now)==GWL_OK);
        assert(newSession.Claim(inventory,now)==GWL_OK);
        newSession.Finish(bank,GWL_INCOMPATIBLE_SHARED_LAYOUT,now);
        assert(newSession.SharedSuspended());
        assert(newSession.Admission(GWL_CAP_FAST_LOAD,now)==GWL_INCOMPATIBLE_SHARED_LAYOUT);
        assert(newSession.Available(bank|inventory|GWL_CAP_BUILD,now+hours(24))==0);
        // An already in-flight success cannot reopen shared admission.
        newSession.Finish(inventory,GWL_PARTIAL,now+seconds(1));
        assert(newSession.SharedSuspended()&&newSession.Admission(inventory,now+hours(24))==GWL_INCOMPATIBLE_SHARED_LAYOUT);
        assert(newSession.Cooling(now)==0);
        assert(newSession.Degraded()==bank&&newSession.Accepted()==0);
        assert(notices.Update(true,true,bank,0,true,false)==Health::Notice::Unavailable);
        assert(notices.Update(true,true,bank,0,true,false)==Health::Notice::None);
        assert(notices.Update(false,false,0,0,false,false)==Health::Notice::None);
        assert(notices.Update(true,true,0,bank,false,false)==Health::Notice::None);
        assert((newSession.Suspended()&(bank|inventory|GWL_CAP_FAST_LOAD))==(bank|inventory|GWL_CAP_FAST_LOAD));
    }
    QualifyInterface();
    // Minimal non-executed PE fixture with bounded headers and one section.
    std::string binary(1024,'\0');
    auto put=[&](size_t offset,uint32_t value,unsigned count){
        for(unsigned k=0;k<count;++k)binary[offset+k]=static_cast<char>((value>>(8*k))&255);
    };
    put(0,0x5a4d,2);put(60,64,4);put(64,0x4550,4);
    put(68,0x8664,2);put(70,1,2);put(84,240,2);put(86,0x2000,2);
    put(88,0x20b,2);put(88+56,8192,4);put(88+60,512,4);put(88+108,16,4);
    put(328+8,512,4);put(328+12,4096,4);put(328+16,512,4);put(328+20,512,4);
    ValidatePe(binary);
    auto bad=binary;bad[68]=0;Reject("binary_architecture",[&]{ValidatePe(bad);});
    Reject("binary_pe",[&]{ValidatePe(binary.substr(0,600));});
    const Identity first{0,0,Digest(binary)};
    const Identity second{2,3,Digest(binary)};
    VerifyBinary(first,binary);
    Reject("binary_size",[&]{VerifyBinary(first,"");});
    Reject("binary_digest",[&]{VerifyBinary(first,"bad");});
    assert(ParseVersionDirectory(VersionDirectory(first))==first);
    assert(ParseVersionDirectory(VersionDirectory(second))==second);
    auto state=SelectInstalled({},first,Intent::Install);
    state=SelectInstalled(state,second,Intent::Install);
    assert(state.selected==second&&!state.previous);
    assert(SelectInstalled(state,first,Intent::Install).selected==first);
    namespace fs=std::filesystem;
    const auto temp=fs::temp_directory_path();
#ifdef _WIN32
    // GetTempPath on hosted Windows can return an 8.3 alias (RUNNER~1).
    // Expand that fixture input only; the production guard must still
    // reject aliases and inspect every actual directory handle.
    std::wstring expanded(32768,L'\0');
    const DWORD expandedSize=GetLongPathNameW(temp.c_str(),expanded.data(),static_cast<DWORD>(expanded.size()));
    assert(expandedSize!=0&&expandedSize<expanded.size());
    expanded.resize(expandedSize);
    const fs::path parent(expanded);
#else
    const auto parent=temp;
#endif
    fs::path dir;
    for(unsigned i=0;i<100;++i){
        auto candidate=parent/("ae-live-state-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(i));
        if(fs::create_directory(candidate)){dir=std::move(candidate);break;}
    }
    assert(!dir.empty());
    struct Cleanup {fs::path dir;~Cleanup(){std::error_code ec;fs::remove_all(dir,ec);}} cleanup{dir};
    const auto path=dir/"state";
    const ProcessIdentity p1{17,100},p2{18,101},p3{17,102};
    const auto noOp=[](const Identity&){};
    {
        StateStore store(path,true);
        assert(!store.Current().enabled);
        assert(!store.CaptureProcess(p1).selected);
        store.SetEnabled(true);
        store.Select(first,binary,Intent::Install,noOp);
        assert(!store.CaptureProcess(p1).selected&&!store.CaptureProcess(p1).activationAllowed);
        assert(store.CaptureProcess(p2).selected==first);
        Reject("interrupted",[&]{store.Select(second,binary,Intent::Install,[](const Identity&){throw std::runtime_error("interrupted");});});
        assert(store.Current().selected==first);
        store.Select(second,binary,Intent::Install,noOp);
        assert(store.CaptureProcess(p2).selected==first);
        assert(store.CaptureProcess(p3).selected==second);
        assert(store.ProtectedVersions().size()==2);
    }
    {
        StateStore store(path);
        const auto before=store.CaptureProcess(p2);
        assert(before.enabled&&before.activationAllowed&&before.selected==first);
        store.SetEnabled(false);
        const auto after=store.CaptureProcess(p2);
        assert(!after.enabled&&!after.activationAllowed&&after.selected==before.selected);
        assert(store.Current().selected==second&&store.ProtectedVersions().size()==2);
    }
    {
        StateStore store(path);
        assert(!store.CaptureProcess(p2).enabled&&!store.CaptureProcess(p2).activationAllowed);
        const ProcessIdentity disabledProcess{19,103},newProcess{19,104};
        const auto disabled=store.CaptureProcess(disabledProcess);
        assert(!disabled.enabled&&!disabled.activationAllowed&&disabled.selected==second);
        store.SetEnabled(true);
        assert(store.CaptureProcess(p2).enabled&&!store.CaptureProcess(p2).activationAllowed);
        assert(!store.CaptureProcess(disabledProcess).activationAllowed);
        const auto fresh=store.CaptureProcess(newProcess);
        assert(fresh.enabled&&fresh.activationAllowed&&fresh.selected==second);
        store.ForgetExitedProcess(disabledProcess);store.ForgetExitedProcess(newProcess);
        assert(!store.CaptureProcess(p1).selected);
        assert(store.CaptureProcess(p2).selected==first);
        assert(store.CaptureProcess(p3).selected==second);
        store.Select(first,binary,Intent::Install,noOp);
        assert(store.Current().selected==first&&!store.Current().previous);
        store.Remove();
        assert(!store.Current().selected&&store.ProtectedVersions().size()==2);
        assert(store.PruneExitedProcesses([&](ProcessIdentity process){return process.pid==p2.pid&&process.creation==p2.creation;})==1);
        assert(store.ProtectedVersions().size()==1);
        assert(store.PruneExitedProcesses([](ProcessIdentity){return false;})==0);
        store.ForgetExitedProcess(p3);
        assert(store.ProtectedVersions().empty());
        store.Select(first,binary,Intent::Install,noOp);
        store.CaptureProcess(p2);
        store.Select(second,binary,Intent::Install,noOp);
        store.DiscardPrevious();
        assert(!store.Current().previous&&store.ProtectedVersions().size()==2);
        store.ReleaseUnmappedProcess(p2);
        assert(store.CaptureProcess(p2).selected==second);
        assert(store.ProtectedVersions().size()==1);
    }
#ifdef _WIN32
    {
        using namespace AlterEgo::Live::WindowsFiles;
        if(!SamePath(temp.native(),parent.native())){
            Reject("file_path_mismatch",[&]{DirectoryChain alias(temp);});
        }
        const auto fileRoot=dir/"filesystem";fs::create_directory(fileRoot);
        std::cerr<<"Windows filesystem fixture: opening installation lock\n";
        InstallLock lock(fileRoot);
        std::cerr<<"Windows filesystem fixture: lock acquired\n";
        assert(lock.CanInitialize());
        Reject("installation_busy",[&]{InstallLock duplicate(fileRoot);});
        StateStore store(lock.StatePath(),true);lock.RecordInitialized();
        std::cerr<<"Windows filesystem fixture: ledger initialized\n";
        const auto process=CurrentProcess();
        assert(process.pid==GetCurrentProcessId()&&process.creation!=0);
        assert(CheckProcessLiveness(process)==ProcessLiveness::Alive);
        const ProcessIdentity recycled{process.pid,process.creation-1};
        assert(recycled.creation!=0);
        assert(CheckProcessLiveness(recycled)==ProcessLiveness::Exited);
        assert(!store.CaptureProcess(process).selected);
        assert(!store.CaptureProcess(recycled).selected);
        assert(PruneExitedProcesses(store)==1);
        assert(PruneExitedProcesses(store)==0);
        std::cerr<<"Windows filesystem fixture: first promotion\n";
        store.Select(first,binary,Intent::Install,[&](const Identity& candidate){lock.Promote(candidate,binary);});
        assert(!lock.CanInitialize());
        assert(!store.CaptureProcess(process).selected);
        assert(store.CaptureProcess(recycled).selected==first);
        assert(PruneExitedProcesses(store)==1);
        assert(!store.CaptureProcess(process).selected);
        {
            auto leased=lock.Open(first);
            leased.Verify(first);
            // The held file denies writes, deletion and renaming.
            HANDLE write=CreateFileW(leased.DllPath().c_str(),GENERIC_WRITE,FILE_SHARE_READ,
                nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
            assert(write==INVALID_HANDLE_VALUE);
            assert(!DeleteFileW(leased.DllPath().c_str()));
            assert(!MoveFileExW(leased.DllPath().c_str(),(fileRoot/"renamed.dll").c_str(),0));
        }
        store.Select(second,binary,Intent::Install,[&](const Identity& candidate){lock.Promote(candidate,binary);});
        // Reuse a verified directory after an interrupted selection, never
        // overwrite an immutable version.
        lock.Promote(second,binary);
        auto dll=lock.Open(second).DllPath();
        const auto hard=fileRoot/"hardlink.dll";
        assert(CreateHardLinkW(hard.c_str(),dll.c_str(),nullptr));
        Reject("file_identity",[&]{lock.Open(second);});
        assert(DeleteFileW(hard.c_str()));
        auto extra=dll.parent_path()/"unexpected.txt";
        WriteNew(extra,"x",1);
        Reject("version_contents",[&]{lock.Open(second);});
        assert(DeleteFileW(extra.c_str()));
        store.Select(first,binary,Intent::Install,[&](const Identity& candidate){
            auto oldVersion=lock.Open(candidate);oldVersion.Verify(candidate);
        });
        assert(store.Current().selected==first);
    }
#endif
    std::cout<<"Live integrity, interface and state passed\n";
    return 0;
}
#ifdef AE_LIVE_STANDALONE
int main(int argc,char** argv){
    try{return case_live_release_policy(argc,argv);}
    catch(const std::exception& e){std::cerr<<"Live qualification exception: "<<e.what()<<'\n';return 1;}
}
#endif
