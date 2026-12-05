#pragma once
#include "WikiEventCache.h"
#include "PublicCatalog.h"
#include "HttpClient.h"
#include "WikiAcquisition.h"
namespace AlterEgo::WikiEvents {
inline std::atomic<bool> busy{false};
inline std::mutex statusMutex;
inline std::string status;
inline void SetStatus(const std::string& s){std::lock_guard<std::mutex> lock(statusMutex);status=s;}
inline std::string Status(){std::lock_guard<std::mutex> lock(statusMutex);return status;}
inline void Load(const std::string& root) {
    Publish(Embedded());busy=false;SetStatus("");
    try{Publish(LoadBest(root));}
    catch(...){SetStatus("SQLite unavailable; using embedded timers");}
}
inline EventProjection Fetch(bool& attempted) {
    auto request=[&attempted](const char* url,bool wrapped){
        Background::Checkpoint();
        auto response=Skinventory::HttpClient::GetEx(url);
        attempted=attempted||response.attempted;
        Background::Checkpoint();
        if(response.status_code!=200)throw std::runtime_error("Wiki HTTP "+std::to_string(response.status_code));
        auto result=InterpretResponse(response.body,wrapped);
        if(result.phases.empty())throw std::runtime_error("No usable Wiki event phases");
        return result;
    };
    try{
        return request("https://wiki.guildwars2.com/api.php?action=parse&page=Widget%3AEvent_timer%2Fdata.json&prop=wikitext%7Crevid&format=json",true);
    }catch(const Background::Cancelled&){throw;}
    catch(...){
        return request("https://wiki.guildwars2.com/wiki/Widget:Event_timer/data.json?action=raw",false);
    }
}
inline void Refresh(const std::string& root,bool manual=false) {
    if(!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog)||
       !Due(*Get(),PublicCatalog::Now(),manual))return;
    namespace F=RefreshEngine;
    auto claim=F::ClaimScope({F::ReferenceSource::Wiki,F::ReferenceDataset::EventSchedules,F::ScopeKind::Dataset,{}},manual,
        WikiAcquisition::For(F::ReferenceDataset::EventSchedules).retry);
    if(!claim||busy.exchange(true))return;
    SetStatus("Refreshing event timers...");
    Background::Workers().Launch([root,manual,claim]{
        ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
        if(!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog))throw Background::Cancelled{};
        const auto attempt=PublicCatalog::Now();
        bool attempted=false;
        Background::CompletedAttempt outcome([&]{
            if(PublicCatalog::RetrievalPaused(manual)){claim->Finish(ApiActivity::ScopeOutcome::Cancelled,true);return true;}
            if(!attempted){claim->Finish(ApiActivity::ScopeOutcome::Unattempted,true);return true;}
            return false;
        },[&]{
            claim->Finish(ApiActivity::ScopeOutcome::Failed,true);
            Cache::Wiki::WithDb(root,[&](auto& db){
                if(PublicCatalog::RetrievalPaused(manual))return;
                PublicCatalog::MarkAttempt(db,AttemptDataset,attempt);
                auto existing=*Get();existing.attempt=PublicCatalog::Fresh(db,AttemptDataset);Publish(std::move(existing));
            });
        });
        auto projection=Fetch(attempted);
        Background::Checkpoint();
        auto next=Merge(*Get(),projection,PublicCatalog::Now());next.attempt=attempt;
        QualifyFromArenaNet(root,next);
        const bool complete=next.complete;
        Cache::Wiki::WithDb(root,[&](auto& db){
            Background::Checkpoint();
            if(PublicCatalog::RetrievalPaused(manual))throw Background::Cancelled{};
            Database::Transaction tx(db);
            Store(db,next);PublicCatalog::MarkAttempt(db,AttemptDataset,attempt);
            Background::Checkpoint();tx.Commit();
            Publish(std::move(next));
        });
        outcome.Dismiss();claim->Finish(complete?ApiActivity::ScopeOutcome::Complete:ApiActivity::ScopeOutcome::Partial,!complete);SetStatus(complete?"Event timers up to date":"Partial event coverage; prior phases retained");busy=false;
    },[]{SetStatus(Background::Workers().Stopping()?"Event timer refresh cancelled":"Event timer refresh failed; previous snapshot retained");busy=false;});
}
} // namespace AlterEgo::WikiEvents
