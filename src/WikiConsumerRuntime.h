#pragma once
#include "WikiStartupReferences.h"
#include "PublicCatalog.h"
#include "WikiAcquisition.h"
namespace AlterEgo::WikiConsumers {
inline void Refresh(const std::string& root,Dataset kind,bool manual,const Anchor& anchor={}){
    if(!WikiReferenceStartup::RetrievalAllowed(manual))return;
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
        const auto allowed=[&]{return WikiReferenceStartup::RetrievalAllowed(manual)&&claim->Allowed(Visible(kind,token));};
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
            const auto response=Skinventory::HttpClient::GetWikiEx(url,[&]{return !allowed();});
            response.AccumulateCompletedAttempt(attempted);check();
            if(response.disposition==Skinventory::HttpDisposition::Cancelled)throw Background::Cancelled{};
            if(response.Neutral()){failure.Dismiss();claim->Finish(O::Unattempted,true);return;}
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
