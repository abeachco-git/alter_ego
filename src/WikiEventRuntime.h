#pragma once
#include "WikiStartupReferences.h"
#include "PublicCatalogCache.h"
#include "HttpClient.h"
#include "WikiAcquisition.h"
namespace AlterEgo::WikiEvents {
// A neutral result is not a failed source or an invitation to use the raw
// fallback. Carry its exact disposition through the owning worker.
struct NeutralFetch {Skinventory::HttpDisposition disposition;};
template<class Transport,class Stop>
EventProjection FetchWith(bool& attempted,Transport transport,Stop cancelled) {
    WikiAcquisition::Budget budget;
    auto request=[&](const char* url,bool wrapped){
        if(cancelled())throw Background::Cancelled{};
        if(!budget.Request(std::char_traits<char>::length(url)))throw std::runtime_error("Wiki event request budget");
        auto response=transport(url);
        response.AccumulateCompletedAttempt(attempted);
        if(cancelled())throw Background::Cancelled{};
        if(response.Neutral())throw NeutralFetch{response.disposition};
        if(response.status_code!=200)throw std::runtime_error("Wiki HTTP "+std::to_string(response.status_code));
        if(!budget.Response(response.body.size()))throw std::runtime_error("Wiki event response budget");
        auto result=InterpretResponse(response.body,wrapped);
        if(result.discovered.empty())throw std::runtime_error("No usable Wiki event phases");
        return result;
    };
    try{
        return request("https://wiki.guildwars2.com/api.php?action=parse&page=Widget%3AEvent_timer%2Fdata.json&prop=wikitext%7Crevid&format=json",true);
    }catch(const Background::Cancelled&){throw;}
    catch(const NeutralFetch&){throw;}
    catch(...){
        return request("https://wiki.guildwars2.com/wiki/Widget:Event_timer/data.json?action=raw",false);
    }
}
inline EventProjection Fetch(bool& attempted,bool manual){
    const auto cancelled=[manual]{return !WikiReferenceStartup::RetrievalAllowed(manual);};
    return FetchWith(attempted,[&](const char* url){return Skinventory::HttpClient::GetWikiEx(url,cancelled);},cancelled);
}
enum class RefreshResult { Neutral, Failed, Complete, Partial };
template<class Stop,class Record,class Work>
RefreshResult RunRefreshAttempt(const std::shared_ptr<RefreshEngine::ScopeClaim>& claim,
                                Stop stop,Record record,Work work){
    using O=ApiActivity::ScopeOutcome;
    WikiAcquisition::LegacyAttempt outcome(claim,stop,record);
    try{
        if(stop())throw Background::Cancelled{};
        const bool complete=work(outcome.Attempted());
        outcome.Complete(complete?O::Complete:O::Partial,!complete);
        return complete?RefreshResult::Complete:RefreshResult::Partial;
    }catch(const NeutralFetch& neutral){
        // A real earlier failure still owns its retry evidence; a neutral
        // fallback must not replace it. Never publish after ownership stops.
        const bool stopped=stop();
        if(!stopped&&outcome.Attempted())return RefreshResult::Failed;
        outcome.Complete(stopped||neutral.disposition==Skinventory::HttpDisposition::Cancelled?O::Cancelled:O::Unattempted,true);
        return RefreshResult::Neutral;
    }catch(const Background::Cancelled&){
        if(!stop()&&outcome.Attempted())return RefreshResult::Failed;
        outcome.Complete(O::Cancelled,true);return RefreshResult::Neutral;
    }catch(...){
        if(stop()){outcome.Complete(O::Cancelled,true);return RefreshResult::Neutral;}
        return RefreshResult::Failed;
    }
}
// The existing worker registry also invokes its failure callback when launch
// is rejected. Only entered work may report a failure, not this callback.
template<class Launch,class Work>
bool LaunchRefresh(const std::shared_ptr<RefreshEngine::ScopeClaim>& claim,Launch launch,Work work){
    if(!claim||busy.exchange(true))return false;
    const auto previous=Status();
    SetStatus("Refreshing event timers...");
    const auto finish=[previous](RefreshResult result){
        switch(result){
        case RefreshResult::Complete:SetStatus("Event timers up to date");break;
        case RefreshResult::Partial:SetStatus("Partial event coverage; prior phases retained");break;
        case RefreshResult::Failed:SetStatus("Event timer refresh failed; previous snapshot retained");break;
        case RefreshResult::Neutral:SetStatus(previous);break;
        }
        busy=false;
    };
    return launch([claim,work,finish]{
        const auto result=work();
        finish(result);
    },[claim,finish]{
        claim->Finish(ApiActivity::ScopeOutcome::Unattempted,true);
        finish(RefreshResult::Neutral);
    });
}
inline bool Refresh(const std::string& root,bool manual=false) {
    if(!WikiReferenceStartup::RetrievalAllowed(manual)||
       !Due(*Get(),PublicCatalog::Now(),manual))return false;
    namespace F=RefreshEngine;
    auto claim=F::ClaimScope({F::ReferenceSource::Wiki,F::ReferenceDataset::EventSchedules,F::ScopeKind::Dataset,{}},manual,
        WikiAcquisition::For(F::ReferenceDataset::EventSchedules).retry);
    return LaunchRefresh(claim,[](auto job,auto rejected){return Background::Workers().Launch(job,rejected);},[root,manual,claim]{
        ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
        const auto attempt=PublicCatalog::Now();
        return RunRefreshAttempt(claim,[manual]{return !WikiReferenceStartup::RetrievalAllowed(manual);},[&]{
            Cache::Wiki::WithDb(root,[&](auto& db){
                if(!WikiReferenceStartup::RetrievalAllowed(manual))return;
                PublicCatalog::MarkAttempt(db,AttemptDataset,attempt);
                auto existing=*Get();existing.attempt=PublicCatalog::Fresh(db,AttemptDataset);Publish(std::move(existing));
            });
        },[&](bool& attempted){
            auto projection=Fetch(attempted,manual);
            Background::Checkpoint();
            const auto observed=PublicCatalog::Now();
            auto next=Merge(*Get(),projection,observed);next.attempt=attempt;
            QualifyFromArenaNet(root,next);
            const bool complete=next.complete;
            Cache::Wiki::WithDb(root,[&](auto& db){
                Background::Checkpoint();
                if(!WikiReferenceStartup::RetrievalAllowed(manual))throw Background::Cancelled{};
                Database::Transaction tx(db);
                Store(db,next);StoreDiscovery(db,projection,observed);PublicCatalog::MarkAttempt(db,AttemptDataset,attempt);
                Background::Checkpoint();tx.Commit();
                Publish(std::move(next));
            });
            return complete;
        });
    });
}
} // namespace AlterEgo::WikiEvents
