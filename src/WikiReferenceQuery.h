#pragma once
// Shared targeted query contract for the native Wiki seed pilot and runtime.
#include "WikiReferenceStore.h"
#include <string_view>
namespace AlterEgo::WikiReference {
inline constexpr unsigned SmwPageLimit=20;
inline bool SafeSmwPage(const std::string& title){
    // Reject query metacharacters rather than interpolate a user/source
    // expression. A candidate item name is not a qualified identity.
    return RefreshEngine::ValidExactText(title)&&title.find_first_of("[]{}|<>#*?") == std::string::npos&&
        title.find("::")==std::string::npos&&title.front()!='!'&&title.front()!='~'&&
        title.front()!='+'&&title.front()!='='&&title.front()!='-'&&title.front()!=' '&&title.back()!=' ';
}
inline std::string PercentEncode(std::string_view in){
    std::string out;
    constexpr char hex[]="0123456789ABCDEF";
    for(unsigned char c:in){
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~')
            out+=static_cast<char>(c);
        else {out+='%';out+=hex[c>>4];out+=hex[c&15];}
    }
    return out;
}
inline std::string SmwQuery(const Scope& s){
    using D=ReferenceDataset;
    using R=ScopeRole;
    if(!ValidScope(s)||!SafeSmwPage(s.page))return {};
    std::string property,fields;
    if(s.dataset==D::Vendors&&s.role==R::SoldItem){
        property="Sells item";
        fields="|?Sells item|?Sells item.Has game id=Item ID|?Has vendor|?Has vendor.Located in=Location|?Has vendor.Has availability=Vendor availability|?Has availability=Offer availability|?Has item quantity|?Has item cost|?Has vendor section|?Has requirement|?Is purchasable during collection|?Has daily purchase cap|?Has weekly purchase cap|?Has seasonal purchase cap|?Has character purchase cap|?Has total purchase cap";
    }else if(s.dataset==D::Containers&&s.role==R::Child){
        property="Contains item";
        fields="|?Contains item|?Contains item.Has game id=Item ID|?Has contained item quantity|?Has contained item chance|?Has contained item notes|?Has availability";
    }else if(s.dataset==D::Collections&&s.role==R::Group){
        property="Is part of collection";
        fields="|?Has context|?Has game id|?Is part of collection|?Is part of collection.Has game id=Collection ID|?Has skin|?Has skin.Has game id=Skin ID";
    }else return {};
    return "[["+property+"::"+s.page+"]]"+fields+"|limit="+std::to_string(SmwPageLimit)+"|offset="+std::to_string(s.offset);
}
inline constexpr const char* WalletClassRequest="action=query&format=json&formatversion=2&prop=revisions&rvprop=ids%7Ctimestamp%7Ccontent&rvslots=main&titles=Currency";
inline std::string SmwRequest(const Scope& s){
    const auto query=SmwQuery(s);
    return query.empty()?std::string{}:"action=ask&format=json&query="+PercentEncode(query);
}
}
