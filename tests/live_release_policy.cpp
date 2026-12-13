// Independent synthetic P-256 fixtures; private keys discarded at generation.
// Portable tests exercise policy/state using an exact fixture oracle, while the
// actual Windows suite uses CNG to verify the same independent signatures.
#include "../src/LiveReleaseCng.h"
#include "../src/LiveStateStore.h"
#include "../src/LiveInterface.h"
#include "../src/LiveFailurePolicy.h"
#include "../src/LiveGameplayContext.h"
#include "../src/LiveStartupSchedule.h"
#ifdef _WIN32
#include "../src/LiveWindowsFiles.h"
#endif
#include <chrono>
#include <filesystem>
#include <cassert>
#include <iostream>
using namespace AlterEgo::Live;
namespace {
const std::string root=DecodeHex("f176a584f56082bb1b41866182f0ce8290a3a8d0e8d649bbd52f859ca81814b5b806e4989bc76617ebbe66de60491fcdd218b62310a8e65a0b2add01861fa1dd",128);
const std::string signerHex="bd097bf3694fa2e334057a6b3c2690b6624955d3642d4696ebf91c4298a7875e3807533289126c19b7adfec1b6a477ad16f52ba62dcda38ee7a25311b6248589";
const std::string signer=DecodeHex(signerHex,128);
const std::string policy="schema=1\nproduct=GW2Live-policy\nrevision=1\nepoch=1\nminimum_sequence=1\nkeys="+signerHex+"\nrevoked=-\n";
const std::string manifest="schema=1\nproduct=GW2Live\nversion=0.1.0\nabi=1.0\narchitecture=windows-x64\ncapability=benign-1\nfilename=GW2Live.dll\nsize=37\nsha256=069711acf1a4fab5ccc8b90c5387be67aaddfa6b69393c165f2fc24b0d4432ea\ncommit=0000000000000000000000000000000000000000\nepoch=1\nsequence=2\nkey=0e63a8f49e6f0f2fb8a436c4935c35441d45d034a1968a6044793a55576bf28c\npolicy=1\n";
std::string Replace(std::string s,std::string_view from,std::string_view to){
    const auto pos=s.find(from);assert(pos!=std::string::npos);s.replace(pos,from.size(),to);return s;
}
const std::string old=Replace(manifest,"sequence=2","sequence=1");
const std::string conflict=Replace(manifest,"version=0.1.0","version=0.1.1");
const std::string revoked=Replace(Replace(policy,"revision=1","revision=2"),"revoked=-","revoked=2");
const std::string epoch=Replace(Replace(policy,"revision=1","revision=3"),"epoch=1","epoch=2");
const std::string recovered=Replace(Replace(Replace(manifest,"epoch=1","epoch=2"),"sequence=2","sequence=1"),"policy=1","policy=3");
struct Fixture {const std::string* key;const std::string* bytes;std::string signature;};
const Fixture fixtures[]={
    {&root,&policy,DecodeHex("f590a08d31c39f1597fa57ef5d51ab326744799afa5a77fb38ec2eb689a0ea1f6042c6f6e1866e1654ea3e79a77484d07334e30eea19b83c389a306c4f65f0fa",128)},
    {&signer,&manifest,DecodeHex("f5c0ef836bc0e83fc7ecdec8bdc2a0193d4fd1b8ca003ed0b4851972e386adeec055dce6d2c490ab8999ce53c2b85d5bd098cfa313c63bad65d64c998b92bb50",128)},
    {&signer,&old,DecodeHex("fab88f8f34f022e83999403f4d4f04d2eac65f85ae78ce67d01502ba994cc0c27649f9888c4ec3f4f10addc21f942704e71a103626553a7d273972c873a9414c",128)},
    {&signer,&conflict,DecodeHex("a843bea425d1c0176d72b040b9e37e6e29542be314503e42ee5d3e13c70e60267bbfa9cd7b0c3f2ebdeefb59baef354d073a1072d9e89c06095903c62ea5b1cc",128)},
    {&root,&revoked,DecodeHex("c25d63af98dc8ecbeda60874dc755c0493a996ddd16fcda856fe88a36828106b6b422525e4ba863cc483eb6c88e6654355c13255e243add333a7f79d06b2fc46",128)},
    {&root,&epoch,DecodeHex("eaab8dd91dc7ce9adf5e9a964056bd40a284fb000ee9422badfd7d853016771e82612795b3a58ec7a3998c06e12b94ac830953e1c1a4ad2208ba3df19a281c87",128)},
    {&signer,&recovered,DecodeHex("d3fe45ff5ba68674f5c2568c76775c94817e3ade12a576ff2e9b14e233c52fff367b235923998ce3ac699b1c5f7b1385ae8830d9c770013144ff9768a0cea3d7",128)}
};
#ifdef _WIN32
constexpr VerifySignature verify=VerifyCng;
#else
bool FixtureOracle(std::string_view key,std::string_view bytes,std::string_view signature){
    for(const auto& f:fixtures)if(key==*f.key&&bytes==*f.bytes&&signature==f.signature)return true;
    return false;
}
constexpr VerifySignature verify=FixtureOracle;
#endif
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
void QualifyInterface(const Manifest& authenticated){
    QualifyLocalNegotiation();
    auto api=NegotiateInterface(FixtureDiscover,authenticated);
    auto wrong=api;wrong.size-=1;
    Reject("interface_abi",[&]{ValidateInterface(wrong,authenticated);});
    wrong=api;wrong.abi_minor+=1;
    Reject("interface_abi",[&]{ValidateInterface(wrong,authenticated);});
    wrong=api;wrong.reserved=1;
    Reject("interface_abi",[&]{ValidateInterface(wrong,authenticated);});
    wrong=api;wrong.info.capabilities|=UINT64_C(2);
    Reject("interface_info",[&]{ValidateInterface(wrong,authenticated);});
    wrong=api;wrong.info.reserved[6]=1;
    Reject("interface_info",[&]{ValidateInterface(wrong,authenticated);});
    wrong=api;wrong.info.product_patch=1;
    Reject("interface_identity",[&]{ValidateInterface(wrong,authenticated);});
    wrong=api;wrong.info.commit[40]='0';
    Reject("interface_identity",[&]{ValidateInterface(wrong,authenticated);});
    wrong=api;wrong.info.commit[0]='1';
    Reject("interface_identity",[&]{ValidateInterface(wrong,authenticated);});
    wrong=api;wrong.echo=nullptr;
    Reject("interface_functions",[&]{ValidateInterface(wrong,authenticated);});
    Reject("interface_export",[&]{NegotiateInterface(nullptr,authenticated);});
    Reject("interface_discovery",[&]{NegotiateInterface(IncompatibleDiscover,authenticated);});
    GWL_ApiV1_1 extended{};extended.base=api;
    extended.base.size=sizeof(extended);extended.base.abi_minor=GWL_ABI_OBSERVATION_MINOR;
    const auto typedBytes=Replace(Replace(manifest,"abi=1.0","abi=1.1"),"benign-1","typed-1-1");
    const auto scopedBytes=Replace(Replace(typedBytes,"abi=1.1","abi=1.2"),"typed-1-1","scoped-1-1");
    const auto scoped=ParseManifest(scopedBytes);
    assert(scoped.abiMinor==GWL_ABI_SCOPED_MINOR&&scoped.capabilities==GWL_CAP_BENIGN_ECHO);
    Reject("capability",[&]{ParseManifest(Replace(scopedBytes,"scoped-1-1","scoped-1-3"));});
    Reject("capability",[&]{ParseManifest(Replace(scopedBytes,"scoped-1-1","scoped-1-01"));});
    Reject("capability",[&]{ParseManifest(Replace(scopedBytes,"scoped-1-1","typed-1-1"));});
    Reject("capability",[&]{ParseManifest(Replace(typedBytes,"typed-1-1","scoped-1-1"));});
    GWL_ApiV1_2 v2{};v2.observation.base=api;
    v2.observation.base.size=sizeof(v2);v2.observation.base.abi_minor=GWL_ABI_SCOPED_MINOR;
    ValidateInterfaceV1_2(v2,scoped);
    Reject("interface_discovery",[&]{NegotiateManifestInterface(FixtureDiscover,scoped);});
    Reject("signature",[&]{AuthenticateManifest(AcceptPolicy(BootstrapFloor(1,1,Digest(policy)),policy,fixtures[0].signature,root,verify),
        scopedBytes,fixtures[1].signature,verify,Intent::Install);});
    v2.read_scoped_build=ScopedBuildFixture;
    Reject("interface_capabilities",[&]{ValidateInterfaceV1_2(v2,scoped);});
    const auto configBytes=Replace(scopedBytes,"scoped-1-1","scoped-1-7");
    const auto config=ParseManifest(configBytes);
    assert(config.abiMinor==GWL_ABI_SCOPED_MINOR&&config.capabilities==ScopedConfigurationMask);
    Reject("capability",[&]{ParseManifest(Replace(configBytes,"scoped-1-7","scoped-1-15"));});
    Reject("capability",[&]{ParseManifest(Replace(configBytes,"scoped-1-7","scoped-1-07"));});
    Reject("signature",[&]{AuthenticateManifest(AcceptPolicy(BootstrapFloor(1,1,Digest(policy)),policy,fixtures[0].signature,root,verify),
        configBytes,fixtures[1].signature,verify,Intent::Install);});
    v2.observation.base.info.capabilities=ScopedConfigurationMask;
    Reject("interface_capabilities",[&]{ValidateInterfaceV1_2(v2,config);});
    v2.read_scoped_equipment=ScopedEquipmentFixture;
    ValidateInterfaceV1_2(v2,config);
    Reject("interface_info",[&]{ValidateInterfaceV1_2(v2,scoped);});
    v2.observation.base.info.capabilities|=GWL_CAP_INVENTORY;
    Reject("interface_info",[&]{ValidateInterfaceV1_2(v2,config);});
    const auto initialBytes=Replace(configBytes,"scoped-1-7","scoped-1-2063");
    const auto initial=ParseManifest(initialBytes);
    assert(initial.abiMinor==GWL_ABI_SCOPED_MINOR&&initial.capabilities==ScopedInitialMask);
    Reject("capability",[&]{ParseManifest(Replace(initialBytes,"scoped-1-2063","scoped-1-2079"));});
    Reject("capability",[&]{ParseManifest(Replace(initialBytes,"scoped-1-2063","scoped-1-15"));});
    Reject("capability",[&]{ParseManifest(Replace(initialBytes,"scoped-1-2063","scoped-1-02063"));});
    Reject("signature",[&]{AuthenticateManifest(AcceptPolicy(BootstrapFloor(1,1,Digest(policy)),policy,fixtures[0].signature,root,verify),
        initialBytes,fixtures[1].signature,verify,Intent::Install);});
    v2.observation.base.info.capabilities=ScopedInitialMask;
    v2.observation.read_inventory=[](uint32_t,const GWL_Request*,GWL_Result*,GWL_ItemRow*,uint32_t)->GWL_Status{return GWL_UNAVAILABLE;};
    v2.observation.read_load_roster=ManualFixture::Roster;
    Reject("interface_capabilities",[&]{ValidateInterfaceV1_2(v2,initial);});
    v2.observation.fast_load=ManualFixture::Submit;
    ValidateInterfaceV1_2(v2,initial);
    Reject("interface_info",[&]{ValidateInterfaceV1_2(v2,config);});
    const auto storageBytes=Replace(initialBytes,"scoped-1-2063","scoped-1-2111");
    const auto storage=ParseManifest(storageBytes);
    assert(storage.abiMinor==GWL_ABI_SCOPED_MINOR&&storage.capabilities==ScopedStorageMask);
    for(auto invalidMask:{"scoped-1-2239","scoped-1-2095","scoped-1-02111"})
        Reject("capability",[&]{ParseManifest(Replace(storageBytes,"scoped-1-2111",invalidMask));});
    Reject("signature",[&]{AuthenticateManifest(AcceptPolicy(BootstrapFloor(1,1,Digest(policy)),policy,fixtures[0].signature,root,verify),
        storageBytes,fixtures[1].signature,verify,Intent::Install);});
    v2.observation.base.info.capabilities=ScopedStorageMask;
    Reject("interface_capabilities",[&]{ValidateInterfaceV1_2(v2,storage);});
    v2.observation.read_bank=v2.observation.read_inventory;
    Reject("interface_capabilities",[&]{ValidateInterfaceV1_2(v2,storage);});
    v2.observation.read_shared_inventory=v2.observation.read_inventory;
    ValidateInterfaceV1_2(v2,storage);
    Reject("interface_info",[&]{ValidateInterfaceV1_2(v2,initial);});
    const auto materialBytes=Replace(storageBytes,"scoped-1-2111","scoped-1-2175");
    const auto material=ParseManifest(materialBytes);
    assert(material.abiMinor==GWL_ABI_SCOPED_MINOR&&material.capabilities==ScopedMaterialMask);
    for(auto materialMask:{"scoped-1-2303","scoped-1-2159","scoped-1-02175"})
        Reject("capability",[&]{ParseManifest(Replace(materialBytes,"scoped-1-2175",materialMask));});
    Reject("signature",[&]{AuthenticateManifest(AcceptPolicy(BootstrapFloor(1,1,Digest(policy)),policy,fixtures[0].signature,root,verify),
        materialBytes,fixtures[1].signature,verify,Intent::Install);});
    v2.observation.base.info.capabilities=ScopedMaterialMask;
    Reject("interface_capabilities",[&]{ValidateInterfaceV1_2(v2,material);});
    v2.observation.read_materials=[](uint32_t,const GWL_Request*,GWL_Result*,GWL_MaterialRow*,uint32_t)->GWL_Status{return GWL_UNAVAILABLE;};
    ValidateInterfaceV1_2(v2,material);
    Reject("interface_info",[&]{ValidateInterfaceV1_2(v2,storage);});
    const auto petBytes=Replace(materialBytes,"scoped-1-2175","scoped-1-3199");
    const auto pets=ParseManifest(petBytes);
    assert(pets.abiMinor==GWL_ABI_SCOPED_MINOR&&pets.capabilities==ScopedPetMask);
    for(auto petMask:{"scoped-1-3327","scoped-1-3135","scoped-1-03199"})
        Reject("capability",[&]{ParseManifest(Replace(petBytes,"scoped-1-3199",petMask));});
    Reject("signature",[&]{AuthenticateManifest(AcceptPolicy(BootstrapFloor(1,1,Digest(policy)),policy,fixtures[0].signature,root,verify),
        petBytes,fixtures[1].signature,verify,Intent::Install);});
    v2.observation.base.info.capabilities=ScopedPetMask;
    Reject("interface_capabilities",[&]{ValidateInterfaceV1_2(v2,pets);});
    v2.observation.read_pets=[](uint32_t,const GWL_Request*,GWL_Result*,GWL_PetRow*,uint32_t)->GWL_Status{return GWL_UNAVAILABLE;};
    ValidateInterfaceV1_2(v2,pets);
    Reject("interface_info",[&]{ValidateInterfaceV1_2(v2,material);});
    const auto walletBytes=Replace(petBytes,"scoped-1-3199","scoped-1-3455");
    const auto walletManifest=ParseManifest(walletBytes);
    assert(walletManifest.abiMinor==GWL_ABI_SCOPED_MINOR&&walletManifest.capabilities==ScopedWalletMask);
    for(auto walletMask:{"scoped-1-3583","scoped-1-3391","scoped-1-03455"})
        Reject("capability",[&]{ParseManifest(Replace(walletBytes,"scoped-1-3455",walletMask));});
    Reject("signature",[&]{AuthenticateManifest(AcceptPolicy(BootstrapFloor(1,1,Digest(policy)),policy,fixtures[0].signature,root,verify),
        walletBytes,fixtures[1].signature,verify,Intent::Install);});
    v2.observation.base.info.capabilities=ScopedWalletMask;
    Reject("interface_capabilities",[&]{ValidateInterfaceV1_2(v2,walletManifest);});
    v2.observation.read_wallet=FixtureReadWallet;
    ValidateInterfaceV1_2(v2,walletManifest);
    const auto vaultBytes=Replace(walletBytes,"scoped-1-3455","scoped-1-3967");
    const auto vaultManifest=ParseManifest(vaultBytes);
    assert(vaultManifest.abiMinor==GWL_ABI_SCOPED_MINOR&&vaultManifest.capabilities==ScopedVaultMask);
    for(auto mask:{"scoped-1-4095","scoped-1-3711","scoped-1-03967"})
        Reject("capability",[&]{ParseManifest(Replace(vaultBytes,"scoped-1-3967",mask));});
    Reject("signature",[&]{AuthenticateManifest(AcceptPolicy(BootstrapFloor(1,1,Digest(policy)),policy,fixtures[0].signature,root,verify),
        vaultBytes,fixtures[1].signature,verify,Intent::Install);});
    v2.observation.base.info.capabilities=ScopedVaultMask;
    Reject("interface_capabilities",[&]{ValidateInterfaceV1_2(v2,vaultManifest);});
    v2.observation.read_vault=[](uint32_t,const GWL_Request*,const GWL_VaultExpected*,uint32_t,GWL_Result*,GWL_VaultRow*,uint32_t)->GWL_Status{return GWL_UNAVAILABLE;};
    ValidateInterfaceV1_2(v2,vaultManifest);
    const auto appearanceBytes=Replace(Replace(vaultBytes,"abi=1.2","abi=1.3"),"scoped-1-3967","appearance-1-8063");
    const auto appearance=ParseManifest(appearanceBytes);
    assert(appearance.abiMinor==GWL_ABI_APPEARANCE_MINOR&&appearance.capabilities==AppearanceMask);
    for(auto mask:{"appearance-1-3967","appearance-1-8191","appearance-1-08063","scoped-1-8063"})
        Reject("capability",[&]{ParseManifest(Replace(appearanceBytes,"appearance-1-8063",mask));});
    GWL_ApiV1_3 v3{};v3.scoped=v2;
    v3.scoped.observation.base.size=sizeof(v3);v3.scoped.observation.base.abi_minor=GWL_ABI_APPEARANCE_MINOR;
    v3.scoped.observation.base.info.capabilities=AppearanceMask;
    v3.read_scoped_appearance=AppearanceFixture;
    assert(!gwl_contract::capabilities(v3,AppearanceMask));
    v3.scoped.read_scoped_equipment=nullptr;
    assert(gwl_contract::capabilities(v3,AppearanceMask));
    Reject("interface_discovery",[&]{NegotiateAppearanceInterface(FixtureDiscover,appearance);});
    const auto locationBytes=Replace(Replace(appearanceBytes,"abi=1.3","abi=1.4"),"appearance-1-8063","location-1-16255");
    const auto location=ParseManifest(locationBytes);
    assert(location.abiMinor==GWL_ABI_LOCATION_MINOR&&location.capabilities==LocationMask);
    Reject("capability",[&]{ParseManifest(Replace(locationBytes,"location-1-16255","location-1-8063"));});
    Reject("interface_discovery",[&]{NegotiateLocationInterface(FixtureDiscover,location);});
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
    Reject("interface_info",[&]{ValidateInterfaceV1_2(v2,walletManifest);});
    v2.observation.base.info.capabilities=ScopedWalletMask;
    Reject("interface_capabilities",[&]{ValidateInterfaceV1_2(v2,walletManifest);});
    v2.observation.read_vault=nullptr;
    ValidateInterfaceV1_2(v2,walletManifest);
    Reject("interface_info",[&]{ValidateInterfaceV1_2(v2,pets);});
    v2.observation.base.info.capabilities=ScopedPetMask;
    Reject("interface_capabilities",[&]{ValidateInterfaceV1_2(v2,pets);});
    v2.observation.read_wallet=nullptr;
    ValidateInterfaceV1_2(v2,pets);
    v2.observation.base.info.capabilities=ScopedMaterialMask;
    Reject("interface_capabilities",[&]{ValidateInterfaceV1_2(v2,material);});
    v2.observation.read_pets=nullptr;
    ValidateInterfaceV1_2(v2,material);
    v2.observation.base.info.capabilities=ScopedStorageMask;
    Reject("interface_capabilities",[&]{ValidateInterfaceV1_2(v2,storage);});
    v2.observation.read_materials=nullptr;
    ValidateInterfaceV1_2(v2,storage);
    v2.observation.read_bank=nullptr;
    Reject("interface_capabilities",[&]{ValidateInterfaceV1_2(v2,storage);});
    v2.observation.read_shared_inventory=nullptr;
    v2.observation.base.info.capabilities=ScopedInitialMask;
    v2.observation.read_inventory=nullptr;
    Reject("interface_capabilities",[&]{ValidateInterfaceV1_2(v2,initial);});
    const auto typed=ParseManifest(typedBytes);
    assert(typed.abiMinor==1&&typed.capabilities==GWL_CAP_BENIGN_ECHO);
    Reject("signature",[&]{AuthenticateManifest(AcceptPolicy(BootstrapFloor(1,1,Digest(policy)),policy,fixtures[0].signature,root,verify),
        typedBytes,fixtures[1].signature,verify,Intent::Install);});
    Reject("capability",[&]{ParseManifest(Replace(typedBytes,"typed-1-1","typed-1-3"));});
    Reject("capability",[&]{ParseManifest(Replace(typedBytes,"typed-1-1","typed-1-01"));});
    Reject("capability",[&]{ParseManifest(Replace(typedBytes,"typed-1-1","benign-1"));});
    Reject("capability",[&]{ParseManifest(Replace(manifest,"benign-1","typed-1-1"));});
    ValidateInterfaceV1_1(extended,typed);
    Reject("interface_manifest",[&]{ValidateInterfaceV1_1(extended,authenticated);});
    Reject("interface_abi",[&]{ValidateInterface(extended.base,authenticated);});
    Reject("interface_discovery",[&]{NegotiateManifestInterface(FixtureDiscover,typed);});
    extended.read_wallet=FixtureReadWallet;
    Reject("interface_capabilities",[&]{ValidateInterfaceV1_1(extended,typed);});
    extended.base.info.capabilities|=GWL_CAP_WALLET;
    Reject("interface_info",[&]{ValidateInterfaceV1_1(extended,typed);});
    extended.read_wallet=nullptr;
    extended.base.info.capabilities=GWL_CAP_BENIGN_ECHO;
    ValidateInterfaceV1_1(extended,typed);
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
    QualifyScopedObservation(q);
    ManualFixture::Check(q);
    QualifyGameplayContext();
}
} // namespace
int case_live_release_policy(int,char**){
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
    const auto floor=BootstrapFloor(1,1,"3f75673e5d4fc1c281831ac9133c198fff524d822d959d45d7d9deb88a3059a5");
    auto a=AcceptPolicy(floor,policy,fixtures[0].signature,root,verify);
    auto admit=[&](unsigned i,Intent intent=Intent::Install){
        return AuthenticateManifest(a,*fixtures[i].bytes,fixtures[i].signature,verify,intent);
    };
    const std::string binary="synthetic DLL bytes (not executable)\n";
    auto m1=admit(2);VerifyBinary(m1,binary);a.state=SelectInstalled(a.state,m1,Intent::Install);
    auto m2=admit(1);VerifyBinary(m2,binary);a.state=SelectInstalled(a.state,m2,Intent::Install);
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
        assert(failures.Available(bank|inventory,now+seconds(59))==inventory);
        fail(inventory,now+seconds(59),GWL_PARTIAL);
        fail(bank,now+seconds(60),GWL_UNAVAILABLE);
        assert(failures.Admission(bank,now+seconds(119))==GWL_BUSY);
        fail(bank,now+seconds(120),GWL_UNAVAILABLE);
        assert(failures.Admission(bank,now+seconds(239))==GWL_BUSY);
        fail(bank,now+seconds(240),GWL_UNAVAILABLE);
        assert(failures.Admission(bank,now+seconds(539))==GWL_BUSY);
        fail(bank,now+seconds(540),GWL_PARTIAL);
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
        assert((newSession.Suspended()&(bank|inventory|GWL_CAP_FAST_LOAD))==(bank|inventory|GWL_CAP_FAST_LOAD));
    }
    QualifyInterface(m2);
    assert(a.state.highSequence==2&&a.state.selected==Identify(m2)&&a.state.previous==Identify(m1));
    Reject("downgrade",[&]{admit(2);});
    Reject("selection",[&]{admit(2,Intent::ActivateSelected);});
    Reject("rollback",[&]{admit(1,Intent::ExplicitRollback);});
    Reject("sequence_conflict",[&]{admit(3);});
    auto roll=admit(2,Intent::ExplicitRollback);
    a.state=SelectInstalled(a.state,roll,Intent::ExplicitRollback);
    assert(a.state.highSequence==2&&a.state.highDigest==m2.exactDigest&&a.state.selected==Identify(m1));
    admit(2,Intent::ActivateSelected);
    Reject("downgrade",[&]{admit(2);});
    AuthenticateManifest(a,manifest,fixtures[1].signature,verify,Intent::ActivateProcessSelection,Identify(m2));
    Reject("process_selection",[&]{AuthenticateManifest(a,manifest,fixtures[1].signature,verify,Intent::ActivateProcessSelection,Identify(m1));});
    auto removed=RemoveSelection(a.state);assert(removed.highSequence==2&&removed.highDigest==m2.exactDigest&&!removed.selected&&!removed.previous);
    Reject("binary_size",[&]{VerifyBinary(m2,"short");});
    Reject("binary_digest",[&]{VerifyBinary(m2,std::string(binary.size(),'x'));});
    Reject("signature",[&]{AuthenticateManifest(a,manifest,fixtures[2].signature,verify,Intent::Install);});
    Reject("signature",[&]{AuthenticateManifest(a,conflict,fixtures[1].signature,verify,Intent::Install);});
    Reject("unknown_key",[&]{AuthenticateManifest(a,Replace(manifest,m2.key,std::string(64,'0')),fixtures[1].signature,verify,Intent::Install);});
    Reject("policy_signature",[&]{AcceptPolicy(floor,policy,fixtures[0].signature,signer,verify);});
    Reject("policy_signature",[&]{AcceptPolicy(floor,policy,fixtures[1].signature,root,verify);});
    Reject("policy_conflict",[&]{AcceptPolicy(BootstrapFloor(1,1,std::string(64,'0')),policy,fixtures[0].signature,root,verify);});
    Reject("metadata_size",[&]{ParseManifest(std::string(MaxMetadata+1,'x'));});
    Reject("encoding",[&]{ParseManifest(Replace(manifest,"\n","\r\n"));});
    Reject("encoding",[&]{ParseManifest(manifest.substr(0,manifest.size()-1));});
    Reject("fields",[&]{ParseManifest(manifest+"extra=1\n");});
    Reject("fields",[&]{ParseManifest(Replace(manifest,"abi=","ABI="));});
    Reject("abi",[&]{ParseManifest(Replace(manifest,"abi=1.0","abi=2.0"));});
    Reject("architecture",[&]{ParseManifest(Replace(manifest,"windows-x64","windows-x86"));});
    Reject("capability",[&]{ParseManifest(Replace(manifest,"benign-1","unknown"));});
    Reject("schema",[&]{ParseManifest(Replace(manifest,"schema=1","schema=2"));});
    Reject("integer",[&]{ParseManifest(Replace(manifest,"sequence=2","sequence=02"));});
    Reject("integer",[&]{ParseManifest(Replace(manifest,"sequence=2","sequence=9223372036854775808"));});
    Reject("integer",[&]{ParseManifest(Replace(manifest,"size=37","size=8388609"));});
    Reject("keys",[&]{ParsePolicy(Replace(policy,signerHex,signerHex+","+signerHex));});
    Reject("revoked",[&]{ParsePolicy(Replace(policy,"revoked=-","revoked=2,1"));});
    assert(ParsePolicy(Replace(policy,"keys="+signerHex,"keys=-")).keys.empty());
    auto r=AcceptPolicy(a.state,revoked,fixtures[4].signature,root,verify);
    Reject("revoked_release",[&]{AuthenticateManifest(r,manifest,fixtures[1].signature,verify,Intent::ExplicitRollback);});
    Reject("policy_replay",[&]{AcceptPolicy(r.state,policy,fixtures[0].signature,root,verify);});
    auto e=AcceptPolicy(r.state,epoch,fixtures[5].signature,root,verify);
    assert(e.state.epoch==2&&e.state.revision==3&&e.state.highSequence==0&&!e.state.selected&&!e.state.previous);
    Reject("release_epoch",[&]{AuthenticateManifest(e,manifest,fixtures[1].signature,verify,Intent::Install);});
    auto m=AuthenticateManifest(e,recovered,fixtures[6].signature,verify,Intent::Install);
    VerifyBinary(m,binary);e.state=SelectInstalled(e.state,m,Intent::Install);
    assert(e.state.highSequence==1&&e.state.epoch==2);
    // Real SQLite commits, independent process identities, interrupted
    // promotion and reopening with signed policy. No executable is loaded.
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
    const TrustFloor trust{floor,root,verify};
    const SignedMetadata initial{policy,fixtures[0].signature};
    const SignedMetadata first{old,fixtures[2].signature};
    const SignedMetadata second{manifest,fixtures[1].signature};
    const ProcessIdentity p1{17,100},p2{18,101},p3{17,102};
    const auto noOp=[](const Manifest&){};
    {
        StateStore store(path,trust,initial);
        assert(!store.CaptureProcess(p1).selected);
        store.Select(first,binary,Intent::Install,noOp);
        assert(!store.CaptureProcess(p1).selected);
        assert(store.CaptureProcess(p2).selected==Identify(m1));
        Reject("interrupted",[&]{store.Select(second,binary,Intent::Install,[](const Manifest&){throw std::runtime_error("interrupted");});});
        assert(store.Current().state.selected==Identify(m1));
        store.Select(second,binary,Intent::Install,noOp);
        assert(store.CaptureProcess(p2).selected==Identify(m1));
        assert(store.CaptureProcess(p3).selected==Identify(m2));
        assert(store.ProtectedVersions().size()==2);
    }
    // Reconstruct the exact previous schema from this controlled fixture.
    // Opening it must migrate in place without changing trust/selection.
    {
        AlterEgo::Database::Connection legacy(path.u8string(),AlterEgo::Database::Connection::OpenMode::Existing);
        AlterEgo::Database::Transaction tx(legacy);
        legacy.Exec("ALTER TABLE trust_state DROP COLUMN enabled");
        legacy.Exec("ALTER TABLE process_selection DROP COLUMN activation_allowed");
        legacy.Exec("PRAGMA user_version=1");legacy.Verify();tx.Commit();
    }
    {
        StateStore store(path,trust);
        assert(store.Current().state.highSequence==2);
        const auto before=store.CaptureProcess(p2);
        assert(before.enabled&&before.activationAllowed&&before.selected==Identify(m1));
        store.SetEnabled(false);
        const auto after=store.CaptureProcess(p2);
        assert(!after.enabled&&!after.activationAllowed&&after.selected==before.selected);
        assert(store.Current().state.selected==Identify(m2)&&store.ProtectedVersions().size()==2);
    }
    {
        StateStore store(path,trust);
        assert(store.Current().state.highSequence==2);
        assert(!store.CaptureProcess(p2).enabled&&!store.CaptureProcess(p2).activationAllowed);
        const ProcessIdentity disabledProcess{19,103},newProcess{19,104};
        const auto disabled=store.CaptureProcess(disabledProcess);
        assert(!disabled.enabled&&!disabled.activationAllowed&&disabled.selected==Identify(m2));
        store.SetEnabled(true);
        assert(store.CaptureProcess(p2).enabled&&!store.CaptureProcess(p2).activationAllowed);
        assert(!store.CaptureProcess(disabledProcess).activationAllowed);
        const auto fresh=store.CaptureProcess(newProcess);
        assert(fresh.enabled&&fresh.activationAllowed&&fresh.selected==Identify(m2));
        store.ForgetExitedProcess(disabledProcess);store.ForgetExitedProcess(newProcess);
        assert(!store.CaptureProcess(p1).selected);
        assert(store.CaptureProcess(p2).selected==Identify(m1));
        assert(store.CaptureProcess(p3).selected==Identify(m2));
        Reject("downgrade",[&]{store.Select(first,binary,Intent::Install,noOp);});
        store.Select(first,binary,Intent::ExplicitRollback,noOp);
        assert(store.Current().state.highSequence==2);
        store.Remove();
        assert(store.Current().state.highSequence==2&&!store.Current().state.selected);
        assert(store.ProtectedVersions().size()==2);
        store.UpdatePolicy({revoked,fixtures[4].signature});
        Reject("revoked_release",[&]{store.Select(second,binary,Intent::Install,noOp);});
        store.UpdatePolicy({epoch,fixtures[5].signature});
        assert(store.Current().state.epoch==2&&store.Current().state.highSequence==0);
        assert(store.ProtectedVersions().size()==2); // retain older live leases
        assert(store.PruneExitedProcesses([&](ProcessIdentity process){return process.pid==p2.pid&&process.creation==p2.creation;})==1);
        assert(store.ProtectedVersions().size()==1);
        assert(store.PruneExitedProcesses([](ProcessIdentity){return false;})==0);
        assert(store.ProtectedVersions().size()==1);
        store.ForgetExitedProcess(p3);
        assert(store.ProtectedVersions().empty());
    }
    {
        StateStore store(path,trust);
        assert(store.Current().state.epoch==2&&store.Current().state.revision==3);
        Reject("policy_replay",[&]{store.UpdatePolicy(initial);});
        Reject("release_epoch",[&]{store.Select(second,binary,Intent::Install,noOp);});
        store.Select({recovered,fixtures[6].signature},binary,Intent::Install,noOp);
        assert(store.Current().state.selected==Identify(m));
        assert(!store.CaptureProcess(p1).selected); // original process remains absent
    }
    assert(VersionDirectory(Identify(m2))=="e1-s2-"+m2.exactDigest);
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
        StateStore store(lock.StatePath(),trust,initial);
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
        store.Select(first,binary,Intent::Install,[&](const Manifest& candidate){lock.Promote(candidate,first,binary);});
        assert(!lock.CanInitialize());
        assert(!store.CaptureProcess(process).selected);
        assert(store.CaptureProcess(recycled).selected==Identify(m1));
        assert(PruneExitedProcesses(store)==1);
        assert(!store.CaptureProcess(process).selected);
        {
            auto leased=lock.Open(Identify(m1));
            auto admitted=leased.Authenticate(store.Current(),verify,Intent::ActivateSelected);
            assert(Identify(admitted)==Identify(m1));
            // The held file denies writes, deletion and renaming.
            HANDLE write=CreateFileW(leased.DllPath().c_str(),GENERIC_WRITE,FILE_SHARE_READ,
                nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
            assert(write==INVALID_HANDLE_VALUE);
            assert(!DeleteFileW(leased.DllPath().c_str()));
            assert(!MoveFileExW(leased.DllPath().c_str(),(fileRoot/"renamed.dll").c_str(),0));
        }
        store.Select(second,binary,Intent::Install,[&](const Manifest& candidate){lock.Promote(candidate,second,binary);});
        // Reuse a verified directory after an interrupted selection, never
        // overwrite an immutable version.
        lock.Promote(m2,second,binary);
        auto dll=lock.Open(Identify(m2)).DllPath();
        const auto hard=fileRoot/"hardlink.dll";
        assert(CreateHardLinkW(hard.c_str(),dll.c_str(),nullptr));
        Reject("file_identity",[&]{lock.Open(Identify(m2));});
        assert(DeleteFileW(hard.c_str()));
        auto extra=dll.parent_path()/"unexpected.txt";
        WriteNew(extra,"x",1);
        Reject("version_contents",[&]{lock.Open(Identify(m2));});
        assert(DeleteFileW(extra.c_str()));
        store.Select(first,binary,Intent::ExplicitRollback,[&](const Manifest& candidate){
            auto oldVersion=lock.Open(Identify(candidate));oldVersion.Compare(candidate,first);
        });
        assert(store.Current().state.selected==Identify(m1)&&store.Current().state.highSequence==2);
    }
#endif
    std::cout<<"Live release policy/state passed ("
#ifdef _WIN32
        <<"native CNG"
#else
        <<"portable fixture oracle; not cryptographic verification"
#endif
        <<")\n";
    return 0;
}
#ifdef AE_LIVE_STANDALONE
int main(int argc,char** argv){
    try{return case_live_release_policy(argc,argv);}
    catch(const std::exception& e){std::cerr<<"Live qualification exception: "<<e.what()<<'\n';return 1;}
}
#endif
