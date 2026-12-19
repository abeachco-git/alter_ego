#pragma once
#include "ChatLink.h"
#include "SearchCore.h"

namespace AlterEgo::Search {
// A link-shaped query never falls back to a name or untyped numeric ID.
// Invalid/unsupported links remain active and match nothing.
struct CatalogLink {
    bool active=false;
    ChatLinkType type=static_cast<ChatLinkType>(0);
    uint32_t id=0;
    bool operator==(const CatalogLink& o)const{return active==o.active&&type==o.type&&id==o.id;}
    bool operator!=(const CatalogLink& o)const{return !(*this==o);}
    bool Matches(ChatLinkType expected,uint32_t candidate)const{
        return !active||(id&&type==expected&&id==candidate);
    }
};
inline CatalogLink ParseCatalogLink(const std::string& text,bool allowOutfit=false){
    CatalogLink out;
    if(text.find("[&")==std::string::npos)return out;
    out.active=true;
    const auto first=text.find_first_not_of(" \t\r\n");
    const auto last=text.find_last_not_of(" \t\r\n");
    if(first!=std::string::npos)
        ChatLink::DecodeCatalogIdentity(text.substr(first,last-first+1),out.type,out.id,allowOutfit);
    return out;
}
}
