#pragma once
#include "WikiConsumerStore.h"
#include "WikiRotationCache.h"
#include "WikiVaultFactCache.h"
#include "PublicCatalog.h"
#include "WikiAcquisition.h"
namespace AlterEgo::WikiConsumers {
// View generation is invalidated by actual page departure (including hidden
// and collapsed windows). An old manual request cannot inherit a later visit.
inline std::atomic<uint64_t> demand{0};
inline void SetDemand(int page){
    const auto value=static_cast<uint64_t>(page==3?1:page==6?2:0);
    const auto prior=demand.load();
    if((prior&3)!=value)demand.store(((prior&~uint64_t{3})+4)|value);
}
inline bool Visible(Dataset kind,uint64_t token){
    return token==demand.load()&&(token&3)==(kind==Dataset::VaultReference?1u:2u);
}
inline size_t Index(Dataset kind){
    for(size_t i=0;i<std::size(Sources);++i)if(Sources[i].dataset==kind)return i;
    throw std::invalid_argument("Unknown Wiki consumer dataset");
}
inline std::array<std::atomic<int64_t>,5> success{},attempts{};
inline void PublishAge(Dataset kind,Age age){
    success[Index(kind)]=age.qualified;attempts[Index(kind)]=age.attempt;
}
inline Age CurrentAge(Dataset kind){return {success[Index(kind)].load(),attempts[Index(kind)].load()};}
struct Anchor {int64_t observed=0;std::vector<std::string> names;};
inline void PublishStored(Database::Connection& db,int64_t now){
    auto raid=WikiRotations::ReadRaid(db,now).value_or(WikiRotations::Embedded().raid);
    auto fractals=WikiRotations::ReadFractals(db,now).value_or(WikiRotations::Embedded().fractals);
    auto next=WikiRotations::Snapshot(std::move(raid),std::move(fractals));
    // Independent evidence remains available without inventing coherent
    // forecast coverage. New disagreement suppresses that forecast.
    for(const auto& f:ReadFacts(db,Dataset::RaidBounties,now))
        if(f.observed>next.raid.observed&&next.raid.names[f.row][f.slot]!=f.name)next.raidForecastSafe=false;
    for(const auto& f:ReadFacts(db,Dataset::DailyFractals,now))
        if(f.observed>next.fractals.observed&&next.fractals.sets[f.row].dailies[f.slot]!=f.name)next.fractalForecastSafe=false;
    for(const auto& f:ReadFacts(db,Dataset::RecommendedFractals,now))
        if(f.observed>next.fractals.observed&&next.fractals.sets[f.row].recScales[f.slot]!=f.scale)next.fractalForecastSafe=false;
    for(const auto& f:ReadFacts(db,Dataset::FractalScales,now)){
        if(f.observed<=next.fractals.observed)continue;
        next.displayScales[f.row]=f.name;
        if(f.name!=next.fractals.scales[f.row])next.fractalForecastSafe=false;
    }
    auto vault=VaultObjectiveFacts::Read(db,now);
    for(const auto& fact:VaultObjectiveFacts::Embedded()){
        if(std::none_of(vault.begin(),vault.end(),[&](const auto& o){return VaultObjectiveFacts::Identity(o)==VaultObjectiveFacts::Identity(fact);}))
            vault.push_back(fact);
    }
    WikiRotations::Publish(std::move(next));
    VaultObjectiveFacts::Publish(std::move(vault));
}
inline void Load(const std::string& root){
    SetDemand(-1);
    for(const auto& s:Sources)PublishAge(s.dataset,{});
    try{
        Cache::Wiki::WithDb(root,[](auto& db){
            auto now=PublicCatalog::Now()+300;
            for(const auto& s:Sources){
                auto age=ReadAge(db,s.dataset);
                if(age.qualified>now)age.qualified=0;
                if(age.attempt>now)age.attempt=0;
                PublishAge(s.dataset,age);
            }
            PublishStored(db,now);
        });
    }catch(const std::runtime_error&){/* previously loaded embedded fallback */}
}
inline void Refresh(const std::string& root,Dataset kind,bool manual,const Anchor& anchor={}){
    namespace Q=WikiAcquisition;
    namespace F=RefreshEngine;
    const auto token=demand.load();
    const auto age=CurrentAge(kind);
    auto claim=Q::Admit({F::ReferenceSource::Wiki,kind,F::ScopeKind::Dataset,{}},Q::Demand::DatasetRefresh,
        {age.qualified,age.attempt},PublicCatalog::Now(),Visible(kind,token),
        manual?Q::Authorization::Manual:Q::Authorization::Automatic);
    if(!claim)return;
    Background::Workers().Launch([root,kind,token,manual,anchor,claim=std::move(claim)]{
        using O=ApiActivity::ScopeOutcome;
        ApiActivity::ReasonScope reason(claim->Reason());
        const auto allowed=[&]{return claim->Allowed(Visible(kind,token));};
        const auto check=[&]{Background::Checkpoint();if(!allowed())throw Background::Cancelled{};};
        const auto started=PublicCatalog::Now();
        bool attempted=false;
        const auto record=[&]{
            if(!attempted||!allowed())return;
            Cache::Wiki::WithDb(root,[&](auto& db){
                if(!allowed())return;
                Mark(db,kind,{0,started});PublishAge(kind,ReadAge(db,kind));
            });
        };
        Background::CompletedAttempt failure([&]{return !allowed();},record);
        try{
            check();
            const auto& source=Spec(kind);
            const std::string url=std::string("https://wiki.guildwars2.com/api.php?action=parse&page=")+source.query+"&prop=wikitext%7Crevid&format=json";
            if(!claim->Request(url.size(),Visible(kind,token))){claim->Finish(O::Unattempted);return;}
            const auto response=Skinventory::HttpClient::GetEx(url);
            response.AccumulateAttempt(attempted);check();
            if(response.status_code!=200||!claim->Response(response.body.size()))throw std::runtime_error("Wiki consumer HTTP or response budget");
            auto page=ReadPage(response.body,source);
            const auto observed=PublicCatalog::Now();
            auto vault=kind==Dataset::VaultReference?Vault(page,observed):VaultObjectiveFacts::Snapshot{};
            auto facts=kind==Dataset::VaultReference?RotationFacts{}:Rotation(page,kind,observed);
            if(vault.empty()&&facts.empty())throw std::runtime_error("No qualified Wiki consumer facts");
            check();
            bool complete=false;
            Cache::Wiki::WithDb(root,[&](auto& db){
                check();
                Database::Transaction tx(db);
                if(kind==Dataset::VaultReference){
                    VaultObjectiveFacts::Merge(db,vault,Q::Qualification::Partial,observed);
                }else{
                    const auto retained=MergeFacts(db,facts,observed);
                    if(!retained)throw std::runtime_error("No unambiguous rotation facts");
                    if(kind==Dataset::RaidBounties){
                        auto candidate=RaidCandidate(facts,observed,anchor.observed,anchor.names);
                        // Current ArenaNet membership qualifies the exact UTC
                        // anchor; changed modulus/index semantics remain gated.
                        if(candidate){
                            const auto prior=WikiRotations::ReadRaid(db,observed);
                            if(prior&&candidate->names==prior->names&&
                               candidate->anchorSet==(static_cast<int>((candidate->anchorUtc/86400-prior->anchorUtc/86400+prior->anchorSet)%12+12)%12)){
                                complete=WikiRotations::MergeRaid(db,*candidate,Q::Qualification::Complete,observed,anchor.names);
                            }
                        }
                    }else if(kind==Dataset::FractalScales){
                        complete=facts.size()==100&&retained==100;
                    }
                    // Daily/recommended facts are independently useful;
                    // no coherent promotion without qualified index dependency.
                }
                Mark(db,kind,{complete?observed:0,started});check();tx.Commit();
                PublishAge(kind,ReadAge(db,kind));PublishStored(db,observed+300);
            });
            failure.Dismiss();
            claim->Finish(complete?O::Complete:O::Partial,!complete);
        }catch(const Background::Cancelled&){
            failure.Dismiss();claim->Finish(O::Cancelled,true);
        }catch(...){
            failure.Finish();claim->Finish(allowed()?(attempted?O::Failed:O::Unattempted):O::Cancelled,true);
        }
    });
}
inline void RefreshClears(const std::string& root,bool manual,const Anchor& anchor){
    Refresh(root,Dataset::RaidBounties,manual,anchor);
    Refresh(root,Dataset::DailyFractals,manual);
    Refresh(root,Dataset::RecommendedFractals,manual);
    Refresh(root,Dataset::FractalScales,manual);
}
inline void RefreshVault(const std::string& root,bool manual){Refresh(root,Dataset::VaultReference,manual);}
}
