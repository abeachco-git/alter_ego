#include "AcquisitionRuntime.h"
#include "AcquisitionSources.h"
#include "WikiReferenceQuery.h"
#include "WikiCostQualification.h"
#include "WikiCacheSchema.h"
#include "WikiAcquisition.h"
#include "InventorySource.h"
#include "NativeAccounts.h"
#include "CacheDatabase.h"
#include "OwnedSkins.h"
#include "Commerce.h"
#include "MarketAcquisitionCore.h"
#include "WikiImage.h"
#include "Geography.h"
#include "GW2API.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "ItemPresentation.h"
#include <atomic>
#include <chrono>
#include <mutex>
#include <ctime>
#include <limits>

void OpenInventoryItem(uint32_t id);

namespace AlterEgo::Acquisition {
namespace {
namespace F=RefreshEngine;
namespace R=RefreshStatus;
namespace Q=WikiAcquisition;
namespace I=NativeAccounts::InventorySource;
using Clock=std::chrono::steady_clock;
using O=ApiActivity::ScopeOutcome;
struct ScopeEntry {
    W::Scope scope;
    W::Age age;
    bool identityQualified=false;
    F::ScopedStatus session{},walletSession{};
};
struct Entry {
    Methods local,wiki;
    std::string candidatePage;
    W::SkinPageProofs skinPages;
    std::vector<ScopeEntry> scopes;
};
struct AchievementEvidence {
    bool present=false,done=false;
    std::optional<int64_t> current,maximum;
};
struct Snapshot {
    std::shared_ptr<const Node> tree;
    std::map<Target,Entry> entries;
    std::map<std::string,std::string> vendorWaypoints;
    bool vendorWaypointsRead=false;
    std::string account;
    uint64_t credentialEpoch=0,publicGen=0,wikiGen=0,priceGen=0,achievementGen=0;
    int64_t nextEligible=0,achievementAt=0;
    Expansion expansion;
    std::map<uint32_t,AchievementEvidence> achievements;
    size_t requests=0;
    bool unavailable=false,limited=false,missingWiki=false;
    Startup::Readiness wiki=Startup::Readiness::NotStarted;
};
struct Runtime : SelectedDemand {
    Target target;
    Expansion expansion;
    std::string account,root;
    uint64_t credentialEpoch=0;
    Clock::time_point retryLocal{};
    bool automatic=false;
    Startup::Readiness wiki=Startup::Readiness::NotStarted; // frame-owner only; copy into worker
    std::atomic<bool> busy{false};
    std::mutex mutex;
    std::shared_ptr<const Snapshot> snapshot;
};
Runtime& State(){static Runtime state;return state;}
struct ShoppingState {
    bool seen=false,pending=false;
    uint64_t visit=0,publicGeneration=0,wikiGeneration=0,activeToken=0;
    Startup::Readiness wiki=Startup::Readiness::NotStarted;
    std::string root;
    SelectionFence fence;
    std::atomic<bool> busy{false};
    std::mutex mutex;
    std::shared_ptr<const ShoppingReference> reference;
};
ShoppingState& Shop(){static ShoppingState s;return s;}
std::shared_ptr<const ShoppingReference> ReadShop(){
    auto& s=Shop();std::lock_guard<std::mutex> lock(s.mutex);return s.reference;
}
void StartShop(){
    auto& s=Shop();
    if(!s.seen||!s.pending||s.busy.exchange(true))return;
    s.pending=false;const auto token=s.fence.Current();s.activeToken=token;const auto root=s.root;
    const auto wiki=s.wiki;
    Background::Workers().Launch([root,token,wiki]{
        auto& state=Shop();struct Done{~Done(){Shop().busy=false;}} done;
        auto allowed=[&]{return state.fence.Matches(token)&&!Background::Workers().Stopping();};
        auto next=std::make_shared<ShoppingReference>();
        next->generation=token;
        try{
            if(!allowed())return;
            // Read only locally cached, qualified vendor rows. No network
            // requests, no per-skin catalog scans, no nested owner locks.
            std::vector<W::Relationship> rows;
            std::vector<std::pair<uint32_t,W::Relationship>> skinRows;
            W::SkinPageProofs pageProofs;
            std::map<std::string,std::string> vendorWaypoints;
            std::map<uint32_t,std::set<uint32_t>> skins;
            try{
                const auto path=Storage::Paths(root).PublicCache();
                if(!root.empty()&&std::filesystem::exists(path)){
                    std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
                    Cache::WithPublicCache(path,Database::Connection::OpenMode::Existing,[&](auto& db){
                        Database::Transaction tx(db,Database::Transaction::Mode::Read);
                        if(!allowed())throw Background::Cancelled{};
                        skins=ReadDeterministicSkinItems(db);
                        pageProofs=ReadShoppingSkinPages(db,skins);
                        try{vendorWaypoints=ReadVendorLocationFallbacks([&](auto id,const auto& link){
                            return Geography::ResolveLocation(db,id,link);
                        });}catch(...){/* optional local destination evidence */}
                        tx.Commit();
                    });
                }else next->publicUnavailable=true;
            }catch(const Background::Cancelled&){throw;}
            catch(...){next->publicUnavailable=true;}
            if(!allowed())return;
            std::set<uint32_t> ids;
            for(const auto& [item,links]:skins)ids.insert(item);
            try{
                if(!Startup::Usable(wiki))next->wikiUnavailable=true;
                else if(!root.empty()&&std::filesystem::exists(Storage::Paths(root).WikiCache()))
                    rows=Cache::Wiki::WithDb(root,[&](auto& db){
                        auto exact=W::QualifiedVendorOffers(db,ids,16384,next->truncated);
                        exact.erase(std::remove_if(exact.begin(),exact.end(),[](const auto& row){
                            return W::ReadAvailability(row,W::Field::Availability)==W::Availability::Historical||
                                W::ReadAvailability(row,W::Field::VendorAvailability)==W::Availability::Historical;
                        }),exact.end());
                        bool partial=false;
                        if(exact.size()<16384)skinRows=W::SkinPageRows(db,W::Kind::Vendor,pageProofs,16384-exact.size(),partial);
                        else partial=!pageProofs.empty();
                        next->truncated|=partial;
                        return exact;
                    });
                else next->wikiMissing=true;
            }catch(const Background::Cancelled&){throw;}
            catch(...){next->wikiUnavailable=true;}
            next->unavailable=next->publicUnavailable||next->wikiMissing||next->wikiUnavailable;
            if(!allowed())return;
            for(const auto& row:rows){
                if(!allowed())return;
                const auto id=*row.object.id;
                auto found=skins.find(id);
                // A multi-skin association does not prove the selected skin
                // can be obtained from one unit. Retain it for detail discovery,
                // not deterministic Shopping estimates.
                if(found==skins.end()||found->second.size()!=1)continue;
                auto method=WikiMethod(row);
                if(!VisibleAcquisition(method.availability))continue;
                ApplyVendorLocationFallbacks(method,vendorWaypoints);
                next->bySkin[*found->second.begin()].push_back({id,std::move(method)});++next->offerCount;
            }
            for(const auto& [skin,row]:skinRows){
                if(!allowed())return;
                auto method=WikiMethod(row);
                if(!VisibleAcquisition(method.availability))continue;
                method.oldestObserved=std::min(method.oldestObserved,pageProofs.at(row.object.page).observed);
                // No arbitrary equipment ID or exact-item context action.
                ApplyVendorLocationFallbacks(method,vendorWaypoints);
                next->bySkin[skin].push_back({0,std::move(method)});++next->offerCount;
            }
        }catch(const Background::Cancelled&){return;}
        catch(...){next->unavailable=true;next->wikiUnavailable=true;}
        std::lock_guard<std::mutex> lock(state.mutex);
        if(!allowed())return;
        if(next->unavailable&&state.reference){
            auto retained=std::make_shared<ShoppingReference>(*state.reference);
            retained->unavailable=true;retained->generation=token;
            retained->publicUnavailable=next->publicUnavailable;retained->wikiMissing=next->wikiMissing;
            retained->wikiUnavailable=next->wikiUnavailable;state.reference=std::move(retained);
        }else state.reference=std::move(next);
    },[]{Shop().busy=false;});
}
int64_t Now(){return static_cast<int64_t>(std::time(nullptr));}
bool Allowed(uint64_t token){return State().Allows(token)&&!Background::Workers().Stopping();}
std::shared_ptr<const Snapshot> ReadSnapshot(){
    auto& s=State();std::lock_guard<std::mutex> lock(s.mutex);return s.snapshot;
}
F::ReferenceScope TypedScope(const W::Scope& scope){
    return {F::ReferenceSource::Wiki,scope.dataset,F::ScopeKind::Relationship,
        {F::ScopeIdentity::Page(scope.page)},scope.role};
}
F::ReferenceScope WalletScope(const W::Scope& scope){
    return {F::ReferenceSource::Wiki,F::ReferenceDataset::Vendors,F::ScopeKind::Dependent,
        {F::ScopeIdentity::Page(scope.page),F::ScopeIdentity::Page("Currency")},F::ScopeRole::Cost};
}
void Publish(uint64_t token,Snapshot& next){
    const auto now=Now();next.nextEligible=0;
    for(auto& [target,entry]:next.entries)for(auto& scope:entry.scopes){
        scope.session=F::InspectScope(TypedScope(scope.scope));
        if(scope.scope.dataset==F::ReferenceDataset::Vendors)scope.walletSession=F::InspectScope(WalletScope(scope.scope));
        const auto eligibility=Q::SelectedEligibility(scope.scope.dataset,{scope.age.qualified,scope.age.attempt},scope.session,now);
        const auto at=eligibility.due?F::AddSeconds(now,60):eligibility.at;
        if(at>now&&(!next.nextEligible||at<next.nextEligible))next.nextEligible=at;
    }
    auto& s=State();std::lock_guard<std::mutex> lock(s.mutex);
    if(Allowed(token))s.snapshot=std::make_shared<const Snapshot>(next);
}
void Check(uint64_t token){if(!Allowed(token))throw Background::Cancelled{};}
void Bound(Methods& m){
    // Historical evidence remains in its source owner, but must not consume
    // the visible acquisition projection's finite alternative/component budget.
    m.alternatives.erase(std::remove_if(m.alternatives.begin(),m.alternatives.end(),
        [](const auto& route){return !VisibleAcquisition(route.availability);}),m.alternatives.end());
    constexpr size_t limit=128;
    if(m.alternatives.size()>limit){m.alternatives.resize(limit);m.truncated=true;}
    size_t componentsLeft=512;
    for(auto& route:m.alternatives){
        const auto keep=std::min(limit,componentsLeft);
        if(route.components.size()>keep){
            route.components.resize(keep);route.componentsComplete=false;m.truncated=true;
        }
        componentsLeft-=route.components.size();
    }
}
bool SameScope(const W::Scope& a,const W::Scope& b){
    return std::tie(a.dataset,a.role,a.page)==std::tie(b.dataset,b.role,b.page);
}
std::vector<ScopeEntry> Scopes(const Target& t,const Entry& entry,Database::Connection& db){
    std::vector<ScopeEntry> out;
    const auto type=t.identity.type==EntityType::WikiPage?t.pageType:t.identity.type;
    auto add=[&](W::Scope s,bool exact){
        if(!W::SafeSmwPage(s.page)||!W::ValidScope(s))return;
        out.push_back({s,W::ReadAge(db,s),exact});
    };
    if(type==EntityType::Item){
        // An exact retained endpoint page is preferred. An ArenaNet display
        // name is only a bounded query candidate; numeric joins still require
        // the parser's independently qualified typed ID.
        auto pages=entry.wiki.exactPages;
        if(t.identity.type==EntityType::WikiPage)pages.insert(t.identity.text);
        const bool exact=!pages.empty();
        if(pages.empty()&&!entry.candidatePage.empty())pages.insert(entry.candidatePage);
        if(pages.size()!=1)return out; // ambiguous aliases: no guessed target
        const auto& page=*pages.begin();
        add({W::ReferenceDataset::Vendors,W::ScopeRole::SoldItem,page,0},exact);
        add({W::ReferenceDataset::Containers,W::ScopeRole::Child,page,0},exact);
    }else if(type==EntityType::Collection&&t.identity.type==EntityType::WikiPage)
        add({W::ReferenceDataset::Collections,W::ScopeRole::Group,t.identity.text,0},true);
    return out;
}
void ReadLocal(const std::string& root,const Target& target,Entry& e){
    if(!target.identity.id)return;
    const auto type=target.identity.type;
    if(type!=EntityType::Skin&&type!=EntityType::Item)return;
    try{
        auto d=ReadCached(root,target.identity.id,type==EntityType::Skin);
        if(!d)return;
        auto m=LocalMethods(target,*d);
        if(type==EntityType::Skin)e.skinPages=std::move(d->skinPages);
        if(type==EntityType::Item){
            const auto it=d->items.find(target.identity.id);
            if(it!=d->items.end())e.candidatePage=it->second.name;
            // Only an existing positive, qualified quote can describe a
            // current market option. Candidate mapping alone is not an offer.
            const auto p=Skinventory::Commerce::GetItemPriceStatus(target.identity.id);
            if(p.price)if(auto market=ProjectMarketPurchase(*p.price,target.identity.id,Now(),Skinventory::Commerce::PriceTTL))
                m.alternatives.push_back(std::move(market->method));
        }
        Bound(m);e.local=std::move(m);
    }catch(...){/* preserve retained projection; never manufacture an empty observation */}
}
void ReadWiki(const std::string& root,const Target& target,Entry& e,uint64_t token){
    // Selected-detail worker only. Never nest the two public owners;
    // fence staged evidence against selection departure and owner changes.
    if(target.identity.type==EntityType::Item||
       (target.identity.type==EntityType::WikiPage&&target.pageType==EntityType::Item)||
       (target.identity.type==EntityType::Skin&&!e.skinPages.empty())){
        try{
            uint64_t wikiGen=0;
            auto candidates=Cache::Wiki::WithDb(root,[&](auto& db){
                Check(token);
                std::vector<W::Relationship> rows;
                if(target.identity.type==EntityType::Skin){
                    bool truncated=false;
                    for(auto& entry:W::SkinPageRows(db,W::Kind::Vendor,e.skinPages,128,truncated))
                        rows.push_back(std::move(entry.second));
                }else{
                    rows=W::ByEndpoint(db,W::Kind::Vendor,false,target.identity);
                    rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const auto& row){
                        return !MatchesEndpoint(target,row.object);
                    }),rows.end());
                }
                if(rows.size()>128)rows.resize(128);
                auto result=W::GatherLocalCostCandidates(db,rows,512);
                wikiGen=Cache::WikiRelationshipGeneration();
                return result;
            });
            const auto path=Storage::Paths(root).PublicCache();
            if(!candidates.empty()&&std::filesystem::exists(path)){
                uint64_t publicGen=0,inventoryGen=0;
                std::vector<W::LocalCostCandidate> proofs;
                {
                    std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
                    proofs=Cache::WithPublicCache(path,Database::Connection::OpenMode::Existing,[&](auto& db){
                        Check(token);
                        Database::Transaction tx(db,Database::Transaction::Mode::Read);
                        auto result=W::CorroborateLocalCosts(db,std::move(candidates));
                        publicGen=Cache::AcquisitionPublicGeneration();inventoryGen=Cache::InventoryPublicGeneration();
                        tx.Commit();return result;
                    });
                }
                if(!proofs.empty())Cache::Wiki::WithDb(root,[&](auto& db){
                    Check(token);
                    if(wikiGen==Cache::WikiRelationshipGeneration()&&publicGen==Cache::AcquisitionPublicGeneration()&&
                        inventoryGen==Cache::InventoryPublicGeneration())W::PersistLocalCosts(db,proofs);
                });
            }
        }catch(const Background::Cancelled&){throw;}
        catch(...){/* Optional qualification must not hide retained vendor facts. */}
    }
    Check(token);
    Cache::Wiki::WithDb(root,[&](auto& db){
        auto m=WikiMethods(db,target,&e.skinPages);Bound(m);
        e.wiki=std::move(m);e.scopes=Scopes(target,e,db);
    });
}
std::shared_ptr<const Node> Project(const Target& target,const Expansion& expansion,Snapshot& out,
        const std::string& root,uint64_t token,bool wiki,std::set<Target>& localRead,std::set<Target>& wikiRead){
    std::set<Target> used;
    if(wiki&&!out.vendorWaypointsRead){
        out.vendorWaypointsRead=true;
        try{
            Check(token);
            const auto path=Storage::Paths(root).PublicCache();
            if(!root.empty()&&std::filesystem::exists(path)){
                std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
                out.vendorWaypoints=Cache::WithPublicCache(path,Database::Connection::OpenMode::Existing,[&](auto& db){
                    Check(token);
                    Database::Transaction tx(db,Database::Transaction::Mode::Read);
                    auto qualified=ReadVendorLocationFallbacks([&](auto id,const auto& link){return Geography::ResolveLocation(db,id,link);});
                    tx.Commit();return qualified;
                });
            }
        }catch(const Background::Cancelled&){throw;}
        catch(...){/* optional location evidence must not fail acquisition */}
    }
    const auto readWiki=[&](const Target& t,Entry& e){
        if(!wiki||!wikiRead.insert(t).second)return;
        try{
            if(root.empty()||!std::filesystem::exists(Storage::Paths(root).WikiCache()))out.missingWiki=out.unavailable=true;
            else ReadWiki(root,t,e,token);
        }catch(const Background::Cancelled&){throw;}
        catch(...){out.unavailable=true;}
    };
    auto result=Resolve(target,expansion,[&](const Target& t){
        Check(token);used.insert(t);
        auto& e=out.entries[t];
        if(localRead.insert(t).second)ReadLocal(root,t,e);
        readWiki(t,e);
        Methods combined=e.local;
        AppendMethods(combined,e.wiki);
        for(auto& method:combined.alternatives)ApplyVendorLocationFallbacks(method,out.vendorWaypoints);
        Bound(combined);return combined;
    });
    // Direct associated items of a selected skin are immediate sources.
    // Open deeper paths only on explicit demand.
    if(target.identity.type==EntityType::Skin){
        size_t direct=0;
        for(auto& route:result.alternatives){
            if(route.evidence.method!=Method::DefaultSkin&&route.evidence.method!=Method::Unlock)continue;
            const auto rootEntry=out.entries.find(target);
            if(rootEntry==out.entries.end())break;
            const auto& alternatives=rootEntry->second.local.alternatives;
            const auto method=std::find_if(alternatives.begin(),alternatives.end(),
                [&](const auto& m){return m.key==route.evidence.key;});
            if(method==alternatives.end()||method->components.empty()||!method->components.front().target)continue;
            const auto item=*method->components.front().target;
            if(!used.count(item)&&direct>=4){result.truncated=true;continue;}
            if(used.insert(item).second)++direct;
            auto& entry=out.entries[item];
            Check(token);
            if(localRead.insert(item).second)ReadLocal(root,item,entry);
            readWiki(item,entry);
            const auto countVisible=[](const Methods& m){return std::count_if(m.alternatives.begin(),m.alternatives.end(),
                [](const auto& x){return VisibleAcquisition(x.availability);});};
            const auto n=countVisible(entry.local)+countVisible(entry.wiki);
            if(n)route.evidence.label+=" ("+std::to_string(n)+" known sources)";
        }
    }
    for(auto it=out.entries.begin();it!=out.entries.end();)
        if(!used.count(it->first))it=out.entries.erase(it);else ++it;
    return std::make_shared<const Node>(std::move(result));
}
bool RefreshScope(const std::string& root,const ScopeEntry& entry,bool manual,uint64_t token,
                  Q::Budget& budget,size_t& requests,bool& databaseFailed){
    auto scope=entry.scope;
    const auto typed=TypedScope(scope);
    // Only a legitimately admitted selected vendor acquisition can admit
    // this exact shared class dependency. No Shopping path invokes it.
    const auto walletScope=WalletScope(scope);
    std::vector<F::ReferenceScope> dependencies;
    if(scope.dataset==F::ReferenceDataset::Vendors)dependencies.push_back(walletScope);
    auto claim=Q::Admit(typed,Q::Demand::Selected,{entry.age.qualified,entry.age.attempt},Now(),
        Allowed(token),manual?Q::Authorization::Manual:Q::Authorization::Automatic,std::move(dependencies));
    if(!claim)return false;
    ApiActivity::ReasonScope reason(claim->Reason());
    const auto allowed=[&]{return claim->Allowed(Allowed(token));};
    bool changed=false,attempted=false,accepted=false,walletNeeded=false;
    auto failure=[&]{
        if(!attempted||!allowed())return;
        try{Cache::Wiki::WithDb(root,[&](auto& db){if(allowed())W::RecordAttempt(db,scope,Now());});}catch(...){databaseFailed=true;}
    };
    try{
        uint64_t previousOffset=0;
        for(size_t page=0;page<2;++page){
            if(!allowed())throw Background::Cancelled{};
            const auto query=W::SmwRequest(scope);
            if(query.empty())break;
            const auto url="https://wiki.guildwars2.com/api.php?"+query;
            if(!budget.Request(url.size(),page!=0))break;
            const bool admitted=page==0?claim->Request(url.size(),Allowed(token)):
                claim->ContinueOffset(url.size(),previousOffset,scope.offset,Allowed(token));
            if(!admitted)break;
            ++requests;
            auto response=Skinventory::HttpClient::GetWikiEx(url,[&]{return !allowed();});
            response.AccumulateCompletedAttempt(attempted);
            if(!allowed())throw Background::Cancelled{};
            if(response.disposition==Skinventory::HttpDisposition::Cancelled)throw Background::Cancelled{};
            if(!response.CompletedTransportAttempt()){claim->Finish(accepted?O::Partial:O::Unattempted,true);return changed;}
            if(response.status_code!=200||!budget.Response(response.body.size())||!claim->Response(response.body.size())){
                failure();claim->Finish(O::Failed,true);return changed;
            }
            auto observation=W::ParseSmw(response.body,scope,Now());
            // ParseSmw qualifies exact page relationships, not guessed
            // numerical identities. Keep those independent facts; the typed
            // query adapter never attaches unqualified rows to selected IDs.
            if(observation.qualification==Q::Qualification::NoFacts){accepted=true;break;}
            if(observation.relationships.size()>W::SmwPageLimit||!Q::ApplyFact(observation.qualification,1,0,true)){
                failure();claim->Finish(O::Invalid,true);return changed;
            }
            try{
                Cache::Wiki::WithDb(root,[&](auto& db){
                    if(!allowed())throw Background::Cancelled{};
                    auto merged=W::Merge(db,observation,Now());
                    changed|=merged.merged>0||merged.retained>0;
                });
                accepted=true;
            }catch(const Background::Cancelled&){throw;}
            catch(...){databaseFailed=true;throw;}
            if(scope.dataset==F::ReferenceDataset::Vendors)
                for(const auto& row:observation.relationships)for(const auto& cost:row.costs)
                    if(!W::MonetaryMultiplier(cost.reference))walletNeeded=true;
            if(!observation.continuation||*observation.continuation<=scope.offset)break;
            previousOffset=scope.offset;scope.offset=*observation.continuation;
        }
        // One bounded class revision request, shared across offers and
        // subject to both the selected visit budget and dependent retry age.
        if(walletNeeded&&allowed()&&requests<8){
            W::Age age;
            try{age=Cache::Wiki::WithDb(root,[&](auto& db){return W::ReadWalletAge(db);});}
            catch(...){databaseFailed=true;throw;}
            const std::string url=std::string("https://wiki.guildwars2.com/api.php?")+W::WalletClassRequest;
            if(auto child=claim->AdmitDependent(walletScope,{age.qualified,age.attempt},Now(),Allowed(token),url.size())){
                if(!budget.Request(url.size(),false,true))child->Finish(O::Unattempted,true);
                else{
                    bool childAttempted=false;
                    const auto childAllowed=[&]{return allowed()&&child->Active();};
                    try{
                        ++requests;
                        auto response=Skinventory::HttpClient::GetWikiEx(url,[&]{return !childAllowed();});
                        response.AccumulateCompletedAttempt(childAttempted);
                        if(!childAllowed()||response.disposition==Skinventory::HttpDisposition::Cancelled)throw Background::Cancelled{};
                        const auto stamp=Now();
                        std::vector<W::WalletResource> facts;
                        if(response.status_code==200&&budget.Response(response.body.size())&&claim->Response(response.body.size()))
                            facts=W::ParseWalletResources(response.body,stamp);
                        if(!childAllowed())throw Background::Cancelled{};
                        try{
                            if(childAttempted)Cache::Wiki::WithDb(root,[&](auto& db){
                                if(!childAllowed())throw Background::Cancelled{};
                                Database::Transaction tx(db);
                                if(!facts.empty())changed|=W::MergeWalletResources(db,facts,stamp)>0;
                                else W::RecordWalletAttempt(db,stamp);
                                tx.Commit();
                            });
                        }catch(const Background::Cancelled&){throw;}
                        catch(...){databaseFailed=true;throw;}
                        child->Finish(!childAttempted?O::Unattempted:!facts.empty()?O::Partial:
                            response.status_code==200?O::Invalid:O::Failed,true);
                    }catch(const Background::Cancelled&){child->Finish(O::Cancelled,true);}
                    catch(...){
                        if(!databaseFailed&&childAttempted&&childAllowed())try{
                            Cache::Wiki::WithDb(root,[&](auto& db){if(childAllowed())W::RecordWalletAttempt(db,Now());});
                        }catch(...){databaseFailed=true;}
                        child->Finish(!childAllowed()?O::Cancelled:databaseFailed?O::Unattempted:childAttempted?O::Failed:O::Unattempted,true);
                    }
                }
            }
        }
        claim->Finish(accepted?O::Partial:O::Unattempted,true);
    }catch(const Background::Cancelled&){claim->Finish(O::Cancelled,true);}
    catch(...){
        if(!databaseFailed)failure();
        claim->Finish(!allowed()?O::Cancelled:databaseFailed?O::Unattempted:attempted?O::Failed:O::Unattempted,true);
    }
    return changed;
}
void ReadAchievementProgress(const std::string& root,Snapshot& out,uint64_t token){
    const auto clear=[&]{out.achievements.clear();out.achievementAt=0;};
    if(out.account.empty()){clear();return;}
    bool wanted=false;
    for(const auto& [target,entry]:out.entries){
        if(target.identity.type==EntityType::Achievement)wanted=true;
        for(const auto& method:entry.local.alternatives)
            if(method.method==Method::AchievementReward)wanted=true;
    }
    if(!wanted){clear();return;}
    try{
        const auto credential=NativeAccounts::FindLinked(out.account);
        if(!credential.permissions.count("progression")||!NativeAccounts::Current(credential)){clear();return;}
        Check(token);
        auto progress=Cache::ReadAchievements(root,out.account,Cache::AchievementSnapshotKind::Verified);
        if(!NativeAccounts::Current(credential)||!Allowed(token)){clear();return;}
        if(!progress){clear();return;}
        if(progress->fetchedAt<out.achievementAt)return;
        clear();out.achievementAt=progress->fetchedAt;
        for(const auto& [target,entry]:out.entries){
            for(const auto& method:entry.local.alternatives)for(const auto& c:method.components){
                if(!c.target||c.target->identity.type!=EntityType::Achievement)continue;
                const auto id=c.target->identity.id;
                const auto it=progress->entries.find(id);
                AchievementEvidence a;
                if(it!=progress->entries.end()){
                    const auto& p=it->second;a.present=true;a.done=p.done;
                    if(p.sourceFields&&(*p.sourceFields&Cache::AchievementProgress::Current))a.current=p.current;
                    if(p.sourceFields&&(*p.sourceFields&Cache::AchievementProgress::Max))a.maximum=p.max;
                }
                out.achievements[id]=a;
            }
        }
    }catch(...){/* retain same-account verified observations at their original ages */}
}
void Run(Surface surface,std::string root,Target target,Expansion expansion,std::string account,
    uint64_t credentialEpoch,uint64_t token,bool manual,bool allowLive,Startup::Readiness wiki,std::shared_ptr<const Snapshot> previous){
    struct Done{~Done(){State().busy=false;}} done;
    Snapshot next;
    if(!SelectedWikiDemand(surface)||!Allowed(token))return;
    const auto pg=Cache::AcquisitionPublicGeneration(),wg=Startup::Usable(wiki)?Cache::WikiRelationshipGeneration():uint64_t{0},cg=Skinventory::Commerce::GetPriceGeneration(),ag=Cache::AchievementGeneration();
    const bool same=previous&&previous->tree&&SameTarget(previous->tree->target,target);
    const bool prepared=same&&previous->wiki==wiki&&!previous->unavailable&&previous->publicGen==pg&&previous->wikiGen==wg&&previous->priceGen==cg&&
        previous->expansion.open==expansion.open&&previous->expansion.further==expansion.further;
    const bool progressCurrent=same&&previous->account==account&&previous->credentialEpoch==credentialEpoch&&previous->achievementGen==ag;
    if(prepared)next=*previous;
    if(!progressCurrent){next.achievements.clear();next.achievementAt=0;}
    next.requests=0;next.limited=false;
    if(same){
        next.entries=previous->entries;
        if(progressCurrent){
            next.achievements=previous->achievements;next.achievementAt=previous->achievementAt;
        }
    }
    next.account=std::move(account);next.credentialEpoch=credentialEpoch;
    next.publicGen=pg;next.wikiGen=wg;next.priceGen=cg;next.achievementGen=ag;next.expansion=expansion;next.wiki=wiki;
    try{
        std::set<Target> localRead,wikiRead;

        if(prepared){
            for(const auto& [t,entry]:next.entries){(void)entry;localRead.insert(t);wikiRead.insert(t);}
        }else{
            if(same&&previous->publicGen==pg&&previous->priceGen==cg)
                for(const auto& [t,entry]:next.entries)if(entry.local.localAvailable)localRead.insert(t);
            if(Startup::Usable(wiki)&&same&&previous->wiki==wiki&&previous->wikiGen==wg&&previous->publicGen==pg&&!previous->unavailable)
                for(const auto& [t,entry]:next.entries)if(entry.wiki.wikiAvailable)wikiRead.insert(t);
            next.unavailable=next.missingWiki=false;
            next.tree=Project(target,expansion,next,root,token,false,localRead,wikiRead);
            Publish(token,next);
            if(Startup::Usable(wiki))next.tree=Project(target,expansion,next,root,token,true,localRead,wikiRead);
        }
        if(!progressCurrent||!prepared)ReadAchievementProgress(root,next,token);
        Publish(token,next);
        if(!Startup::Usable(wiki)||next.unavailable||!allowLive||!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog))return;
        Q::Budget budget;
        // Only targets reached by the explicitly opened graph are eligible.
        // Freeze this work list; live results never recursively admit more I/O.
        std::vector<ScopeEntry> planned;
        auto addScopes=[&](const Entry& e){
            for(const auto& scope:e.scopes)
                if(std::none_of(planned.begin(),planned.end(),[&](const auto& x){return SameScope(x.scope,scope.scope);}))
                    planned.push_back(scope);
        };
        if(auto i=next.entries.find(target);i!=next.entries.end())addScopes(i->second);
        for(const auto& [t,e]:next.entries)if(!SameTarget(t,target))addScopes(e);
        for(const auto& scope:planned){
            Check(token);
            if(next.requests>=8){next.limited=true;break;}
            const auto before=next.requests;
            const bool changed=RefreshScope(root,scope,manual,token,budget,next.requests,next.unavailable);
            Check(token);
            if(next.requests==before)continue; // fresh/denied/cooldown: no repeated reads
            // New exact associations can enrich other paths. Failed requests
            // only affect the matching age; preserve other cached projections.
            if(changed)wikiRead.clear();
            else for(const auto& [t,e]:next.entries)
                if(std::any_of(e.scopes.begin(),e.scopes.end(),[&](const auto& x){return SameScope(x.scope,scope.scope);}))
                    wikiRead.erase(t);
            next.wikiGen=Cache::WikiRelationshipGeneration();
            next.tree=Project(target,expansion,next,root,token,true,localRead,wikiRead);
            Publish(token,next);
            if(next.unavailable)break;
        }
        if(next.requests)ReadAchievementProgress(root,next,token);
        Publish(token,next);
    }catch(const Background::Cancelled&){}
    catch(...){next.unavailable=true;Publish(token,next);}
}
void Queue(Runtime& s,bool manual,bool allowLive=true){
    s.Queue(manual,allowLive);s.retryLocal=Clock::now()+std::chrono::seconds(60);
}
void Start(Runtime& s){
    if(!s.seen||!s.visible||!s.pending||s.busy.exchange(true))return;
    const auto work=s.Take();
    if(!work){s.busy=false;return;}
    const auto previous=ReadSnapshot();
    Background::Workers().Launch([surface=s.surface,root=s.root,target=s.target,expansion=s.expansion,account=s.account,
        credentialEpoch=s.credentialEpoch,work=*work,wiki=s.wiki,previous]{
        Run(surface,root,target,expansion,account,credentialEpoch,work.token,work.manual,work.allowLive,wiki,previous);
    },[]{State().busy=false;});
}
std::string PathId(const Path& path){
    std::string id;
    for(const auto& component:path)id+=std::to_string(component.size())+":"+component;
    return id;
}
std::string DisplayName(const Target& t){
    if(t.identity.type==EntityType::Item&&t.identity.id){
        if(auto item=GW2API::GetItemInfo(t.identity.id);item&&!item->name.empty())return item->name;
    }
    return Label(t);
}
bool EntityActions(const Target& t,const std::string& label,const char* explore=nullptr){
    bool toggle=false;
    UI::EntityContext("##acquisition_entity",[&]{
        if(t.identity.type==EntityType::Item){
            ReferenceEntityActions(label,LINK_ITEM,t.identity.id);
            if(UI::MenuAction("Find in Inventory",UI::MenuIcon::Search))OpenInventoryItem(t.identity.id);
        }else if(t.identity.type==EntityType::Achievement){AchievementReferenceActions(label,t.identity.id);return;}
        else if(t.identity.type==EntityType::Skin)ReferenceEntityActions(label,LINK_SKIN,t.identity.id);
        else CopyNameMenuItem(label);
        ReferenceWikiSearchAction(label);
        if(explore){ImGui::Separator();toggle=UI::MenuAction(explore,UI::MenuIcon::Search);}
    });
    return toggle;
}
StockProgress ResourceProgress(const Target& t,std::optional<int64_t> required,const std::string& account,
                         const I::ReadModel& view,const std::string& character={}){
    if(account.empty())return {};
    if(view.blockedCredentials.count(account))return {};
    const auto a=std::find_if(view.accounts.begin(),view.accounts.end(),[&](const auto& row){return row.id==account;});
    if(a==view.accounts.end())return {};
    if(t.identity.type==EntityType::Item){
        // Reuse the existing qualified loose-stock helper. Zero or a
        // partial fresh sum does not establish a confirmed shortage.
        const auto count=I::LooseCount(view,t.identity.id,account,character);
        // Shortage requires complete fresh personal loose-storage coverage.
        const auto fresh=[&](const std::string& scope,const std::string& character={}){
            return I::ScopePermitted(*a,scope)&&I::IsStoredScopeUsable(view,account,scope,character);
        };
        const auto roster=view.inventory.rosters.find(account);
        const auto flags=view.inventory.flags.find(t.identity.id);
        bool complete=!view.inventory.privateReadFailed&&flags!=view.inventory.flags.end()&&flags->second.known&&
            fresh("Bank")&&fresh("Shared inventory")&&fresh("Materials")&&fresh("Roster")&&roster!=view.inventory.rosters.end();
        if(complete)for(const auto& ch:roster->second)if(!fresh("Bags",ch)){complete=false;break;}
        // Restricted or stale stock cannot prove a shortage.
        if(auto it=view.index.find(t.identity.id);it!=view.index.end())for(auto index:it->second){
            const auto& row=view.inventory.rows[index];const auto& slot=row.slot;
            if(slot.account==account&&
               (slot.scope=="Bank"||slot.scope=="Shared inventory"||slot.scope=="Materials"||slot.scope=="Bags")&&
               !NativeInventory::EquippedBagObservation(slot)&&!NativeInventory::InstalledObservation(slot)&&
               (!I::IsFresh(view,row)||!NativeInventory::UsableLoose(slot,account,character,flags!=view.inventory.flags.end()?flags->second:NativeInventory::ItemFlags{},true)))
                complete=false;
        }
        return CompareStock(count,required,complete);
    }
    if(t.identity.type==EntityType::Currency){
        if(!I::ScopePermitted(*a,"Wallet")||!I::IsStoredScopeUsable(view,account,"Wallet"))
            return {};
        int64_t count=0;
        for(const auto& w:view.inventory.wallet)if(w.account==account&&w.id==t.identity.id){count=w.value;break;}
        return CompareStock(count,required,true);
    }
    return {};
}
// Shared immediate-resource row for selected details and Shopping hover.
// Wrap at the current content edge, preserving the existing denomination icons.
void CostSameLine(float width,float spacing,float right){
    if(ImGui::GetItemRectMax().x+spacing+width<=right)ImGui::SameLine(0,spacing);
}
void CostText(const std::string& text,bool muted,float right,bool inlineText=false,float spacing=0.f){
    if(inlineText)CostSameLine(ImGui::CalcTextSize(text.c_str()).x,spacing,right);
    if(muted)ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+std::max(1.f,right-ImGui::GetCursorScreenPos().x));
    ImGui::TextWrapped("%s",text.c_str());
    ImGui::PopTextWrapPos();
    if(muted)ImGui::PopStyleColor();
}
void CostCoins(int64_t amount,float right,float spacing=0.f){
    CostSameLine(CoinAmountWidth(amount),spacing,right);
    // Cost numerals use normal text or the scoped availability suffix
    // color. The denomination icons themselves remain unchanged.
    const auto numberColor=ImGui::GetStyleColorVec4(ImGuiCol_Text);
    RenderCoins(amount,false,right,&numberColor);
}
void DrawResourceBalance(bool coin,std::optional<int64_t> required,const StockProgress& progress,float right){
    const auto state=ClassifyResourceAvailability(progress,required);
    if(state==ResourceAvailability::Hidden)return;
    const auto color=state==ResourceAvailability::Sufficient?UI::SuccessText:
        state==ResourceAvailability::Shortage?UI::DestructiveText:
        state==ResourceAvailability::Partial?UI::WarningText:ImGui::GetStyleColorVec4(ImGuiCol_Text);
    const float gap=ImGui::GetStyle().ItemInnerSpacing.x;
    // Only the suffix inherits the semantic text color. Coin numerals
    // follow the same state; native denomination icons retain their colors.
    ImGui::PushStyleColor(ImGuiCol_Text,color);
    if(!coin){
        CostText(ResourceBalanceText(progress,required),false,right,true,gap);
    }else{
        CostText(progress.coverageComplete?"(Have":"(Have at least",false,right,true,gap);
        CostCoins(*progress.available,right,gap);
        if(state==ResourceAvailability::Shortage){
            CostText(";",false,right,true);
            CostCoins(*progress.shortage,right,gap);
            CostText("short)",false,right,true,gap);
        }else CostText(")",false,right,true);
    }
    ImGui::PopStyleColor();
}
void DrawResourceCost(const std::string& name,bool coin,std::optional<int64_t> quantity,
                      std::optional<int64_t> required,bool partial,bool showQuantityState,
                      const StockProgress& progress,float right){
    ImGui::Bullet();ImGui::BeginGroup();
    auto label=name;
    if(quantity)label+=coin?":":" x"+std::to_string(*quantity);
    else if(showQuantityState)label+=" (quantity unknown)";
    CostText(label,false,right);
    if(coin&&quantity)CostCoins(*quantity,right,ImGui::GetStyle().ItemInnerSpacing.x);
    if(quantity&&!required&&showQuantityState)
        CostText(partial?"(known portion; total unknown)":"(per method; total unknown)",true,right,true,ImGui::GetStyle().ItemInnerSpacing.x);
    DrawResourceBalance(coin,required,progress,right);
    ImGui::EndGroup();
}
std::string AchievementProgress(const Target& t,const Snapshot& snapshot,const std::string& account,
                               const I::ReadModel& view){
    if(account.empty()||snapshot.account!=account||view.credentialEpoch!=snapshot.credentialEpoch||
       view.blockedCredentials.count(account))return "Achievement progress unknown";
    const auto it=snapshot.achievements.find(t.identity.id);
    if(it==snapshot.achievements.end()||!snapshot.achievementAt)return "Achievement progress unknown";
    const bool fresh=F::TimedFresh(snapshot.achievementAt,Now(),F::DefaultObjectiveSeconds);
    const auto& p=it->second;
    if(!fresh)return p.done?"Previously completed; progress stale":"Progress stale";
    if(p.done)return "Previously completed; reward claim / repeat eligibility not inferred";
    if(p.current&&p.maximum)return std::to_string(*p.current)+"/"+std::to_string(*p.maximum)+" progress";
    return p.present?"Not completed; exact progress unknown":"No completion in verified account snapshot";
}
void DrawNode(const Node& node,Runtime& s,const Snapshot& snapshot,const I::ReadModel& view,
              std::optional<int64_t> needed,bool& changed,bool& opening){
    if(node.alternatives.empty()){
        ImGui::TextDisabled(Startup::Usable(snapshot.wiki)?"No qualified methods available":"No qualified local methods available");
        if(node.truncated)ImGui::TextDisabled("Exploration limit reached");
        return;
    }
    const auto renderRoute=[&](const RouteNode& route){
        const auto& m=route.evidence;
        const auto id=PathId(route.path);ImGui::PushID(id.c_str());
        auto label=m.label;
        if(m.method==Method::Market&&m.observed>0&&!F::TimedFresh(m.observed,Now(),Skinventory::Commerce::PriceTTL)&&label.find("(stale quote)")==std::string::npos)label+=" (stale quote)";
        if(m.key.rfind("wiki:",0)==0&&m.oldestObserved>0&&
            !F::TimedFresh(m.oldestObserved,Now(),Q::For(W::ReferenceDataset::Vendors).interval))label+=" (stale)";
        else if(m.selection==Selection::Choice)label+=" (choice)";
        else if(m.selection==Selection::Random)label+=" (random)";
        else if(m.informational)label+=" (reference)";
        const bool open=s.expansion.open.count(route.path)!=0;
        if(UI::DisclosureHeading("##method",open,label.c_str())){
            if(open)s.expansion.open.erase(route.path);else {s.expansion.open.insert(route.path);opening=true;}
            changed=true;
        }
        if(ImGui::IsItemHovered()){
            std::string hint;
            const auto append=[&](const std::string& line){if(!hint.empty())hint+="\n";hint+=line;};
            if(m.informational)append("Related evidence, not an acquisition guarantee.");
            if(m.method==Method::Market&&m.observed)
                append(Skinventory::MarketQuoteAge(m.observed,Now(),Skinventory::Commerce::PriceTTL));
            else if(m.oldestObserved||m.observed)append("Observed: "+R::Age(m.oldestObserved?m.oldestObserved:m.observed,Now()));
            if(m.method==Method::Container&&m.selection==Selection::Unknown)append("Selection / chance unknown.");
            if(!m.detail.empty())append(m.detail);
            if(!hint.empty())UI::Hint(hint.c_str());
        }
        if(!m.vendorPage.empty()&&VisibleAcquisition(m.availability))
            UI::EntityContext("##vendor_reference",[&]{VendorReferenceActions(m.vendorPage,m.vendorLocations,m.vendorWaypoints);});
        if(open&&route.expanded){
            ImGui::Indent();
            if(ShowOutputQuantity(m.outputQuantity))ImGui::TextDisabled("Receive x%lld",static_cast<long long>(*m.outputQuantity));
            if(!m.componentsComplete&&(!m.informational||m.key.rfind("wiki:",0)==0))ImGui::TextDisabled("Prerequisites or costs incomplete");
            if(!m.detail.empty())ImGui::TextWrapped("%s",m.detail.c_str());
            for(const auto& child:route.requirements){
                const auto& c=child.evidence;
                const auto path=PathId(child.path);ImGui::PushID(path.c_str());
                const auto name=c.target?DisplayName(*c.target):c.label;
                const auto amount=AmountFor(m,c,needed);
                const auto quantity=amount.required?amount.required:amount.perMethod;
                const bool coin=c.target&&c.target->identity.type==EntityType::Currency&&c.target->identity.id==1;
                auto text=name;
                if(quantity&&!coin)text+=" x"+std::to_string(*quantity);
                if(quantity&&!amount.required&&!m.informational)text+=c.quantityPartial?" (known portion; total unknown)":" (per method; total unknown)";
                if(!quantity&&!m.informational)text+=" (quantity unknown)";
                const bool childOpen=s.expansion.open.count(child.path)!=0;
                const bool resource=c.target&&(c.target->identity.type==EntityType::Item||c.target->identity.type==EntityType::Currency);
                // Preserve the existing disclosure of associated equipment, unlock items,
                // containers and other non-cost paths. Reverse Wallet offer costs
                // use the same bullet as forward vendor/recipe/market costs.
                const bool flat=(JointResourceMethod(m.method)&&!m.informational)||
                    (m.informational&&c.key.rfind("cost:",0)==0);
                const float right=ImGui::GetCursorScreenPos().x+ImGui::GetContentRegionAvail().x;
                const bool expandable=child.boundary==Boundary::Collapsed||child.boundary==Boundary::None||
                    child.boundary==Boundary::FurtherExpansion;
                const auto toggle=[&]{
                    if(childOpen)s.expansion.open.erase(child.path);
                    else{
                        s.expansion.open.insert(child.path);opening=true;
                        if(child.boundary==Boundary::FurtherExpansion)s.expansion.further.insert(child.path);
                    }
                    changed=true;
                };
                const auto progress=resource&&c.target->identity.id?ResourceProgress(*c.target,amount.required,s.account,view):StockProgress{};
                if(flat){
                    DrawResourceCost(name,coin,quantity,amount.required,c.quantityPartial,!m.informational,progress,right);
                }else{
                    if(resource)ImGui::BeginGroup();
                    if(expandable){
                        if(UI::DisclosureHeading("##component",childOpen,text.c_str()))toggle();
                    }else ImGui::TextWrapped("%s",text.c_str());
                    if(resource){
                        if(coin&&quantity)CostCoins(*quantity,right,ImGui::GetStyle().ItemInnerSpacing.x);
                        DrawResourceBalance(coin,amount.required,progress,right);
                        ImGui::EndGroup();
                    }
                }
                if(ImGui::IsItemHovered()){
                    if(c.target&&c.target->identity.type==EntityType::Item&&c.target->identity.id){
                        if(const auto item=GW2API::GetItemInfo(c.target->identity.id))RenderItemDefinitionTooltip(*item);
                        else if(c.observed)UI::Hint(("Observed "+R::Age(c.observed,Now())).c_str());
                    }else if(c.observed)UI::Hint(("Observed "+R::Age(c.observed,Now())).c_str());
                }
                if(c.target&&EntityActions(*c.target,name,flat&&expandable?
                    (childOpen?"Collapse acquisition paths":"Explore acquisition paths"):nullptr))toggle();
                if(child.boundary==Boundary::Cycle)ImGui::TextDisabled("Cycle; path stops here");
                else if(child.boundary==Boundary::Budget)ImGui::TextDisabled("Exploration limit reached");
                else if(child.boundary==Boundary::Unresolved)ImGui::TextDisabled("Identity unresolved");
                else if(!flat&&child.boundary==Boundary::FurtherExpansion)ImGui::TextDisabled("Expand to explore beyond the default boundary");
                if(c.target&&c.target->identity.id&&c.target->identity.type==EntityType::Achievement){
                    ImGui::Indent();
                    const auto progress=AchievementProgress(*c.target,snapshot,s.account,view);
                    ImGui::TextDisabled("%s",progress.c_str());
                    ImGui::Unindent();
                }
                if(childOpen&&child.child){ImGui::Indent();DrawNode(*child.child,s,snapshot,view,amount.required,changed,opening);ImGui::Unindent();}
                ImGui::PopID();
            }
            if(route.truncated)ImGui::TextDisabled("Additional prerequisites not shown (limit)");
            ImGui::Unindent();
        }
        ImGui::PopID();
    }
    ;
    std::vector<Method> keys;
    keys.reserve(node.alternatives.size());
    for(const auto& route:node.alternatives)keys.push_back(route.evidence.method);
    const auto groups=GroupPresentationSources(keys);
    const auto nodeId=PathId(node.path);
    ImGui::PushID(nodeId.c_str());
    for(const auto& group:groups){
        if(group.indices.size()==1){
            renderRoute(node.alternatives[group.indices.front()]);
            continue;
        }
        ImGui::PushID(static_cast<int>(group.key));
        const auto title=std::string(MethodHeading(group.key))+" ("+std::to_string(group.indices.size())+")###method_group";
        if(ImGui::TreeNode(title.c_str())){
            for(auto index:group.indices)renderRoute(node.alternatives[index]);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    ImGui::PopID();
    if(node.truncated)ImGui::TextDisabled("Additional methods not shown (limit)");
}
}
StockProgress InspectRequiredItemStock(uint32_t id,int64_t required,const std::string& account,
    const std::string& character,const I::ReadModel& view){
    return ResourceProgress({ScopeIdentity::Numeric(EntityType::Item,id),EntityType::Item,{}},required,account,view,character);
}
void BeginFrame(Startup::Readiness wiki){State().wiki=wiki;State().BeginFrame();Shop().seen=false;}
void EndFrame(){
    auto& s=State();
    s.EndFrame();
    auto& shop=Shop();
    if(!shop.seen&&shop.visit){shop.visit=0;shop.pending=false;shop.fence.Advance();}
}
void Reset(){
    auto& s=State();s.seen=s.visible=s.pending=s.manual=false;s.expansion={};s.target={};s.account.clear();s.root.clear();
    s.credentialEpoch=0;s.retryLocal={};s.Invalidate();s.activeManual=false;s.activeToken=0;s.automatic=false;s.wiki=Startup::Readiness::NotStarted;
    std::lock_guard<std::mutex> lock(s.mutex);s.snapshot.reset();
    auto& shop=Shop();shop.visit=0;shop.pending=shop.seen=false;shop.fence.Advance();
    shop.root.clear();shop.publicGeneration=shop.wikiGeneration=0;shop.wiki=Startup::Readiness::NotStarted;
    std::lock_guard<std::mutex> shopLock(shop.mutex);shop.reference.reset();
}
void VendorReferenceActions(const std::string& vendorPage,const std::vector<std::string>& locations,
        const std::map<std::string,std::string>& waypoints){
    if(vendorPage.empty())return;
    CopyNameMenuItem(vendorPage);
    ReferenceWikiSearchAction(vendorPage);
    // A qualified location page is useful even without an independently
    // verified waypoint. Keep every location with its exact offer.
    for(const auto& location:locations){
        ImGui::PushID(location.c_str());
        {
            const auto heading=UI::MenuObjectHeading("Location",location);
            UI::MenuSection section("location",heading.c_str(),true);
            CopyNameMenuItem(location);
            ReferenceWikiSearchAction(location);
            if(const auto it=waypoints.find(location);it!=waypoints.end())
                CopyNativeLinkMenuItem(it->second,"Copy Waypoint (location fallback)");
        }
        ImGui::PopID();
    }
}
void Panel(Surface surface,const Target& target,const std::string& selectedAccount,bool showHeading,const std::string& skinWeight){
    if(!SelectedWikiDemand(surface)||!target.Valid())return;
    auto& s=State();
    const auto view=I::Read();
    const auto account=NativeAccounts::EffectiveBrowsingAccount(selectedAccount);
    const auto root=GW2API::GetDataDirectory();
    const bool changedTarget=s.surface!=surface||!SameTarget(s.target,target)||s.root!=root;
    if(changedTarget){
        s.expansion={};
        std::lock_guard<std::mutex> lock(s.mutex);s.snapshot.reset();
    }
    const bool entering=changedTarget||!s.visible||s.account!=account||s.credentialEpoch!=view->credentialEpoch;
    s.Observe(surface);
    const bool automatic=AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog);
    if(entering){
        s.target=target;s.root=root;s.account=account;s.credentialEpoch=view->credentialEpoch;
        Queue(s,false);
    }else if(!s.pending&&!s.busy){
        const auto current=ReadSnapshot();
        const bool changed=current&&(current->wiki!=s.wiki||current->publicGen!=Cache::AcquisitionPublicGeneration()||
            (Startup::Usable(s.wiki)&&current->wikiGen!=Cache::WikiRelationshipGeneration())||current->priceGen!=Skinventory::Commerce::GetPriceGeneration()||current->achievementGen!=Cache::AchievementGeneration());
        const bool eligible=automatic&&current&&current->nextEligible>0&&Now()>=current->nextEligible;
        if(changed||eligible||(automatic&&!s.automatic)||((!current||current->unavailable)&&Clock::now()>=s.retryLocal))
            Queue(s,false);
    }
    s.automatic=automatic;
    Start(s);
    if(showHeading)RenderSectionHeader(target.identity.type==EntityType::Currency?"Related offers":"Acquisition",UI::SectionGold);
    if(Startup::Pending(s.wiki))RenderSpinner("Initializing: Wiki references");
    else if(!Startup::Usable(s.wiki))ImGui::TextDisabled("Wiki reference initialization unavailable.");
    auto snapshot=ReadSnapshot();
    if(!snapshot||!snapshot->tree||!SameTarget(snapshot->tree->target,target)){
        ImGui::TextDisabled("No structured information loaded yet");
        return;
    }
    if(surface!=Surface::Skins&&target.identity.type==EntityType::Skin&&!account.empty()&&Skinventory::OwnedSkins::HasDataForAccount(account)&&
       Skinventory::OwnedSkins::IsOwnedForAccount(account,target.identity.id)){
        const auto fresh=F::TimedFresh(Skinventory::OwnedSkins::GetLastSuccessTime(),Now(),F::SkinOwnershipSeconds);
        ImGui::TextDisabled(fresh?"Skin unlocked":"Skin previously unlocked; ownership observation stale");
    }
    if(snapshot->unavailable)ImGui::TextColored(UI::WarningText,"%s",snapshot->missingWiki?"Wiki database missing":"Wiki database unavailable");
    bool changed=false,opening=false;
    DrawNode(*snapshot->tree,s,*snapshot,*view,1,changed,opening);
    if(surface==Surface::Skins&&target.identity.type==EntityType::Skin){
        const auto id=target.identity.id;
        bool canonicalCoin=false,canonicalDescription=false;
        const auto inspect=[&](const Entry& entry){
            for(const auto& method:entry.wiki.alternatives){
                if(!VisibleAcquisition(method.availability))continue;
                if(method.method==Method::Vendor||method.method==Method::Container||method.method==Method::CollectionMembership)
                    canonicalDescription=true;
                if(method.method==Method::Vendor){
                    const auto offer=PurchaseFromMethod(method,0,PurchaseSource::Vendor,
                        F::TimedFresh(method.oldestObserved,Now(),Q::For(W::ReferenceDataset::Vendors).interval),
                        [](const Target&,std::optional<int64_t>){return StockProgress{};});
                    canonicalCoin|=CanonicalCoinVendor(offer);
                }
            }
        };
        if(const auto rootEntry=snapshot->entries.find(target);rootEntry!=snapshot->entries.end()){
            inspect(rootEntry->second);
            // Only immediate associated item routes, never nested ingredients.
            for(const auto& method:rootEntry->second.local.alternatives)
                if(method.method==Method::DefaultSkin||method.method==Method::Unlock)
                    for(const auto& c:method.components)
                        if(c.target)if(const auto item=snapshot->entries.find(*c.target);item!=snapshot->entries.end())inspect(item->second);
        }
        if(!canonicalCoin&&(!Skinventory::OwnedSkins::HasData()||!Skinventory::OwnedSkins::IsOwned(id))){
            const auto copper=Skinventory::Commerce::GetVendorPrice(id);
            if(copper>0){
                const auto estimate=CulturalArmorEstimate(copper);
                const auto& cost=estimate.components.front();
                ImGui::TextDisabled("%s",estimate.label.c_str());
                ImGui::TextWrapped("%s",estimate.detail.c_str());
                const float right=ImGui::GetCursorScreenPos().x+ImGui::GetContentRegionAvail().x;
                DrawResourceCost("Coin",true,cost.quantity,cost.quantity,false,true,
                    ResourceProgress(*cost.target,cost.quantity,s.account,*view),right);
            }
        }
        const auto description=Skinventory::WikiImage::GetWikiData(id);
        const bool hasDescription=!description.acquisition.empty()||!description.collection.empty()||!description.set_name.empty();
        if(hasDescription){
            // Retained legacy rows lack typed offer provenance. Never
            // render their vendor, cost or guessed waypoint fields.
            if(ImGui::TreeNode("Supplemental Wiki reference (not a purchase offer)")){
                if(!description.acquisition.empty())ImGui::TextWrapped("Description: %s",description.acquisition.c_str());
                if(!description.collection.empty())ImGui::TextWrapped("Collection: %s",description.collection.c_str());
                if(!description.set_name.empty())ImGui::TextWrapped("Set: %s",description.set_name.c_str());
                ImGui::TreePop();
            }
        }else if(!canonicalDescription&&Startup::Usable(s.wiki)&&snapshot->tree->wikiAvailable&&
                 !snapshot->unavailable&&!s.busy&&!s.pending){
            Skinventory::WikiImage::RequestSupplementalMetadata(id,target.label,skinWeight);
        }
    }
    if(changed)Queue(s,false,opening);
}
void ManualRefresh(Surface surface){
    if(!SelectedWikiDemand(surface)){
        // Explicit manual Shopping refresh may reload local data only.
        auto& shop=Shop();if(shop.seen&&!shop.busy){shop.pending=true;shop.fence.Advance();StartShop();}return;
    }
    auto& s=State();if(s.surface!=surface||!Startup::Usable(s.wiki))return;
    s.Manual(s.busy.load());Start(s);
}
std::shared_ptr<const ShoppingReference> ShoppingOffers(uint64_t visit){
    State().Observe(Surface::Shopping);
    auto& s=Shop();s.seen=true;
    const auto root=GW2API::GetDataDirectory();
    const auto wiki=State().wiki;
    const auto generation=Cache::AcquisitionPublicGeneration(),wg=Startup::Usable(wiki)?Cache::WikiRelationshipGeneration():uint64_t{0};
    if(s.root!=root){std::lock_guard<std::mutex> lock(s.mutex);s.reference.reset();}
    if(s.visit!=visit||s.root!=root||s.publicGeneration!=generation||s.wikiGeneration!=wg||s.wiki!=wiki){
        s.visit=visit;s.root=root;s.publicGeneration=generation;s.wikiGeneration=wg;s.wiki=wiki;s.pending=true;s.fence.Advance();
    }
    StartShop();return ReadShop();
}
const SkinCandidateMap& SkinStockCandidates(){
    // Shared render-thread projection. Recompute the unique mapping only
    // when Commerce publishes a new generation, not on a browser frame.
    static uint64_t generation=uint64_t(-1),inventoryGeneration=uint64_t(-1),publicGeneration=uint64_t(-1);
    static SkinCandidateMap candidates;
    const auto current=Skinventory::Commerce::GetMappingGeneration();
    const auto inventory=NativeAccounts::InventoryGeneration(),catalog=Cache::InventoryPublicGeneration();
    if(generation!=current||inventoryGeneration!=inventory||publicGeneration!=catalog){
        candidates=Skinventory::Commerce::UniqueSkinCandidates();
        // Existing tradeable mapping plus already cached deterministic links
        // for held items (including nontradeable materials/unlock items).
        // No metadata demand. Installed stock is rejected by LooseCount.
        const auto view=I::Read();
        for(const auto& [id,indices]:view->index){
            (void)indices;
            const auto item=GW2API::GetItemInfo(id);if(!item||item->verified_at<=0)continue;
            const auto skins=AssociatedSkins(item->default_skin,item->type,item->details);
            if(skins.size()!=1)continue;
            auto& ids=candidates[*skins.begin()];
            if(std::find(ids.begin(),ids.end(),id)==ids.end())ids.push_back(id);
        }
        generation=current;inventoryGeneration=inventory;publicGeneration=catalog;
    }
    return candidates;
}
PurchaseEvaluation::PurchaseEvaluation(std::string account)
    :account_(NativeAccounts::EffectiveBrowsingAccount(account)),view_(I::Read()){
    // An explicit All Accounts selection is not a pooled resource balance.
    if(account.empty())account_.clear();
}
AcquisitionStock PurchaseEvaluation::Stock(uint32_t skin,const SkinCandidateMap& candidates)const{
    if(account_.empty()||view_->blockedCredentials.count(account_))return {};
    auto found=candidates.find(skin);if(found==candidates.end())return {};
    return FindAcquisitionStock(found->second,[&](uint32_t id){return I::LooseCount(*view_,id,account_);});
}
AcquisitionStock SkinStock(uint32_t skin,const std::string& account,const SkinCandidateMap& candidates){
    return PurchaseEvaluation(account).Stock(skin,candidates);
}
PurchaseOffer PurchaseEvaluation::Evaluate(const MethodEvidence& m,uint32_t item,PurchaseSource source,bool fresh){
    return PurchaseFromMethod(m,item,source,fresh,[&](const Target& target,std::optional<int64_t> needed){
        auto it=resources_.find(target.identity);
        if(it==resources_.end())it=resources_.emplace(target.identity,ResourceProgress(target,{},account_,*view_)).first;
        const auto& prior=it->second;
        return prior.available?CompareStock(*prior.available,needed,prior.coverageComplete):StockProgress{};
    });
}
void RenderPurchaseDetails(const PurchaseOffer& offer){
    if(offer.historical)return;
    UI::TooltipLine(offer.label.c_str());
    if(offer.source==PurchaseSource::TradingPost&&offer.item){
        auto name=Skinventory::Commerce::GetItemName(offer.item);
        if(name.empty())name="Item #"+std::to_string(offer.item);
        UI::TooltipLine(("TP item: "+name).c_str());
        const auto age=Skinventory::MarketQuoteAge(offer.observed,Now(),Skinventory::Commerce::PriceTTL);
        if(!age.empty())UI::TooltipLine(age.c_str());
    }else if(offer.stale&&!IsCulturalEstimate(offer))UI::TooltipLine("Retained observation; refresh due");
    if(offer.stockCount>0)ImGui::Text("Verified loose stock: %lld",(long long)offer.stockCount);
    if(!offer.detail.empty())UI::TooltipLine(offer.detail.c_str());
    if(ShowOutputQuantity(offer.outputQuantity))ImGui::TextDisabled("Receive x%lld",static_cast<long long>(*offer.outputQuantity));
    const float right=ImGui::GetCursorScreenPos().x+UI::TooltipWrapWidth();
    if(offer.goldProgress&&offer.gold)
        DrawResourceCost("Coin",true,offer.gold,offer.gold,false,true,*offer.goldProgress,right);
    for(const auto& c:offer.costs){
        const auto& component=c.component;
        const bool coin=component.target&&component.target->identity.type==EntityType::Currency&&component.target->identity.id==1;
        const auto label=component.target?DisplayName(*component.target):component.label;
        DrawResourceCost(label,coin,c.required?c.required:component.quantity,c.required,
            component.quantityPartial,true,c.progress,right);
    }
    if(offer.requirements==Decision::No)ImGui::TextDisabled("Purchase requirements unmet");
}
Inspection Inspect(Surface surface,bool details){
    if(surface==Surface::Shopping){
        Inspection out;auto& s=Shop();out.selected=s.seen;if(!s.seen)return out;
        out.busy=s.busy.load()&&s.fence.Matches(s.activeToken);out.queued=s.pending;out.canRefresh=!s.busy&&!out.queued;
        out.partial=true;
        if(details){
            const auto snapshot=ReadShop();
            if(snapshot&&snapshot->generation==s.fence.Current()){
                out.freshness.push_back({"Local vendor offers",std::to_string(snapshot->offerCount)+" cached; partial coverage"});
                if(snapshot->publicUnavailable)out.freshness.push_back({"ArenaNet reference","Unavailable",R::Tone::Warning});
                if(snapshot->wikiMissing)out.freshness.push_back({"Wiki database","Missing",R::Tone::Warning});
                else if(snapshot->wikiUnavailable)out.freshness.push_back({"Wiki database","Unavailable",R::Tone::Warning});
                if(snapshot->truncated)out.activity.push_back({"Local vendor cache","Read limit reached",R::Tone::Warning});
            }
        }
        if(details&&out.busy)out.activity.push_back({"Local vendor cache","Reading"});
        if(details&&out.queued)out.activity.push_back({"Local vendor cache","Read pending"});
        return out;
    }
    auto& s=State();Inspection out;
    out.selected=s.visible&&s.seen&&s.surface==surface;
    if(!out.selected)return out;
    out.busy=s.busy.load()&&s.Allows(s.activeToken);out.queued=s.pending;out.canRefresh=Startup::Usable(s.wiki)&&!out.queued&&!s.busy;
    if(details){
        const auto snapshot=ReadSnapshot();
        const auto now=Now();
        if(snapshot&&snapshot->tree&&SameTarget(snapshot->tree->target,s.target)){
            out.partial=!snapshot->tree->coverageComplete;
            const char* issue=nullptr;
            for(const auto& [target,entry]:snapshot->entries)for(const auto& scope:entry.scopes){
                // Only linked retained fact ages count as selected-item data.
                // An unresolved numeric identity is not a failed retrieval.
                if(scope.identityQualified&&scope.age.qualified>0){
                    R::Scope row;row.success=scope.age.qualified;
                    row.fresh=F::TimedFresh(row.success,now,Q::For(scope.scope.dataset).interval);
                    out.coverage.Add(row,now);
                }
                const auto found=Q::SelectedIssue({scope.age.qualified,scope.age.attempt},scope.session);
                if(found&&(!issue||scope.session.retrySeconds>0))issue=found;
                const auto child=Q::SelectedIssue({},scope.walletSession);
                if(child)issue=child;
            }
            if(issue)out.activity.push_back({"Acquisition",issue,R::Tone::Warning});
            if(out.coverage.oldest)out.freshness.push_back(R::GroupRow("Wiki evidence",out.coverage,now));
            if(snapshot->limited)out.activity.push_back({"Exploration","Request limit reached",R::Tone::Warning});
        }else out.partial=true;
        if(snapshot&&snapshot->unavailable)out.freshness.push_back({"Wiki database",
            snapshot->missingWiki?"Missing":"Unavailable",R::Tone::Warning});
    }
    if(details&&Startup::Pending(s.wiki))out.activity.push_back({"Wiki references","Initializing"});
    // No synthetic retrieval scope for queued or active work.
    if(out.busy)if(details)out.activity.push_back({"Acquisition","Active"});
    if(out.queued)if(details)out.activity.push_back({"Acquisition","Queued"});
    return out;
}
}
