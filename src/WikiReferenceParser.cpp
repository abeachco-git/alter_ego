#include "WikiReferenceStore.h"
#include "UntrustedInput.h"
#include <array>
#include <limits>
#include <set>

namespace AlterEgo::WikiReference {
namespace {
using Json=Untrusted::Json;
using F=RefreshEngine::ScopeRole;
using D=RefreshEngine::ReferenceDataset;
using E=EntityType;
bool Exact(const std::string& s){return RefreshEngine::ValidExactText(s);}
const Json* Find(const Json& j,const char* k){
    if(!j.is_object())return nullptr;
    const auto it=j.find(k);return it==j.end()?nullptr:&*it;
}
std::optional<std::string> Text(const Json& v){
    if(!v.is_string())return {};
    auto s=v.get<std::string>();return Exact(s)?std::optional<std::string>(std::move(s)):std::nullopt;
}
// Accept digit-only strings and integral numeric source representations.
// Never parse markup, units, signs or floating-point approximations as IDs.
std::optional<int64_t> Number(const Json& v,int64_t max=std::numeric_limits<int64_t>::max()){
    if(v.is_number_unsigned()){
        auto n=v.get<uint64_t>();if(n<=static_cast<uint64_t>(max))return static_cast<int64_t>(n);
    }else if(v.is_number_integer()){
        auto n=v.get<int64_t>();if(n>=0&&n<=max)return n;
    }else if(v.is_string()){
        auto s=v.get<std::string>();int64_t n=0;
        if(s.empty()||s.size()>20)return {};
        for(unsigned char c:s){if(c<'0'||c>'9'||n>(max-(c-'0'))/10)return {};n=n*10+c-'0';}
        return n;
    }
    return {};
}
bool SameText(const Json& row,const char* key,const char* value){
    const auto* v=Find(row,key);return v&&v->is_string()&&*v==value;
}
std::optional<std::string> Page(const Json& v){
    auto ns=Find(v,"namespace"),ex=Find(v,"exists"),name=Find(v,"fulltext");
    if(!ns||!ex||!name||Number(*ns)!=0||Number(*ex)!=1)return {};
    return Text(*name);
}
struct Descriptor{const char* label;const char* key;const char* type;const char* chain=nullptr;};
constexpr Descriptor VendorFields[]={
    {"Sells item","Sells_item","_wpg"},{"Item ID","Has_game_id","_num","Sells item.Has game id"},
    {"Has vendor","Has_vendor","_wpg"},{"Location","Located_in","_wpg","Has vendor.Located in"},
    {"Vendor availability","Has_availability","_txt","Has vendor.Has availability"},
    {"Offer availability","Has_availability","_txt"},{"Has item quantity","Has_item_quantity","_num"},
    {"Has item cost","Has_item_cost","_rec"},{"Has vendor section","Has_vendor_section","_txt"}};
constexpr Descriptor ContainerFields[]={
    {"Contains item","Contains_item","_wpg"},{"Item ID","Has_game_id","_num","Contains item.Has game id"},
    {"Has contained item quantity","Has_contained_item_quantity","_txt"},
    {"Has contained item chance","Has_contained_item_chance","_txt"},
    {"Has contained item notes","Has_contained_item_notes","_txt"},{"Has availability","Has_availability","_txt"}};
constexpr Descriptor CollectionFields[]={
    {"Has context","Has_context","_txt"},{"Has game id","Has_game_id","_num"},
    {"Is part of collection","Is_part_of_collection","_wpg"},
    {"Collection ID","Has_game_id","_num","Is part of collection.Has game id"},
    {"Has skin","Has_skin","_wpg"},{"Skin ID","Has_game_id","_num","Has skin.Has game id"}};
template<size_t N> std::set<std::string> Descriptors(const Json& print,const Descriptor (&fields)[N]){
    std::set<std::string> out;
    for(const auto& f:fields){
        size_t count=0;bool valid=false;
        for(const auto& d:print)if(SameText(d,"label",f.label)){
            ++count;const auto* mode=Find(d,"mode");
            valid=SameText(d,"key",f.key)&&SameText(d,"typeid",f.type)&&mode&&
                Number(*mode)==(f.chain?4:1)&&(!f.chain||SameText(d,"chain",f.chain));
        }
        if(count==1&&valid)out.insert(f.label);
    }
    return out;
}
class Fields {
    const Json& data_;const std::set<std::string>& qualified_;
public:
    Fields(const Json& data,const std::set<std::string>& q):data_(data),qualified_(q){}
    const Json* Array(const char* name) const {
        if(!qualified_.count(name))return nullptr;
        const auto* v=Find(data_,name);
        return v&&v->is_array()&&v->size()<=512?v:nullptr;
    }
    const Json* Single(const char* name) const {const auto* a=Array(name);return a&&a->size()==1?&a->front():nullptr;}
    std::optional<std::string> PageValue(const char* name) const {const auto* v=Single(name);return v?Page(*v):std::nullopt;}
    std::optional<std::string> TextValue(const char* name) const {const auto* v=Single(name);return v?Text(*v):std::nullopt;}
    std::optional<int64_t> NumValue(const char* name,int64_t max) const {const auto* v=Single(name);return v?Number(*v,max):std::nullopt;}
    Identity Id(E type,const std::string& page,const char* name,int64_t stamp) const {
        Identity out;out.type=type;out.page=page;out.observed=stamp;
        const auto* a=Array(name);if(!a||a->empty())return out;
        bool malformed=false;
        for(const auto& v:*a){
            auto n=Number(v,UINT32_MAX);
            if(!n||!*n){malformed=true;continue;}
            out.candidates.push_back(static_cast<uint32_t>(*n));
        }
        std::sort(out.candidates.begin(),out.candidates.end());
        out.candidates.erase(std::unique(out.candidates.begin(),out.candidates.end()),out.candidates.end());
        if(out.candidates.size()>1){out.association=Association::Ambiguous;out.candidateAt=stamp;}
        else if(!malformed&&out.candidates.size()==1){
            out.id=out.candidates.front();out.association=Association::Qualified;out.candidates.clear();
        }else if(!out.candidates.empty())out.candidateAt=stamp;
        return out;
    }
};
Identity PageId(E type,const std::string& page,int64_t stamp){
    Identity out;out.type=type;out.page=page;out.observed=stamp;return out;
}
void Add(Relationship& r,Field f,const std::optional<std::string>& v){
    if(v)r.facts.push_back({f,*v,r.observed,r.sourceKey});
}
void Status(Relationship& r,Field f,const std::optional<std::string>& v){
    if(v&&(*v=="Current"||*v=="Historical"))Add(r,f,v);
}
std::optional<std::string> Parent(const std::string& key,const char* marker){
    const std::string suffix=marker;
    const auto p=key.rfind(suffix);
    if(p==std::string::npos||!p||p+suffix.size()>=key.size())return {};
    for(size_t i=p+suffix.size();i<key.size();++i)if(key[i]<'0'||key[i]>'9')return {};
    return key.substr(0,p);
}
const Json* Nested(const Json& record,const char* label,const char* key){
    auto* d=Find(record,label);
    if(!d||!SameText(*d,"label",label)||!SameText(*d,"key",key)||!SameText(*d,"typeid","_txt"))return nullptr;
    const auto* a=Find(*d,"item");return a&&a->is_array()&&a->size()==1?&a->front():nullptr;
}
void Costs(Relationship& r,const Fields& f){
    const auto* a=f.Array("Has item cost");if(!a||a->empty())return;
    bool complete=true;
    std::map<std::string,std::vector<int64_t>> costs;
    for(const auto& c:*a){
        const auto* v=Nested(c,"Has item value","Has_item_value");
        const auto* k=Nested(c,"Has item currency","Has_item_currency");
        const auto amount=v?Number(*v):std::nullopt;
        const auto ref=k?Text(*k):std::nullopt;
        if(!amount||!ref){complete=false;continue;}
        costs[*ref].push_back(*amount);
    }
    for(const auto& [ref,values]:costs){
        // No evidence for repeated components of the same currency. Retain
        // other independently valid components; never silently sum or choose.
        if(values.size()!=1){complete=false;continue;}
        Cost c;c.reference=ref;c.amount=values.front();c.observed=r.observed;c.sourceKey=r.sourceKey;
        r.costs.push_back(std::move(c));
    }
    if(complete&&!r.costs.empty())r.costsCompleteAt=r.observed;
}
std::optional<Relationship> ParseRow(const Scope& scope,const std::string& key,const Json& row,
                                      const std::set<std::string>& descriptors,int64_t stamp){
    const auto title=Page(row);
    const auto* p=Find(row,"printouts");
    if(!title||*title!=key||!p||!p->is_object())return {};
    Fields f(*p,descriptors);
    Relationship r;r.sourceKey=key;r.observed=stamp;
    if(scope.dataset==D::Vendors){
        auto item=f.PageValue("Sells item"),vendor=f.PageValue("Has vendor");
        if(!item||!vendor||*item!=scope.page||!Parent(key,"#vendor"))return {};
        r.kind=Kind::Vendor;
        r.subject=PageId(E::Vendor,*vendor,stamp);r.object=f.Id(E::Item,*item,"Item ID",stamp);
        if(auto n=f.NumValue("Has item quantity",UINT32_MAX);n&&*n>0)Add(r,Field::Quantity,std::to_string(*n));
        Status(r,Field::VendorAvailability,f.TextValue("Vendor availability"));
        Status(r,Field::Availability,f.TextValue("Offer availability"));
        Add(r,Field::Section,f.TextValue("Has vendor section"));
        if(const auto* locations=f.Array("Location")){
            std::set<std::string> seen;
            for(const auto& v:*locations)if(auto l=Page(v);l&&seen.insert(*l).second)r.locations.push_back({*l,stamp,key});
        }
        Costs(r,f);
    }else if(scope.dataset==D::Containers){
        auto item=f.PageValue("Contains item"),parent=Parent(key,"#contains");
        if(!item||!parent||*item!=scope.page)return {};
        r.kind=Kind::Container;r.subject=PageId(E::Item,*parent,stamp);r.object=f.Id(E::Item,*item,"Item ID",stamp);
        if(auto n=f.NumValue("Has contained item quantity",UINT32_MAX);n&&*n>0)Add(r,Field::Quantity,std::to_string(*n));
        else if(auto quantity=f.TextValue("Has contained item quantity");quantity&&*quantity!="0")Add(r,Field::Quantity,quantity);
        // Only Choice has qualified targeted source evidence. Unknown or
        // other reported semantics are not normalized to a guarantee.
        if(auto s=f.TextValue("Has contained item chance");s&&*s=="Choice")Add(r,Field::Selection,s);
        Add(r,Field::Notes,f.TextValue("Has contained item notes"));
        Status(r,Field::Availability,f.TextValue("Has availability"));
    }else if(scope.dataset==D::Collections){
        const auto* groups=f.Array("Is part of collection");
        if(!groups)return {};
        bool matching=false;
        for(const auto& v:*groups)if(auto g=Page(v);g&&*g==scope.page)matching=true;
        if(!matching)return {};
        r.kind=Kind::Collection;r.subject=PageId(E::Collection,scope.page,stamp);
        const auto context=f.TextValue("Has context");
        if(context&&*context=="Skin")r.object=f.Id(E::Skin,key,"Has game id",stamp);
        else if(context&&*context=="Item")r.object=f.Id(E::Item,key,"Has game id",stamp);
        else r.object=PageId(E::WikiPage,key,stamp);
        // Collection ID and chained skin arrays do not establish paired
        // achievement/skin mappings or requirement/reward semantics.
    }else return {};
    for(auto* i:{&r.subject,&r.object}){
        if(i->id)i->associationSource=key;
        if(i->candidateAt)i->candidateSource=key;
    }
    return r;
}
bool WarningsAllowed(const Json& root){
    const auto* w=Find(root,"warnings");if(!w)return true;
    if(!w->is_object())return false;
    if(w->empty())return true;
    const auto* m=Find(*w,"main");
    return w->size()==1&&m&&m->is_object()&&m->size()==1&&
        SameText(*m,"*","Unrecognized parameter: utm_source.");
}
}
bool ValidScope(const Scope& s){
    const RefreshEngine::ReferenceScope identity{RefreshEngine::ReferenceSource::Wiki,s.dataset,
        RefreshEngine::ScopeKind::Relationship,{ScopeIdentity::Page(s.page)},s.role};
    return identity.Valid()&&s.offset<=UINT32_MAX&&
        ((s.dataset==D::Vendors&&s.role==F::SoldItem)||
         (s.dataset==D::Containers&&s.role==F::Child)||
         (s.dataset==D::Collections&&s.role==F::Group));
}
Observation ParseSmw(const std::string& body,const Scope& scope,int64_t observed){
    Observation out;out.scope=scope;
    if(!ValidScope(scope)||observed<=0)return out;
    WikiAcquisition::SourceEvidence e;e.attempted=true;e.transportComplete=true;
    try{
        const auto root=Untrusted::Parse(body,Untrusted::Wiki);
        if(!root.is_object()||root.contains("error")||root.contains("errors")||!WarningsAllowed(root))return out;
        auto query=Find(root,"query");if(!query)return out;
        auto requests=Find(*query,"printrequests"),results=Find(*query,"results"),meta=Find(*query,"meta");
        if(!requests||!requests->is_array()||requests->size()>64||!results||!results->is_object()||results->size()>4096)return out;
        std::set<std::string> descriptors;
        if(scope.dataset==D::Vendors)descriptors=Descriptors(*requests,VendorFields);
        else if(scope.dataset==D::Containers)descriptors=Descriptors(*requests,ContainerFields);
        else descriptors=Descriptors(*requests,CollectionFields);
        // A malformed neighboring row does not invalidate a valid anchored
        // relationship. Pagination/count errors prevent further traversal,
        // not retention of independently verified rows in the current page.
        for(const auto& [key,row]:results->items()){
            auto r=ParseRow(scope,key,row,descriptors,observed);
            if(r&&ValidRelationship(*r,scope,observed))out.relationships.push_back(std::move(*r));
            else ++out.rejected;
        }
        const auto* count=meta?Find(*meta,"count"):nullptr;
        const auto* offset=meta?Find(*meta,"offset"):nullptr;
        bool page=count&&offset&&Number(*count)==static_cast<int64_t>(results->size())&&
            Number(*offset)==static_cast<int64_t>(scope.offset);
        if(const auto* n=Find(root,"query-continue-offset");page&&n){
            auto next=Number(*n,UINT32_MAX);
            if(next&&static_cast<uint64_t>(*next)>scope.offset&&*next>=static_cast<int64_t>(scope.offset+results->size()))out.continuation=static_cast<uint64_t>(*next);
        }
        e.envelope=e.bounded=e.scope=e.consistent=e.noErrors=e.warningsQualified=true;
        e.paginationComplete=page&&!root.contains("query-continue-offset");
        e.hasQualifiedFacts=!out.relationships.empty();
        // No authoritative absence or complete coverage contract has been
        // qualified for these SMW queries, even without continuation.
        out.qualification=WikiAcquisition::Qualify(e);
    }catch(const nlohmann::json::exception&){out.relationships.clear();out.continuation.reset();}
     catch(const std::runtime_error&){out.relationships.clear();out.continuation.reset();}
    return out;
}
}
