#include "WikiReferenceStore.h"
#include "UntrustedInput.h"
#include "WikiReferenceQuery.h"
#include <sstream>
#include <map>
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
// Costs/quantities may use ordinary English thousands separators or
// surrounding whitespace. Never apply this formatting rule to identities.
std::optional<int64_t> Amount(const Json& value,int64_t max=std::numeric_limits<int64_t>::max()){
    if(auto n=Number(value,max))return n;
    if(!value.is_string())return {};
    const auto raw=value.get<std::string>();
    const auto first=raw.find_first_not_of(" \t"),last=raw.find_last_not_of(" \t");
    if(first==std::string::npos)return {};
    const auto text=raw.substr(first,last-first+1);
    if(text.find(',')==std::string::npos)return Number(Json(text),max);
    if(text.size()>27)return {};
    std::string digits;size_t start=0;bool initial=true;
    while(start<text.size()){
        auto end=text.find(',',start);if(end==std::string::npos)end=text.size();
        const auto count=end-start;
        if(initial?(count<1||count>3):count!=3)return {};
        digits.append(text,start,count);initial=false;
        if(end==text.size())return Number(Json(digits),max);
        start=end+1;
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
constexpr Descriptor RestrictionFields[]={
    {"Has requirement","Has_requirement","_wpg"},{"Is purchasable during collection","Is_purchasable_during_collection","_wpg"},
    {"Has daily purchase cap","Has_daily_purchase_cap","_num"},{"Has weekly purchase cap","Has_weekly_purchase_cap","_num"},
    {"Has seasonal purchase cap","Has_seasonal_purchase_cap","_num"},{"Has character purchase cap","Has_character_purchase_cap","_num"},
    {"Has total purchase cap","Has_total_purchase_cap","_num"}};
// The captured vendor template establishes the field names and meaning.
// Accept observed numeric or integral-text cap representations, not guessed
// booleans, unit strings or unrelated property descriptors.
constexpr Descriptor TextRequirementFields[]={{"Has requirement","Has_requirement","_txt"}};
constexpr Descriptor TextCapFields[]={
    {"Has daily purchase cap","Has_daily_purchase_cap","_txt"},{"Has weekly purchase cap","Has_weekly_purchase_cap","_txt"},
    {"Has seasonal purchase cap","Has_seasonal_purchase_cap","_txt"},{"Has character purchase cap","Has_character_purchase_cap","_txt"},
    {"Has total purchase cap","Has_total_purchase_cap","_txt"}};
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
    std::optional<int64_t> NumValue(const char* name,int64_t max) const {const auto* v=Single(name);return v?Amount(*v,max):std::nullopt;}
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
        const auto amount=v?Amount(*v):std::nullopt;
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
// This is a bounded structured source condition, not a general wikitext renderer.
std::optional<std::string> ExplorableRequirement(const std::string& raw){
    const std::string prefix="the explorable mode of [[",separator="]] ",suffix=" times";
    if(raw.rfind(prefix,0)!=0||raw.size()<=prefix.size()+separator.size()+suffix.size()||
       raw.compare(raw.size()-suffix.size(),suffix.size(),suffix)!=0)return {};
    const auto end=raw.find(separator,prefix.size());
    if(end==std::string::npos||end+separator.size()>=raw.size()-suffix.size())return {};
    const auto page=raw.substr(prefix.size(),end-prefix.size());
    const auto count=Number(Json(raw.substr(end+separator.size(),raw.size()-suffix.size()-end-separator.size())),UINT32_MAX);
    if(!SafeSmwPage(page)||!count||!*count)return {};
    return "Complete "+page+" (explorable) "+std::to_string(*count)+" times";
}
bool StructuredCondition(const std::string& value){
    const std::string prefix="Complete ",separator=" (explorable) ",suffix=" times";
    if(value.rfind(prefix,0)!=0||value.size()<=prefix.size()+separator.size()+suffix.size()||
       value.compare(value.size()-suffix.size(),suffix.size(),suffix)!=0)return false;
    const auto end=value.rfind(separator);
    if(end==std::string::npos||end<prefix.size()||end+separator.size()>=value.size()-suffix.size())return false;
    const auto page=value.substr(prefix.size(),end-prefix.size());
    const auto number=value.substr(end+separator.size(),value.size()-suffix.size()-end-separator.size());
    const auto count=Number(Json(number),UINT32_MAX);
    return SafeSmwPage(page)&&count&&*count>0&&std::to_string(*count)==number;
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
        const auto vendorAvailability=f.TextValue("Vendor availability");
        Status(r,Field::VendorAvailability,vendorAvailability);
        if(!vendorAvailability&&HistoricalVendorPage(*vendor))Add(r,Field::VendorAvailability,std::string("Historical"));
        Status(r,Field::Availability,f.TextValue("Offer availability"));
        Add(r,Field::Section,f.TextValue("Has vendor section"));
        if(const auto* locations=f.Array("Location")){
            std::set<std::string> seen;
            for(const auto& v:*locations)if(auto l=Page(v);l&&seen.insert(*l).second)r.locations.push_back({*l,stamp,key});
        }
        Costs(r,f);
        // Reject unsupported page spellings at field level, not offer level.
        if(descriptors.count("Has requirement:text")){
            if(auto text=f.TextValue("Has requirement"))Add(r,Field::Condition,ExplorableRequirement(*text));
        }else if(auto page=f.PageValue("Has requirement");page&&SafeSmwPage(*page))Add(r,Field::RequirementPage,page);
        if(auto page=f.PageValue("Is purchasable during collection");page&&SafeSmwPage(*page))Add(r,Field::CollectionPage,page);
        constexpr std::pair<Field,const char*> caps[]={
            {Field::DailyCap,"Has daily purchase cap"},{Field::WeeklyCap,"Has weekly purchase cap"},
            {Field::SeasonalCap,"Has seasonal purchase cap"},{Field::CharacterCap,"Has character purchase cap"},
            {Field::TotalCap,"Has total purchase cap"}};
        for(const auto& [field,label]:caps)
            if(auto n=f.NumValue(label,UINT32_MAX);n&&*n>0)Add(r,field,std::to_string(*n));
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
        // achievement/skin mappings or requirement/reward semantics. Direct
        // Has skin page relationships are qualified separately below.
    }else return {};
    for(auto* i:{&r.subject,&r.object}){
        if(i->id)i->associationSource=key;
        if(i->candidateAt)i->candidateSource=key;
    }
    return r;
}
bool Stamp(int64_t value,int64_t max){return value>0&&value<=max;}
bool ValidId(const Identity& i,int64_t max){
    return i.type<E::Count&&Exact(i.page)&&Stamp(i.observed,max)&&
        i.association>=Association::Unresolved&&i.association<=Association::Ambiguous&&
        (i.association!=Association::Ambiguous||i.candidates.size()>1)&&
        (i.id?Exact(i.associationSource):i.associationSource.empty())&&
        (i.candidateAt?Stamp(i.candidateAt,max)&&Exact(i.candidateSource)&&!i.candidates.empty():i.candidates.empty()&&i.candidateSource.empty())&&
        i.candidates.size()<=512&&std::is_sorted(i.candidates.begin(),i.candidates.end())&&
        std::adjacent_find(i.candidates.begin(),i.candidates.end())==i.candidates.end()&&
        std::all_of(i.candidates.begin(),i.candidates.end(),[](auto id){return id>0;})&&
        (i.id?*i.id>0&&i.association==Association::Qualified&&(i.type==E::Item||i.type==E::Skin):i.association!=Association::Qualified);
}
bool ValidField(const Fact& f,int64_t max){
    if(f.field<Field::Quantity||f.field>Field::TotalCap||!Exact(f.value)||!Exact(f.sourceKey)||!Stamp(f.observed,max))return false;
    if(f.field==Field::Availability||f.field==Field::VendorAvailability)return f.value=="Current"||f.value=="Historical";
    if(f.field==Field::Selection)return f.value=="Choice";
    if(f.field==Field::Condition)return StructuredCondition(f.value);
    if(f.field==Field::RequirementPage||f.field==Field::CollectionPage)return SafeSmwPage(f.value);
    if(f.field>=Field::DailyCap&&f.field<=Field::TotalCap){
        const auto n=Number(Json(f.value),UINT32_MAX);return n&&*n>0&&std::to_string(*n)==f.value;
    }
    return true;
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
// Literal resource links in the captured Currency article are independent
// wallet-class evidence. Ignore prose links, file links, other storage classes
// and ambiguous aliases. The revision is provenance, not a retrieval clock.
bool ValidWalletResource(const WalletResource& f,int64_t max){
    return SafeSmwPage(f.reference)&&SafeSmwPage(f.canonical)&&
        f.reference.find(':')==std::string::npos&&f.canonical.find(':')==std::string::npos&&
        Stamp(f.observed,max)&&f.revision>0;
}
std::vector<WalletResource> ParseWalletResources(const std::string& body,int64_t observed){
    std::vector<WalletResource> out;
    if(observed<=0||body.size()>2*1024*1024)return out;
    try{
        const auto root=Untrusted::Parse(body,Untrusted::Wiki);
        if(!root.is_object()||root.contains("error")||root.contains("errors")||root.contains("continue")||!WarningsAllowed(root))return {};
        const auto& pages=root.at("query").at("pages");
        if(!pages.is_array()||pages.size()>32)return {};
        const Json* page=nullptr;
        for(const auto& p:pages)if(SameText(p,"title","Currency")){
            if(page)return {};
            page=&p;
        }
        if(!page||page->contains("missing")||Number(page->at("pageid"))!=11880||Number(page->at("ns"))!=0)return {};
        const auto& revisions=page->at("revisions");
        if(!revisions.is_array()||revisions.size()!=1)return {};
        const auto& rev=revisions.front();
        const auto revision=Number(rev.at("revid"));
        const auto text=rev.at("slots").at("main").at("content").get<std::string>();
        if(!revision||!*revision||text.size()>256*1024)return {};
        std::map<std::string,std::set<std::string>> aliases;
        const auto add=[&](const std::string& ref,const std::string& canonical){
            if(ValidWalletResource({ref,canonical,observed,*revision},observed))aliases[ref].insert(canonical);
        };
        std::istringstream lines(text);std::string line;
        bool inside=false,seen=false,ended=false;
        while(std::getline(lines,line)){
            while(!line.empty()&&(line.back()=='\r'||line.back()==' '||line.back()=='\t'))line.pop_back();
            if(line=="== Wallet currencies =="){if(seen)return {};inside=seen=true;continue;}
            if(line.rfind("== ",0)==0&&line.size()>4&&line.substr(line.size()-3)==" =="&&inside){inside=false;ended=true;}
            if(!inside||line.empty()||line.front()!='*')continue;
            // The actual source uses an em dash after the literal resource.
            const auto dash=line.find(" — ");if(dash==std::string::npos)continue;
            const auto prefix=line.substr(0,dash);
            std::string canonical,display;
            size_t start=0;
            bool ambiguous=false;
            while((start=prefix.find("[[",start))!=std::string::npos){
                const auto end=prefix.find("]]",start+2);if(end==std::string::npos){ambiguous=true;break;}
                auto target=prefix.substr(start+2,end-start-2);
                start=end+2;
                if(target.rfind("File:",0)==0)continue;
                if(!canonical.empty()){ambiguous=true;break;}
                const auto pipe=target.find('|');
                canonical=target.substr(0,pipe);display=pipe==std::string::npos?canonical:target.substr(pipe+1);
                // Explicit linked display alias or literal plural suffix, not
                // a general stemming/case-folding heuristic.
                if(start<prefix.size()&&prefix[start]=='s'&&
                    (start+1==prefix.size()||prefix[start+1]==' '))display+='s';
            }
            if(ambiguous)continue;
            if(canonical.empty()){
                constexpr std::string_view marker="{{item icon|";
                const auto a=prefix.find(marker);
                if(a==std::string::npos)continue;
                const auto b=prefix.find("}}",a+marker.size());
                if(b==std::string::npos)continue;
                canonical=prefix.substr(a+marker.size(),b-a-marker.size());display=canonical;
                if(canonical.find('|')!=std::string::npos)continue;
            }
            add(canonical,canonical);add(display,canonical);
            if(aliases.size()>512)return {};
        }
        if(!seen||!ended)return {};
        // Keep conflicting positive class/alias facts too; the resolver
        // suppresses ambiguous aliases instead of silently reusing old proof.
        for(const auto& [ref,names]:aliases)for(const auto& name:names)
            out.push_back({ref,name,observed,*revision});
        if(out.size()>2048)return {};
    }catch(const std::exception&){return {};}
    return out;
}
bool ValidScope(const Scope& s){
    const RefreshEngine::ReferenceScope identity{RefreshEngine::ReferenceSource::Wiki,s.dataset,
        RefreshEngine::ScopeKind::Relationship,{ScopeIdentity::Page(s.page)},s.role};
    return identity.Valid()&&s.offset<=UINT32_MAX&&
        ((s.dataset==D::Vendors&&s.role==F::SoldItem)||
         (s.dataset==D::Containers&&s.role==F::Child)||
         (s.dataset==D::Collections&&s.role==F::Group));
}
bool CoherentCompleteCosts(const Relationship& r){
    if(r.costsCompleteAt<=0||r.costsCompleteAt>r.observed||r.costs.empty())return false;
    const auto& source=r.costs.front().sourceKey;
    return Exact(source)&&std::all_of(r.costs.begin(),r.costs.end(),[&](const auto& c){
        return c.observed>=r.costsCompleteAt&&c.observed<=r.observed&&c.sourceKey==source;
    });
}
bool ValidRelationship(const Relationship& r,const Scope& s,int64_t max){
    if(!ValidScope(s)||!Exact(r.sourceKey)||!Stamp(r.observed,max)||!ValidId(r.subject,max)||!ValidId(r.object,max)||
        r.costsCompleteAt<0||r.costsCompleteAt>r.observed||r.facts.size()>14||r.costs.size()>512||r.locations.size()>512)return false;
    const bool kind=(s.dataset==D::Vendors&&r.kind==Kind::Vendor&&r.subject.type==E::Vendor&&r.object.type==E::Item&&r.object.page==s.page)||
        (s.dataset==D::Containers&&r.kind==Kind::Container&&r.subject.type==E::Item&&r.object.type==E::Item&&r.object.page==s.page)||
        (s.dataset==D::Collections&&r.kind==Kind::Collection&&r.subject.type==E::Collection&&r.subject.page==s.page&&
         (r.object.type==E::Item||r.object.type==E::Skin||r.object.type==E::WikiPage))||
        (s.dataset==D::Collections&&r.kind==Kind::SkinAssociation&&r.subject.type==E::Item&&r.object.type==E::Skin&&
         r.sourceKey==r.subject.page&&r.sourceContext==s.page);
    if(r.kind!=Kind::SkinAssociation&&!r.sourceContext.empty())return false;
    if(!kind||((!r.costs.empty()||r.costsCompleteAt||!r.locations.empty())&&r.kind!=Kind::Vendor)||
        (r.costsCompleteAt&&!CoherentCompleteCosts(r)))return false;
    std::set<Field> fields;
    for(const auto& f:r.facts){
        if(!ValidField(f,max)||!fields.insert(f.field).second)return false;
        const bool allowed=(r.kind==Kind::Vendor&&(f.field==Field::Quantity||f.field==Field::VendorAvailability||f.field==Field::Availability||f.field==Field::Section||f.field==Field::Condition||RestrictionField(f.field)))||
            (r.kind==Kind::Container&&(f.field==Field::Quantity||f.field==Field::Availability||f.field==Field::Selection||f.field==Field::Notes));
        if(!allowed)return false;
    }
    std::set<std::string> references;
    for(const auto& c:r.costs)if(!Exact(c.reference)||!Exact(c.sourceKey)||c.amount<0||!Stamp(c.observed,max)||
        !references.insert(c.reference).second||(c.mapped?(!ValidCostType(*c.mapped)||!Stamp(c.mappedAt,max)||!Exact(c.mappingSource)||
            (c.unitMultiplier!=1&&!ValidCostUnits(c.reference,*c.mapped,c.unitMultiplier))):
            c.mappedAt!=0||!c.mappingSource.empty()||c.unitMultiplier!=1))return false;
    std::set<std::string> pages;
    for(const auto& l:r.locations)if(!Exact(l.page)||!Exact(l.sourceKey)||!Stamp(l.observed,max)||!pages.insert(l.page).second)return false;
    return true;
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
        if(!requests||!requests->is_array()||requests->size()>64||!results||(!results->is_object()&&!(results->is_array()&&results->empty()))||results->size()>4096)return out;
        std::set<std::string> descriptors;
        if(scope.dataset==D::Vendors){
            descriptors=Descriptors(*requests,VendorFields);
            const auto restrictions=Descriptors(*requests,RestrictionFields);
            const auto textCaps=Descriptors(*requests,TextCapFields);
            if(Descriptors(*requests,TextRequirementFields).count("Has requirement")){
                descriptors.insert("Has requirement");descriptors.insert("Has requirement:text");
            }
            descriptors.insert(restrictions.begin(),restrictions.end());
            descriptors.insert(textCaps.begin(),textCaps.end());
        }
        else if(scope.dataset==D::Containers)descriptors=Descriptors(*requests,ContainerFields);
        else descriptors=Descriptors(*requests,CollectionFields);
        // A malformed neighboring row does not invalidate a valid anchored
        // relationship. Pagination/count errors prevent further traversal,
        // not retention of independently verified rows in the current page.
        for(const auto& [key,row]:results->items()){
            auto r=ParseRow(scope,key,row,descriptors,observed);
            if(r&&ValidRelationship(*r,scope,observed)){
                // Direct page-valued Has skin references are useful without
                // zipping the independent chained ID array. This is not
                // evidence of the method, condition or existence of an unlock.
                if(r->kind==Kind::Collection&&r->object.type==E::Item){
                    Fields fields(*Find(row,"printouts"),descriptors);
                    if(const auto* skins=fields.Array("Has skin")){
                        std::set<std::string> seen;
                        for(const auto& value:*skins)if(auto skin=Page(value);skin&&seen.insert(*skin).second){
                            Relationship link;link.kind=Kind::SkinAssociation;link.sourceKey=key;
                            link.sourceContext=scope.page;link.observed=observed;link.subject=r->object;
                            link.object=PageId(E::Skin,*skin,observed);
                            // One direct skin page and one chained ID can be retained
                            // as a candidate, not a numeric join until corroborated.
                            if(skins->size()==1){
                                auto candidate=fields.Id(E::Skin,*skin,"Skin ID",observed);
                                if(candidate.id){link.object.candidates={*candidate.id};link.object.candidateAt=observed;link.object.candidateSource=key;}
                            }
                            if(ValidRelationship(link,scope,observed))out.relationships.push_back(std::move(link));
                        }
                    }
                }
                out.relationships.push_back(std::move(*r));
            }else ++out.rejected;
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
        // A coherent empty targeted page is a valid observation, not proof
        // of absence. Nonempty unqualified rows remain invalid.
        const bool anchored=scope.dataset==D::Vendors?descriptors.count("Sells item")&&descriptors.count("Has vendor"):
            scope.dataset==D::Containers?descriptors.count("Contains item"):descriptors.count("Is part of collection");
        e.observedEmpty=results->empty()&&e.paginationComplete&&anchored;
        // No authoritative absence or complete coverage contract has been
        // qualified for these SMW queries, even without continuation.
        out.qualification=WikiAcquisition::Qualify(e);
    }catch(const nlohmann::json::exception&){out.relationships.clear();out.continuation.reset();}
     catch(const std::runtime_error&){out.relationships.clear();out.continuation.reset();}
    return out;
}
}
