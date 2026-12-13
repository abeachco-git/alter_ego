#pragma once
#include "HttpClient.h"
#include "UntrustedInput.h"
#include <stdexcept>

namespace AlterEgo::AccountTransport {
struct DeferredRequest {};
// Only bounded application-owned descriptions cross the refresh UI boundary.
enum class StorageStage { Retrieval, Validation, Persistence, Publication };
inline std::string StorageFailure(StorageStage stage,const std::string& detail){
    if(stage==StorageStage::Persistence)return "Storage write failed; retry refresh";
    if(stage==StorageStage::Publication)return "Inventory publication failed; retry refresh";
    if(stage==StorageStage::Retrieval){
        if(detail=="Invalid key or missing permission"||detail=="Transport failed or cancelled"||
           detail=="Local transport setup failed"||detail=="Rate limited; retry later"||
           detail=="Character identity not verified")return detail;
        if(detail.size()==8&&detail.compare(0,5,"HTTP ")==0&&
           detail[5]>='0'&&detail[5]<='9'&&detail[6]>='0'&&detail[6]<='9'&&
           detail[7]>='0'&&detail[7]<='9')return detail;
        if(detail=="Duplicate JSON object key")return "Response decoding failed: duplicate JSON key";
        if(detail=="JSON payload exceeds size limit or is empty")return "Response decoding failed: empty or oversized response";
        return "Response retrieval or decoding failed";
    }
    if(detail=="Unidentified material balance")return "Validation failed: unidentified material row";
    if(detail=="Duplicate material ID")return "Validation failed: duplicate material ID";
    if(detail=="Invalid material item ID")return "Validation failed: invalid material item ID";
    if(detail=="Invalid material quantity")return "Validation failed: invalid material quantity";
    if(detail=="Invalid inventory array")return "Validation failed: invalid storage array";
    return "Validation failed: invalid or incomplete storage data";
}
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
