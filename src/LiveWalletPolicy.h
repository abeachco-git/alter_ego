#pragma once
#include "NativeInventoryStore.h"
#include "LiveDemandCadence.h"

namespace AlterEgo::NativeInventory::LiveWallet {
// No balances are retained here. The account owner serializes admission;
// this is only a monotonic attempt clock and a session-local evidence receipt.
using Cadence=LiveDemand::Cadence<RefreshEngine::LiveReadScope::Wallet>;
// Wire identity and balance are independent of public currency definitions.
inline std::vector<CurrencyBalance> Qualified(const std::vector<GWL_WalletRow>& rows){
    std::vector<CurrencyBalance> out;
    std::set<uint32_t> seen;
    for(const auto& row:rows){
        if(!gwl_contract::row(row)||!seen.insert(row.currency_id).second)return {};
        if(row.balance.state!=GWL_VALUE_KNOWN||
           row.balance.value>static_cast<uint64_t>((std::numeric_limits<int64_t>::max)()))continue;
        out.push_back({row.currency_id,static_cast<int64_t>(row.balance.value)});
    }
    return out;
}
inline bool Complete(const std::vector<GWL_WalletRow>& rows,const std::vector<CurrencyBalance>& qualified,GWL_Status status){
    // Qualified validates every explicit row, including Gem. Older complete
    // receipts may omit Gem; sparse-absence callers retain their legacy boundary.
    return status==GWL_OK&&rows.size()==qualified.size();
}
inline int64_t CompleteStamp(const Projection& projection,const std::string& account){
    const auto it=projection.completeWalletUs.find(account);
    return it==projection.completeWalletUs.end()?0:it->second;
}
inline bool ApiEvidence(const WalletRow& row){
    return row.observedUs>0&&(row.source==WalletEvidence::Api||row.source==WalletEvidence::LegacyApi);
}
// A displaced API observation is independently stamped; the Live winner
// cannot borrow API coverage, and a missing legacy fallback is not zero.
inline bool HasApiFallback(const WalletRow& row){
    return row.source==WalletEvidence::Live&&row.apiFallback&&row.apiFallback->observedUs>0&&
        (row.apiFallback->source==WalletEvidence::Api||row.apiFallback->source==WalletEvidence::LegacyApi);
}
// The durable currency winner owns browsing. Receipt age is evaluated
// separately by IsWalletFresh and SelectBalance.
inline std::optional<WalletRow> DisplayRow(const WalletRow& row,bool /*liveCurrent*/,bool enabled=true){
    if(row.source!=WalletEvidence::Live)return row;
    const auto apiUs=HasApiFallback(row)&&row.apiFallback->source==WalletEvidence::Api?
        row.apiFallback->observedUs:0;
    if(RefreshEngine::PreferInGame(row.observedUs,apiUs,enabled))return row;
    if(!HasApiFallback(row))return {};
    const auto& f=*row.apiFallback;
    if(!f.value)return {};
    auto result=row;result.value=*f.value;result.source=f.source;result.observedUs=f.observedUs;result.apiFallback.reset();
    return result;
}
// One effective balance per recorded currency. Keep zero and independent
// provenance even when a presentation subsequently hides zero balances.
inline std::vector<WalletRow> DisplayRows(const std::vector<WalletRow>& rows,bool enabled,
    const std::set<std::string>& blocked={}){
    std::vector<WalletRow> selected;selected.reserve(rows.size());
    for(const auto& row:rows)
        if(auto value=DisplayRow(row,false,enabled&&!blocked.count(row.account)))
            selected.push_back(std::move(*value));
    return selected;
}
// Missing Live observations never become zero. Verified API omission retains
// the established affordability policy; lost or unqualified evidence does not.
inline std::optional<int64_t> SelectBalance(const WalletRow* row,bool apiUsable,bool liveCurrent){
    if(row&&row->source==WalletEvidence::Live){
        if(liveCurrent&&RefreshEngine::PreferInGame(row->observedUs,
            apiUsable&&HasApiFallback(*row)&&row->apiFallback->source==WalletEvidence::Api?
                row->apiFallback->observedUs:0))return row->value;
        if(apiUsable&&HasApiFallback(*row))return row->apiFallback->value.value_or(0);
        return {};
    }
    if(!apiUsable||(row&&!ApiEvidence(*row)))return {};
    return row?row->value:0;
}
}
