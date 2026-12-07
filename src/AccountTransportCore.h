#pragma once
#include "HttpClient.h"
#include "UntrustedInput.h"
#include <stdexcept>

namespace AlterEgo::AccountTransport {
struct DeferredRequest {};
inline std::string Error(int code){
    if(code==429)return "Rate limited; retry later";
    if(code==401||code==403)return "Invalid key or missing permission";
    if(code==0)return "Transport failed or cancelled";
    return "HTTP "+std::to_string(code);
}
inline std::string Error(const Skinventory::HttpResponse& r){
    return r.Neutral()?"Request deferred":r.disposition==Skinventory::HttpDisposition::SetupFailure?"Local transport setup failed":Error(r.status_code);
}
inline auto Decode(const Skinventory::HttpResponse& r){
    if(r.Neutral())throw DeferredRequest{};
    if(r.status_code!=200)throw std::runtime_error(Error(r));
    return Untrusted::Parse(r.body,Untrusted::PublicApi);
}
}
