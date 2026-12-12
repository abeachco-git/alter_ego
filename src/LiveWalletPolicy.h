#pragma once
#include "NativeInventoryStore.h"
#include "LiveDemandCadence.h"

namespace AlterEgo::NativeInventory::LiveWallet {
// No balances are retained here. The account owner serializes admission;
// this is only a monotonic attempt clock and a session-local evidence receipt.
using Cadence=LiveDemand::Cadence<RefreshEngine::LiveReadScope::Wallet>;
// Wire validity is necessary, not sufficient. Public definitions are
// independently qualified by the existing currency catalog owner.
inline std::vector<CurrencyBalance> Qualified(const std::vector<GWL_WalletRow>& rows,
    const std::set<uint32_t>& publicIds){
    std::vector<CurrencyBalance> out;
    std::set<uint32_t> seen;
    for(const auto& row:rows){
        if(!gwl_contract::row(row)||!seen.insert(row.currency_id).second)return {};
        if(row.balance.state!=GWL_VALUE_KNOWN||!publicIds.count(row.currency_id)||
           row.balance.value>static_cast<uint64_t>((std::numeric_limits<int64_t>::max)()))continue;
        out.push_back({row.currency_id,static_cast<int64_t>(row.balance.value)});
    }
    return out;
}
// Missing Live observations never become zero. A known Live row may be
// used without an API scope clock, but retained Live rows cannot borrow it.
inline std::optional<int64_t> SelectBalance(const WalletRow* row,bool apiUsable,bool liveCurrent){
    if(row&&row->source==WalletEvidence::Live)
        return liveCurrent?std::optional<int64_t>(row->value):std::nullopt;
    if(!apiUsable)return {};
    return row?row->value:0;
}
}
