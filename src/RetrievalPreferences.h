#pragma once
#include "SettingsStore.h"
#include "AutoRefreshPolicy.h"
#include "PublicSeedRuntime.h"

namespace AlterEgo::RetrievalPreferences {
struct Automatic {bool enabled=AutoRefreshPolicy::DefaultEnabled;uint32_t mask=AutoRefreshPolicy::AllMask;};
inline Automatic ReadAutomatic(const Settings::Json& j){
    Automatic out;
    if(j.contains("auto_refresh_enabled")){
        Settings::ValidateValue('b',j.at("auto_refresh_enabled"));
        out.enabled=j.at("auto_refresh_enabled").get<bool>();
    }
    if(j.contains("auto_refresh_dataset_count"))
        Settings::ValidateValue('u',j.at("auto_refresh_dataset_count"));
    if(j.contains("auto_refresh_datasets")){
        Settings::ValidateValue('u',j.at("auto_refresh_datasets"));
        out.mask=j.at("auto_refresh_datasets").get<uint32_t>();
        const auto count=j.value("auto_refresh_dataset_count",15u);
        if(count<=static_cast<uint32_t>(AutoRefreshPolicy::Dataset::TradingPrices))
            out.mask|=1u<<static_cast<uint32_t>(AutoRefreshPolicy::Dataset::TradingPrices);
        out.mask&=AutoRefreshPolicy::AllMask;
    }
    return out;
}
inline PublicSeedRuntime::Preferences ReadSeed(const Settings::Json& j){
    PublicSeedRuntime::Preferences out;
    if(j.contains("seed_auto_bootstrap")){
        Settings::ValidateValue('b',j.at("seed_auto_bootstrap"));
        out.automatic=j.at("seed_auto_bootstrap").get<bool>();
    }
    if(j.contains("seed_profile")){
        Settings::ValidateValue('s',j.at("seed_profile"));
        const auto profile=j.at("seed_profile").get<std::string>();
        if(profile!="standard"&&profile!="full")throw std::runtime_error("Unknown seed profile");
        out.full=profile=="full";
    }
    return out;
}
inline void ResetAutomatic(bool& enabled){
    AutoRefreshPolicy::SetEnabled(false);AutoRefreshPolicy::SetMask(0);enabled=false;
}
// Stage independently validated values while ordinary retrieval remains off;
// full restoration publishes the master switch only after application.
inline void StageAutomatic(const Automatic& prefs,bool& enabled){
    enabled=prefs.enabled;AutoRefreshPolicy::SetMask(prefs.mask);
}
inline void FinishAutomatic(Settings::RestoreState state,bool& enabled){
    if(state==Settings::RestoreState::Absent)StageAutomatic({},enabled);
    else if(!Settings::Qualified(state)){ResetAutomatic(enabled);return;}
    AutoRefreshPolicy::SetEnabled(enabled);
}
template<class Read>
inline Settings::RestoreState RestoreSeed(Read read,PublicSeedRuntime::Preferences& out){
    out={false,false};
    const auto state=Settings::RestoreDocument(std::move(read),[&](const auto& doc){out=ReadSeed(doc);});
    if(state==Settings::RestoreState::Absent)out={};
    return state;
}
inline bool BootstrapArenaNet(const PublicSeedRuntime::Preferences& prefs,bool missing,bool reset){
    return prefs.automatic&&(missing||reset);
}
}
