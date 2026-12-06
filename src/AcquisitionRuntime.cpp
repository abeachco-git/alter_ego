#include "AcquisitionRuntime.h"
#include "AcquisitionSources.h"
#include "WikiReferenceQuery.h"
#include "WikiCacheSchema.h"
#include "WikiAcquisition.h"
#include "InventorySource.h"
#include "NativeAccounts.h"
#include "CacheDatabase.h"
#include "OwnedSkins.h"
#include "Commerce.h"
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
};
struct Entry {
    Methods local,wiki;
    std::string candidatePage;
    std::vector<ScopeEntry> scopes;
};
struct AchievementEvidence {
    bool present=false,done=false;
    std::optional<int64_t> current,maximum;
};
struct Snapshot {
    std::shared_ptr<const Node> tree;
    std::map<Target,Entry> entries;
    std::string account;
    uint64_t credentialEpoch=0;
    int64_t achievementAt=0;
    std::map<uint32_t,AchievementEvidence> achievements;
    size_t requests=0;
    bool unavailable=false,limited=false;
};
struct Runtime {
    // Render-thread demand and expansion. A worker never reads these fields
    // directly. The atomic visit token fences transport and publication.
    bool seen=false,visible=false,pending=false,manual=false,allowLive=false,activeManual=false;
    uint64_t activeToken=0;
    Surface surface=Surface::Skins;
    Target target;
    Expansion expansion;
    std::string account,root;
    uint64_t credentialEpoch=0;
    Clock::time_point nextPoll{};
    SelectionFence fence;
    std::atomic<bool> busy{false};
    std::mutex mutex;
    std::shared_ptr<const Snapshot> snapshot;
};
Runtime& State(){static Runtime state;return state;}
int64_t Now(){return static_cast<int64_t>(std::time(nullptr));}
bool Allowed(uint64_t token){return State().fence.Matches(token)&&!Background::Workers().Stopping();}
std::shared_ptr<const Snapshot> ReadSnapshot(){
    auto& s=State();std::lock_guard<std::mutex> lock(s.mutex);return s.snapshot;
}
void Publish(uint64_t token,const Snapshot& next){
    auto& s=State();std::lock_guard<std::mutex> lock(s.mutex);
    if(Allowed(token))s.snapshot=std::make_shared<const Snapshot>(next);
}
void Check(uint64_t token){if(!Allowed(token))throw Background::Cancelled{};}
void Bound(Methods& m){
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
        if(type==EntityType::Item){
            const auto it=d->items.find(target.identity.id);
            if(it!=d->items.end())e.candidatePage=it->second.name;
            // Only an existing positive, qualified quote can describe a
            // current market option. Candidate mapping alone is not an offer.
            const auto p=Skinventory::Commerce::GetItemPriceStatus(target.identity.id);
            if(p.price&&p.price->tradeable&&p.price->sell_quantity>0&&p.price->sell_price>0&&p.price->fetched_at_unix>0&&p.price->fetched_at_unix<=Now()){
                const bool fresh=F::TimedFresh(p.price->fetched_at_unix,Now(),Skinventory::Commerce::PriceTTL);
                MethodEvidence method;method.key="anet:market";method.label="Trading Post";
                method.method=Method::Market;method.conditional=true;method.observed=p.price->fetched_at_unix;
                method.availability=fresh?Availability::Current:Availability::Unknown;method.outputQuantity=1;
                if(!fresh){method.label+=" (stale quote)";method.detail="Cached listing; current purchase availability unknown.";} 
                method.componentsComplete=true;
                auto cost=Required("coin",Numeric(EntityType::Currency,1,"Coin"),p.price->sell_price);
                cost.observed=method.observed;method.components.push_back(std::move(cost));
                m.alternatives.push_back(std::move(method));
            }
        }
        Bound(m);e.local=std::move(m);
    }catch(...){/* preserve retained projection; never manufacture an empty observation */}
}
void ReadWiki(const std::string& root,const Target& target,Entry& e){
    Cache::Wiki::WithDb(root,[&](auto& db){
        auto m=WikiMethods(db,target);Bound(m);
        e.wiki=std::move(m);e.scopes=Scopes(target,e,db);
    });
}
std::shared_ptr<const Node> Project(const Target& target,const Expansion& expansion,Snapshot& out,
        const std::string& root,uint64_t token,bool wiki,std::set<Target>& localRead,std::set<Target>& wikiRead){
    std::set<Target> used;
    auto result=Resolve(target,expansion,[&](const Target& t){
        Check(token);used.insert(t);
        auto& e=out.entries[t];
        if(localRead.insert(t).second)ReadLocal(root,t,e);
        if(wiki&&wikiRead.insert(t).second){
            try{ReadWiki(root,t,e);}catch(...){out.unavailable=true;}
        }
        Methods combined=e.local;
        AppendMethods(combined,e.wiki);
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
            if(wiki&&wikiRead.insert(item).second)try{ReadWiki(root,item,entry);}catch(...){out.unavailable=true;}
            const auto n=entry.local.alternatives.size()+entry.wiki.alternatives.size();
            if(n)route.evidence.label+=" ("+std::to_string(n)+" known sources)";
        }
    }
    for(auto it=out.entries.begin();it!=out.entries.end();)
        if(!used.count(it->first))it=out.entries.erase(it);else ++it;
    return std::make_shared<const Node>(std::move(result));
}
bool RefreshScope(const std::string& root,const ScopeEntry& entry,bool manual,uint64_t token,
                  Q::Budget& budget,size_t& requests){
    auto scope=entry.scope;
    const auto typed=F::ReferenceScope{F::ReferenceSource::Wiki,scope.dataset,F::ScopeKind::Relationship,
        {F::ScopeIdentity::Page(scope.page)},scope.role};
    auto claim=Q::Admit(typed,Q::Demand::Selected,{entry.age.qualified,entry.age.attempt},Now(),
        Allowed(token),manual?Q::Authorization::Manual:Q::Authorization::Automatic);
    if(!claim)return false;
    ApiActivity::ReasonScope reason(claim->Reason());
    const auto allowed=[&]{return claim->Allowed(Allowed(token));};
    bool changed=false,attempted=false;
    auto failure=[&]{
        if(!attempted||!allowed())return;
        try{Cache::Wiki::WithDb(root,[&](auto& db){if(allowed())W::RecordAttempt(db,scope,Now());});}catch(...){}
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
            response.AccumulateAttempt(attempted);
            if(!allowed())throw Background::Cancelled{};
            if(response.status_code!=200||!budget.Response(response.body.size())||!claim->Response(response.body.size())){
                failure();claim->Finish(O::Failed,true);return changed;
            }
            auto observation=W::ParseSmw(response.body,scope,Now());
            // ParseSmw qualifies exact page relationships, not guessed
            // numerical identities. Keep those independent facts; the typed
            // query adapter never attaches unqualified rows to selected IDs.
            if(observation.relationships.size()>W::SmwPageLimit||!Q::ApplyFact(observation.qualification,1,0,true)){
                failure();claim->Finish(O::Invalid,true);return changed;
            }
            Cache::Wiki::WithDb(root,[&](auto& db){
                if(!allowed())throw Background::Cancelled{};
                auto merged=W::Merge(db,observation,Now());
                changed|=merged.merged>0||merged.retained>0;
            });
            if(!observation.continuation||*observation.continuation<=scope.offset)break;
            previousOffset=scope.offset;scope.offset=*observation.continuation;
        }
        claim->Finish(changed?O::Partial:attempted?O::Invalid:O::Unattempted,true);
    }catch(const Background::Cancelled&){claim->Finish(O::Cancelled,true);}
    catch(...){failure();claim->Finish(allowed()?attempted?O::Failed:O::Unattempted:O::Cancelled,true);}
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
void Run(std::string root,Target target,Expansion expansion,std::string account,
    uint64_t credentialEpoch,uint64_t token,bool manual,bool allowLive,std::shared_ptr<const Snapshot> previous){
    struct Done{~Done(){State().busy=false;}} done;
    Snapshot next;
    if(previous&&previous->tree&&SameTarget(previous->tree->target,target)){
        next.entries=previous->entries;
        if(previous->account==account&&previous->credentialEpoch==credentialEpoch){
            next.achievements=previous->achievements;next.achievementAt=previous->achievementAt;
        }
    }
    next.account=std::move(account);next.credentialEpoch=credentialEpoch;
    try{
        std::set<Target> localRead,wikiRead;
        next.tree=Project(target,expansion,next,root,token,false,localRead,wikiRead);
        Publish(token,next); // local and retained in-memory results, before Wiki I/O
        next.tree=Project(target,expansion,next,root,token,true,localRead,wikiRead);
        ReadAchievementProgress(root,next,token);
        Publish(token,next); // persistent qualified information before transport
        if(!allowLive||!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog))return;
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
            const bool changed=RefreshScope(root,scope,manual,token,budget,next.requests);
            Check(token);
            if(next.requests==before)continue; // fresh/denied/cooldown: no repeated reads
            // New exact associations can enrich other paths. Failed requests
            // only affect the matching age; preserve other cached projections.
            if(changed)wikiRead.clear();
            else for(const auto& [t,e]:next.entries)
                if(std::any_of(e.scopes.begin(),e.scopes.end(),[&](const auto& x){return SameScope(x.scope,scope.scope);}))
                    wikiRead.erase(t);
            next.tree=Project(target,expansion,next,root,token,true,localRead,wikiRead);
            Publish(token,next);
        }
        ReadAchievementProgress(root,next,token);Publish(token,next);
    }catch(const Background::Cancelled&){}
    catch(...){next.unavailable=true;Publish(token,next);}
}
void Invalidate(Runtime& s){s.fence.Advance();s.pending=false;s.manual=false;s.allowLive=false;}
void Queue(Runtime& s,bool manual,bool allowLive=true){
    s.fence.Advance();s.pending=true;s.manual=s.manual||manual;s.allowLive=s.allowLive||allowLive||manual;
    s.nextPoll=Clock::now()+std::chrono::seconds(60);
}
void Start(Runtime& s){
    if(!s.visible||!s.pending||s.busy.exchange(true))return;
    s.pending=false;const auto manual=s.manual,allowLive=s.allowLive;s.manual=false;s.allowLive=false;
    const auto previous=ReadSnapshot();
    const auto token=s.fence.Current();s.activeToken=token;s.activeManual=manual;
    Background::Workers().Launch([root=s.root,target=s.target,expansion=s.expansion,account=s.account,
        credentialEpoch=s.credentialEpoch,token,manual,allowLive,previous]{
        Run(root,target,expansion,account,credentialEpoch,token,manual,allowLive,previous);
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
void EntityActions(const Target& t,const std::string& label){
    UI::EntityContext("##acquisition_entity",[&]{
        if(t.identity.type==EntityType::Item){
            ReferenceEntityActions(label,LINK_ITEM,t.identity.id);
            if(UI::MenuAction("Find in Inventory",UI::MenuIcon::Search))OpenInventoryItem(t.identity.id);
        }else if(t.identity.type==EntityType::Achievement){AchievementReferenceActions(label,t.identity.id);return;}
        else if(t.identity.type==EntityType::Skin)ReferenceEntityActions(label,LINK_SKIN,t.identity.id);
        else CopyNameMenuItem(label);
        ReferenceWikiSearchAction(label);
    });
}
std::string ItemProgress(const Target& t,std::optional<int64_t> required,const std::string& account,
                         const I::ReadModel& view){
    if(account.empty())return "Select an account for progress";
    if(view.blockedCredentials.count(account))return "Account evidence unavailable";
    const auto a=std::find_if(view.accounts.begin(),view.accounts.end(),[&](const auto& row){return row.id==account;});
    if(a==view.accounts.end())return "Account evidence unavailable";
    if(t.identity.type==EntityType::Item){
        // Reuse the existing qualified loose-stock helper. Zero or a
        // partial fresh sum does not establish a confirmed shortage.
        const auto count=NativeAccounts::LooseCount(t.identity.id,account);
        // Shortage requires complete fresh personal loose-storage coverage.
        const auto fresh=[&](const std::string& scope,const std::string& character={}){
            const auto it=view.scopes.find({account,scope,character});
            return I::ScopePermitted(*a,scope)&&it!=view.scopes.end()&&it->second.status=="Ready"&&
                I::IsScopeFresh(account,scope,character,it->second.success);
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
               (!I::IsFresh(view,row)||!NativeInventory::UsableLoose(slot,account,{},flags!=view.inventory.flags.end()?flags->second:NativeInventory::ItemFlags{},true)))
                complete=false;
        }
        const auto progress=CompareStock(count,required,complete);
        if(progress.available){
            auto text=std::to_string(*progress.available)+" in verified loose stock";
            if(progress.shortage)text+="; "+std::to_string(*progress.shortage)+" short in loose stock";
            else if(!complete&&required&&count<*required)text+="; remaining quantity unverified";
            return text;
        }
        return "No verified loose stock; coverage stale or incomplete";
    }
    if(t.identity.type==EntityType::Currency){
        const auto found=view.scopes.find({account,"Wallet",{}});
        if(!I::ScopePermitted(*a,"Wallet")||found==view.scopes.end()||
           found->second.status!="Ready"||!I::IsScopeFresh(account,"Wallet",{},found->second.success))
            return "Wallet balance stale or unavailable";
        int64_t count=0;
        for(const auto& w:view.inventory.wallet)if(w.account==account&&w.id==t.identity.id){count=w.value;break;}
        const auto progress=CompareStock(count,required,true);
        if(t.identity.id==1){
            RenderCoins(count);
            if(progress.shortage){ImGui::SameLine();ImGui::TextDisabled("short");}
            return {};
        }
        auto text=std::to_string(count)+" available";
        if(progress.shortage)text+="; "+std::to_string(*progress.shortage)+" short";
        return text;
    }
    return {};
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
        ImGui::TextDisabled("No qualified methods available");
        if(node.truncated)ImGui::TextDisabled("Exploration limit reached");
        return;
    }
    for(const auto& route:node.alternatives){
        const auto& m=route.evidence;
        const auto id=PathId(route.path);ImGui::PushID(id.c_str());
        auto label=m.label;
        if(m.availability==Availability::Historical)label+=" (historical)";
        else if(m.key.rfind("wiki:",0)==0&&m.oldestObserved>0&&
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
            std::string hint=m.informational?"Related evidence, not an acquisition guarantee.":"Eligibility and completion are not inferred.";
            if(m.oldestObserved||m.observed)hint+="\nObserved: "+R::Age(m.oldestObserved?m.oldestObserved:m.observed,Now());
            if(!m.detail.empty())hint+="\n"+m.detail;
            UI::Hint(hint.c_str());
        }
        if(open&&route.expanded){
            ImGui::Indent();
            if(m.outputQuantity)ImGui::TextDisabled("Output: %lld",static_cast<long long>(*m.outputQuantity));
            if(!m.componentsComplete&&(!m.informational||m.key.rfind("wiki:",0)==0))ImGui::TextDisabled("Prerequisites or costs incomplete");
            if(m.conditional&&!m.informational)ImGui::TextDisabled("Conditions / eligibility not verified");
            if(m.key.rfind("wiki:",0)==0&&m.availability==Availability::Unknown)
                ImGui::TextDisabled("Current availability unverified");
            if(m.method==Method::Container&&m.selection==Selection::Unknown)ImGui::TextDisabled("Selection / chance unknown");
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
                if(quantity&&!amount.required&&!m.informational)text+=" (per method; total unknown)";
                if(!quantity&&!m.informational)text+=" (quantity unknown)";
                const bool childOpen=s.expansion.open.count(child.path)!=0;
                if(child.boundary==Boundary::Collapsed||child.boundary==Boundary::None||
                   child.boundary==Boundary::FurtherExpansion){
                    if(UI::DisclosureHeading("##component",childOpen,text.c_str())){
                        if(childOpen)s.expansion.open.erase(child.path);
                        else{
                            s.expansion.open.insert(child.path);opening=true;
                            if(child.boundary==Boundary::FurtherExpansion)s.expansion.further.insert(child.path);
                        }
                        changed=true;
                    }
                }else ImGui::TextWrapped("%s",text.c_str());
                if(ImGui::IsItemHovered()){
                    if(c.target&&c.target->identity.type==EntityType::Item&&c.target->identity.id){
                        if(const auto item=GW2API::GetItemInfo(c.target->identity.id))RenderItemDefinitionTooltip(*item);
                        else if(c.observed)UI::Hint(("Observed "+R::Age(c.observed,Now())).c_str());
                    }else if(c.observed)UI::Hint(("Observed "+R::Age(c.observed,Now())).c_str());
                }
                if(c.target)EntityActions(*c.target,name);
                if(coin&&quantity){ImGui::Indent();RenderCoins(*quantity);ImGui::Unindent();}
                if(child.boundary==Boundary::Cycle)ImGui::TextDisabled("Cycle; path stops here");
                else if(child.boundary==Boundary::Budget)ImGui::TextDisabled("Exploration limit reached");
                else if(child.boundary==Boundary::Unresolved)ImGui::TextDisabled("Identity unresolved");
                else if(child.boundary==Boundary::FurtherExpansion)ImGui::TextDisabled("Expand to explore beyond the default boundary");
                if(c.target&&c.target->identity.id){
                    ImGui::Indent();
                    if(c.target->identity.type==EntityType::Item||c.target->identity.type==EntityType::Currency){
                        const auto progress=ItemProgress(*c.target,amount.required,s.account,view);
                        if(!progress.empty())ImGui::TextDisabled("%s",progress.c_str());
                    }else if(c.target->identity.type==EntityType::Achievement){
                        const auto progress=AchievementProgress(*c.target,snapshot,s.account,view);
                        ImGui::TextDisabled("%s",progress.c_str());
                    }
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
    if(node.truncated)ImGui::TextDisabled("Additional methods not shown (limit)");
}
}
void BeginFrame(){State().seen=false;}
void EndFrame(){
    auto& s=State();
    if(!s.seen&&s.visible){s.visible=false;Invalidate(s);}
}
void Reset(){
    auto& s=State();s.seen=s.visible=s.pending=s.manual=false;s.expansion={};s.target={};s.account.clear();s.root.clear();
    s.credentialEpoch=0;s.nextPoll={};s.fence.Advance();s.allowLive=s.activeManual=false;s.activeToken=0;
    std::lock_guard<std::mutex> lock(s.mutex);s.snapshot.reset();
}
void Panel(Surface surface,const Target& target,const std::string& selectedAccount,bool showHeading){
    if(!target.Valid())return;
    auto& s=State();s.seen=true;
    const auto view=I::Read();
    const auto account=NativeAccounts::EffectiveBrowsingAccount(selectedAccount);
    const auto root=GW2API::GetDataDirectory();
    const bool changedTarget=s.surface!=surface||!SameTarget(s.target,target)||s.root!=root;
    if(changedTarget){
        s.expansion={};
        std::lock_guard<std::mutex> lock(s.mutex);s.snapshot.reset();
    }
    if(changedTarget||!s.visible||s.account!=account||s.credentialEpoch!=view->credentialEpoch){
        s.surface=surface;s.target=target;s.root=root;s.account=account;s.credentialEpoch=view->credentialEpoch;
        s.visible=true;Queue(s,false);
    }else if(!s.pending&&!s.busy&&Clock::now()>=s.nextPoll)Queue(s,false);
    Start(s);
    if(showHeading)RenderSectionHeader(target.identity.type==EntityType::Currency?"Related offers":"Acquisition",UI::SectionGold);
    auto snapshot=ReadSnapshot();
    if(!snapshot||!snapshot->tree||!SameTarget(snapshot->tree->target,target)){
        ImGui::TextDisabled("No structured information loaded yet");
        return;
    }
    if(target.identity.type==EntityType::Skin&&!account.empty()&&Skinventory::OwnedSkins::HasDataForAccount(account)&&
       Skinventory::OwnedSkins::IsOwnedForAccount(account,target.identity.id)){
        const auto fresh=F::TimedFresh(Skinventory::OwnedSkins::GetLastSuccessTime(),Now(),F::SkinOwnershipSeconds);
        ImGui::TextDisabled(fresh?"Skin unlocked":"Skin previously unlocked; ownership observation stale");
    }
    bool changed=false,opening=false;
    DrawNode(*snapshot->tree,s,*snapshot,*view,1,changed,opening);
    if(changed)Queue(s,false,opening);
}
void ManualRefresh(Surface surface){
    auto& s=State();
    if(!s.visible||!s.seen||s.surface!=surface||s.manual)return;
    if(s.busy&&s.fence.Matches(s.activeToken)){
        if(s.activeManual)return;
        // Coalesce a single explicitly requested refresh behind the current
        // selected work instead of cancelling an already admitted transport.
        s.pending=true;s.manual=true;s.allowLive=true;return;
    }
    Queue(s,true);Start(s);
}
Inspection Inspect(Surface surface){
    auto& s=State();Inspection out;
    out.selected=s.visible&&s.seen&&s.surface==surface;
    if(!out.selected)return out;
    out.busy=s.busy.load();out.queued=s.pending;out.canRefresh=!out.queued&&!out.busy;
    auto snapshot=ReadSnapshot();
    const auto now=Now();
    if(snapshot&&snapshot->tree&&SameTarget(snapshot->tree->target,s.target)){
        const auto& tree=*snapshot->tree;
        out.partial=!tree.coverageComplete;
        for(const auto& [target,entry]:snapshot->entries)for(const auto& scope:entry.scopes){
            R::Scope row;row.success=scope.identityQualified?scope.age.qualified:0;
            row.attempt=scope.age.attempt;
            row.automatic=AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog);
            row.fresh=F::TimedFresh(row.success,now,Q::For(scope.scope.dataset).interval);
            row.eligibility=Q::Eligibility(scope.scope.dataset,{scope.age.qualified,scope.age.attempt},now);
            row.failed=row.attempt>row.success&&!row.fresh;
            out.coverage.Add(row,now);
        }
        out.freshness.push_back({"Acquisition",tree.alternatives.empty()?"No qualified methods":
            std::to_string(tree.alternatives.size())+" methods; partial coverage",R::Tone::Warning});
        if(out.coverage.oldest)out.freshness.push_back({"Wiki evidence",R::Age(out.coverage.oldest,now)});
        if(snapshot->unavailable)out.freshness.push_back({"Wiki cache","Unavailable; retained evidence",R::Tone::Warning});
        if(snapshot->limited)out.freshness.push_back({"Exploration","Request limit reached",R::Tone::Warning});
    }else out.partial=true;
    if(out.partial)out.coverage.missing=true;
    if(out.busy||out.queued){
        R::Scope work;work.phase=out.busy?R::Phase::Working:R::Phase::Queued;
        out.coverage.Add(work,now);
        if(out.busy&&out.queued)++out.coverage.queued;
    }
    if(out.busy)out.activity.push_back({"Acquisition","Active"});
    if(out.queued)out.activity.push_back({"Acquisition","Queued"});
    return out;
}
}
