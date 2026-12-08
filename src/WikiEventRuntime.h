#pragma once
#include "WikiStartupReferences.h"
#include "PublicCatalog.h"
#include "HttpClient.h"
#include "WikiAcquisition.h"
namespace AlterEgo::WikiEvents {
inline EventProjection Fetch(bool& attempted,bool manual) {
    WikiAcquisition::Budget budget;
    const auto cancelled=[manual]{return !WikiReferenceStartup::RetrievalAllowed(manual);};
    auto request=[&attempted,&budget,&cancelled](const char* url,bool wrapped){
        Background::Checkpoint();
        if(cancelled())throw Background::Cancelled{};
        if(!budget.Request(std::char_traits<char>::length(url)))throw std::runtime_error("Wiki event request budget");
        auto response=Skinventory::HttpClient::GetWikiEx(url,cancelled);
        response.AccumulateCompletedAttempt(attempted);
        Background::Checkpoint();
        if(cancelled()||response.disposition==Skinventory::HttpDisposition::Cancelled)throw Background::Cancelled{};
        if(response.status_code!=200)throw std::runtime_error("Wiki HTTP "+std::to_string(response.status_code));
        if(!budget.Response(response.body.size()))throw std::runtime_error("Wiki event response budget");
        auto result=InterpretResponse(response.body,wrapped);
        if(result.discovered.empty())throw std::runtime_error("No usable Wiki event phases");
        return result;
    };
    try{
        return request("https://wiki.guildwars2.com/api.php?action=parse&page=Widget%3AEvent_timer%2Fdata.json&prop=wikitext%7Crevid&format=json",true);
    }catch(const Background::Cancelled&){throw;}
    catch(...){
        return request("https://wiki.guildwars2.com/wiki/Widget:Event_timer/data.json?action=raw",false);
    }
}
inline bool Refresh(const std::string& root,bool manual=false) {
    if(!WikiReferenceStartup::RetrievalAllowed(manual)||
       !Due(*Get(),PublicCatalog::Now(),manual))return false;
    namespace F=RefreshEngine;
    auto claim=F::ClaimScope({F::ReferenceSource::Wiki,F::ReferenceDataset::EventSchedules,F::ScopeKind::Dataset,{}},manual,
        WikiAcquisition::For(F::ReferenceDataset::EventSchedules).retry);
    if(!claim||busy.exchange(true))return false;
    SetStatus("Refreshing event timers...");
    return Background::Workers().Launch([root,manual,claim]{
        ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
        if(!WikiReferenceStartup::RetrievalAllowed(manual))throw Background::Cancelled{};
        const auto attempt=PublicCatalog::Now();
        WikiAcquisition::LegacyAttempt outcome(claim,[manual]{return !WikiReferenceStartup::RetrievalAllowed(manual);},[&]{
            Cache::Wiki::WithDb(root,[&](auto& db){
                if(!WikiReferenceStartup::RetrievalAllowed(manual))return;
                PublicCatalog::MarkAttempt(db,AttemptDataset,attempt);
                auto existing=*Get();existing.attempt=PublicCatalog::Fresh(db,AttemptDataset);Publish(std::move(existing));
            });
        });
        auto projection=Fetch(outcome.Attempted(),manual);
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
        outcome.Complete(complete?ApiActivity::ScopeOutcome::Complete:ApiActivity::ScopeOutcome::Partial,!complete);SetStatus(complete?"Event timers up to date":"Partial event coverage; prior phases retained");busy=false;
    },[]{SetStatus(Background::Workers().Stopping()?"Event timer refresh cancelled":"Event timer refresh failed; previous snapshot retained");busy=false;});
}
} // namespace AlterEgo::WikiEvents
