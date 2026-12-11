#pragma once
#include "NativeInventoryStore.h"
#include "RefreshPolicy.h"
#include "../include/gw2live_validation.hpp"

namespace AlterEgo::NativeInventory::LiveWallet {
// No balances are retained here. The account owner serializes admission;
// this is only a monotonic attempt clock and a session-local evidence receipt.
class Cadence {
    using Clock=std::chrono::steady_clock;
    GWL_Context attemptContext_{},receiptContext_{};
    Clock::time_point started_{},receivedStart_{};
    int64_t receivedStamp_=0;
    bool attempted_=false,received_=false;
public:
    bool Due(const GWL_Context& context,bool manual,Clock::time_point now)const{
        if(!gwl_contract::context(context))return false;
        const bool same=attempted_&&gwl_contract::same_context(attemptContext_,context);
        return RefreshEngine::LiveReadDue(RefreshEngine::LiveReadScope::Wallet,
            {true,true,manual,false,false,true},same?std::optional<Clock::time_point>(started_):std::nullopt,now);
    }
    bool Claim(const GWL_Context& context,bool manual,Clock::time_point now){
        if(!Due(context,manual,now))return false;
        attemptContext_=context;started_=now;attempted_=true;return true;
    }
    void Accepted(const GWL_Context& context,int64_t stamp){
        if(!attempted_||!gwl_contract::same_context(attemptContext_,context)||stamp<=0)return;
        receiptContext_=context;receivedStart_=started_;receivedStamp_=stamp;received_=true;
    }
    bool Current(const GWL_Context& context,int64_t stamp,Clock::time_point now)const{
        return received_&&stamp>0&&stamp==receivedStamp_&&
            gwl_contract::same_context(receiptContext_,context)&&now>=receivedStart_&&
            now-receivedStart_<std::chrono::seconds(RefreshEngine::LiveInventorySeconds);
    }
};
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
