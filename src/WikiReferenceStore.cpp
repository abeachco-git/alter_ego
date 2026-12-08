#include "WikiReferenceStore.h"
#include "WikiDatabase.h"
#include "PublicDatabaseIdentity.h"
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
namespace AlterEgo::WikiReference {
namespace {
using E=EntityType;using D=ReferenceDataset;using F=ScopeRole;
template<class T> int64_t N(T v){return static_cast<int64_t>(v);}
bool Exact(const std::string& s){return RefreshEngine::ValidExactText(s);}
constexpr const char* TokenProofPrefix="qualified-vendor-cost-token:";
bool TokenProof(const std::string& source){return source.rfind(TokenProofPrefix,0)==0;}
struct TokenAssociation {ScopeIdentity identity;int64_t observed=0;std::string proof;int64_t multiplier=1;};
std::optional<TokenAssociation> ReadTokenAssociation(Database::Connection& db,const std::string& ref,bool amountSchema){
    auto q=db.Prepare(amountSchema?
        "SELECT mapped_type,mapped_id,mapped_at,mapping_source,unit_multiplier FROM wiki_relationship_cost WHERE reference=? AND mapped_id IS NOT NULL":
        "SELECT mapped_type,mapped_id,mapped_at,mapping_source,1 FROM wiki_relationship_cost WHERE reference=? AND mapped_id IS NOT NULL");
    q.Bind(1,ref);
    std::optional<ScopeIdentity> common;int64_t commonMultiplier=1;std::optional<TokenAssociation> result;
    while(q.Step()){
        auto i=ScopeIdentity::Numeric(static_cast<E>(q.Integer(0)),static_cast<uint32_t>(q.Integer(1)));
        const auto multiplier=q.Integer(4);
        if(!ValidCostUnits(ref,i,multiplier)||(common&&(i.type!=common->type||i.id!=common->id||multiplier!=commonMultiplier)))return {};
        common=i;commonMultiplier=multiplier;
        const auto source=q.Text(3);const auto stamp=q.Integer(2);
        if(TokenProof(source)&&stamp>0&&(!result||stamp>result->observed))result=TokenAssociation{i,stamp,source,multiplier};
    }
    return result;
}
// Contract-wide evidence remains usable only while stored typed associations
// for the exact token agree. Independently qualified offer evidence survives.
bool ConflictingCostIdentity(Database::Connection& db,const std::string& ref,const ScopeIdentity& i,int64_t multiplier,bool amountSchema){
    auto q=db.Prepare(amountSchema?
        "SELECT 1 FROM wiki_relationship_cost WHERE reference=? AND mapped_id IS NOT NULL AND (mapped_type<>? OR mapped_id<>? OR unit_multiplier<>?) LIMIT 1":
        "SELECT 1 FROM wiki_relationship_cost WHERE reference=? AND mapped_id IS NOT NULL AND (mapped_type<>? OR mapped_id<>? OR 1<>?) LIMIT 1");
    q.Bind(1,ref);q.Bind(2,N(i.type));q.Bind(3,i.id);q.Bind(4,multiplier);
    return q.Step();
}
size_t WriteTokenAssociation(Database::Connection& db,const std::string& ref,const TokenAssociation& a){
    if(!HasAmountSchema(db)||!Exact(ref)||!ValidCostUnits(ref,a.identity,a.multiplier)||a.observed<=0||!Exact(a.proof)||!TokenProof(a.proof)||
        ConflictingCostIdentity(db,ref,a.identity,a.multiplier,true))return 0;
    // A newer global proof must not discard independent offer-specific proof.
    auto q=db.Prepare("UPDATE wiki_relationship_cost SET mapped_type=?,mapped_id=?,mapped_at=?,mapping_source=?,unit_multiplier=?8 WHERE reference=?5 AND (mapped_id IS NULL OR (mapped_at<?6 AND substr(mapping_source,1,length(?7))=?7))");
    q.Bind(1,N(a.identity.type));q.Bind(2,a.identity.id);q.Bind(3,a.observed);q.Bind(4,a.proof);
    q.Bind(5,ref);q.Bind(6,a.observed);q.Bind(7,std::string(TokenProofPrefix));q.Bind(8,a.multiplier);q.Execute();
    return static_cast<size_t>(db.Scalar("SELECT changes()"));
}
void ReuseCostAssociation(Database::Connection& db,Cost& c,int64_t max,bool amountSchema,
        std::map<std::string,std::optional<TokenAssociation>>& proofs){
    if(c.mapped)return;
    auto [it,inserted]=proofs.try_emplace(c.reference);
    if(inserted)it->second=ReadTokenAssociation(db,c.reference,amountSchema);
    if(const auto& proof=it->second;proof&&proof->observed<=max){
        c.mapped=proof->identity;c.mappedAt=proof->observed;c.mappingSource=proof->proof;c.unitMultiplier=proof->multiplier;
    }
}
void BindOptional(Database::Statement& q,int i,const std::optional<uint32_t>& v){if(v)q.Bind(i,*v);else q.BindNull(i);}
bool HasSchema(Database::Connection& db){return db.Scalar("SELECT count(*) FROM sqlite_schema WHERE type='table' AND name='wiki_relationship'")!=0;}
void ScopeBind(Database::Statement& q,const Scope& s){q.Bind(1,N(s.dataset));q.Bind(2,N(s.role));q.Bind(3,s.page);}
constexpr const char* AgeUpsert="INSERT INTO wiki_relationship_age VALUES(?,?,?, ?,0,?) ON CONFLICT(dataset,role,page) DO UPDATE SET qualified=max(qualified,excluded.qualified),attempt=max(attempt,excluded.attempt) WHERE excluded.qualified>wiki_relationship_age.qualified OR excluded.attempt>wiki_relationship_age.attempt";
void SetAge(Database::Statement& q,const Scope& s,int64_t fact,int64_t attempt){
    ScopeBind(q,s);q.Bind(4,fact);q.Bind(5,attempt);q.Execute();q.Reset();
}
void SetAge(Database::Connection& db,const Scope& s,int64_t fact,int64_t attempt){
    auto q=db.Prepare(AgeUpsert);
    SetAge(q,s,fact,attempt);
}
// Reuse the canonical typed row decoder and its prepared queries for a
// complete local result set. No repeated statement compilation per offer.
struct RelationshipReader {
    bool amountSchema,resourceSchema;
    Database::Statement q,a,f,c,l;
    explicit RelationshipReader(Database::Connection& db)
        :amountSchema(HasAmountSchema(db)),resourceSchema(HasResourceSchema(db)),
         q(db.Prepare("SELECT kind,source_key,subject_type,subject_page,subject_id,subject_association,subject_at,subject_source,object_type,object_page,object_id,object_association,object_at,object_source,observed,costs_complete_at,source_context FROM wiki_relationship WHERE id=?")),
         a(db.Prepare("SELECT side,candidate,observed,source_key FROM wiki_relationship_candidate WHERE relationship=? ORDER BY side,candidate")),
         f(db.Prepare(resourceSchema?
             "SELECT field,value,observed,source_key FROM wiki_relationship_fact WHERE relationship=?1 UNION ALL SELECT field,value,observed,source_key FROM wiki_relationship_restriction WHERE relationship=?1 ORDER BY field":
             "SELECT field,value,observed,source_key FROM wiki_relationship_fact WHERE relationship=? ORDER BY field")),
         c(db.Prepare(amountSchema?
             "SELECT reference,amount,observed,mapped_type,mapped_id,mapped_at,source_key,mapping_source,unit_multiplier FROM wiki_relationship_cost WHERE relationship=? ORDER BY reference":
             "SELECT reference,amount,observed,mapped_type,mapped_id,mapped_at,source_key,mapping_source,1 FROM wiki_relationship_cost WHERE relationship=? ORDER BY reference")),
         l(db.Prepare("SELECT page,observed,source_key FROM wiki_relationship_location WHERE relationship=? ORDER BY page")){}
    std::optional<Relationship> Read(int64_t id,bool* repaired=nullptr){
    if(repaired)*repaired=false;
    q.Bind(1,id);if(!q.Step()){q.Reset();return {};}
    Relationship r;r.rowId=id;r.kind=static_cast<Kind>(q.Integer(0));r.sourceKey=q.Text(1);
    const auto read=[&](int n){
        Identity i;i.type=static_cast<E>(q.Integer(n));i.page=q.Text(n+1);
        if(!q.IsNull(n+2))i.id=static_cast<uint32_t>(q.Integer(n+2));
        i.association=static_cast<Association>(q.Integer(n+3));i.observed=q.Integer(n+4);i.associationSource=q.Text(n+5);return i;
    };
    r.subject=read(2);r.object=read(8);r.observed=q.Integer(14);r.costsCompleteAt=q.Integer(15);r.sourceContext=q.Text(16);
    a.Bind(1,id);while(a.Step()){
        auto& i=a.Integer(0)==0?r.subject:r.object;
        if(i.candidateAt&&(i.candidateAt!=a.Integer(2)||i.candidateSource!=a.Text(3)))
            throw std::runtime_error("Inconsistent stored Wiki candidate evidence");
        i.candidates.push_back(static_cast<uint32_t>(a.Integer(1)));i.candidateAt=a.Integer(2);i.candidateSource=a.Text(3);
    }
    f.Bind(1,id);while(f.Step())r.facts.push_back({static_cast<Field>(f.Integer(0)),f.Text(1),f.Integer(2),f.Text(3)});
    c.Bind(1,id);while(c.Step()){
        Cost v;v.reference=c.Text(0);v.amount=c.Integer(1);v.observed=c.Integer(2);
        if(!c.IsNull(3))v.mapped=ScopeIdentity::Numeric(static_cast<E>(c.Integer(3)),static_cast<uint32_t>(c.Integer(4)));
        v.mappedAt=c.Integer(5);v.sourceKey=c.Text(6);v.mappingSource=c.Text(7);v.unitMultiplier=c.Integer(8);r.costs.push_back(std::move(v));
    }
    l.Bind(1,id);while(l.Step())r.locations.push_back({l.Text(0),l.Integer(1),l.Text(2)});
    q.Reset();a.Reset();f.Reset();c.Reset();l.Reset();
    // A staged or legacy row may contain valid component facts but an
    // unsupported completeness marker. Never expose that marker as proof.
    if(r.costsCompleteAt&&!CoherentCompleteCosts(r)){
        r.costsCompleteAt=0;
        if(repaired)*repaired=true;
    }
    return r;
    }

};
std::optional<Relationship> ReadOne(Database::Connection& db,int64_t id){
    return RelationshipReader(db).Read(id);
}
const Fact* Get(const Relationship& r,Field f){
    for(const auto& v:r.facts)if(v.field==f)return &v;
    return nullptr;
}
// The source subobject ordinal is not a durable identity. Equivalent facts
// can move between ordinals. A partial observation cannot establish a new
// alternative among multiple compatible existing offers.
bool SamePair(const Relationship& old,const Relationship& now){
    if(old.kind!=now.kind||old.sourceContext!=now.sourceContext||old.subject.page!=now.subject.page||old.object.page!=now.object.page||
        old.subject.type!=now.subject.type||(old.object.type!=now.object.type&&old.object.type!=E::WikiPage&&now.object.type!=E::WikiPage))return false;
    return true;
}
bool Compatible(const Relationship& old,const Relationship& now){
    if(!SamePair(old,now))return false;
    for(auto field:{Field::Quantity,Field::Section,Field::Selection,Field::Condition}){
        auto a=Get(old,field),b=Get(now,field);
        if(a&&b&&a->value!=b->value)return false;
    }
    for(const auto& f:old.facts)if(RestrictionField(f.field)){
        const auto* other=Get(now,f.field);
        if(other&&other->value!=f.value)return false;
    }
    for(const auto& a:old.costs)for(const auto& b:now.costs)
        if(a.reference==b.reference&&a.amount!=b.amount)return false;
    if(old.costsCompleteAt&&now.costsCompleteAt){
        if(old.costs.size()!=now.costs.size())return false;
        for(const auto& a:old.costs)if(std::none_of(now.costs.begin(),now.costs.end(),[&](const auto& b){return a.reference==b.reference;}))return false;
    }
    return true;
}
bool ExactOffer(const Relationship& a,const Relationship& b){
    // Partial equality across different ordinals is not semantic identity.
    // Full, semantically identical cost lists can survive ordinal changes.
    if(a.kind==Kind::Vendor&&(!CoherentCompleteCosts(a)||!CoherentCompleteCosts(b))&&a.sourceKey!=b.sourceKey)return false;
    const auto ordinary=[](const auto& facts){return std::count_if(facts.begin(),facts.end(),[](const auto& f){return !RestrictionField(f.field);});};
    if(!Compatible(a,b)||ordinary(a.facts)!=ordinary(b.facts)||a.costs.size()!=b.costs.size()||
        a.locations.size()!=b.locations.size()||bool(a.costsCompleteAt)!=bool(b.costsCompleteAt))return false;
    // Missing restrictions are unknown, not evidence that two different
    // source offers have equal requirements. Match partial restriction
    // observations only with the same source key and compatible economics.
    for(const auto& f:a.facts){
        auto other=Get(b,f.field);
        if((!RestrictionField(f.field)||a.sourceKey!=b.sourceKey)&&(!other||other->value!=f.value))return false;
    }
    if(a.sourceKey!=b.sourceKey)for(const auto& f:b.facts)
        if(RestrictionField(f.field)&&!Get(a,f.field))return false;
    for(const auto& c:a.costs)if(std::none_of(b.costs.begin(),b.costs.end(),[&](const auto& v){return v.reference==c.reference&&v.amount==c.amount;}))return false;
    for(const auto& l:a.locations)if(std::none_of(b.locations.begin(),b.locations.end(),[&](const auto& v){return v.page==l.page;}))return false;
    return true;
}
// A singleton with a matching ordinal can update its qualified fields,
// but an ordinal alone never joins disjoint or newly introduced partial
// cost components. Multiple competing rows require exact evidence.
bool CanUpdateVendor(const Relationship& old,const Relationship& now){
    if(!SamePair(old,now)||old.sourceKey!=now.sourceKey)return false;
    for(auto field:{Field::Quantity,Field::Section,Field::Condition}){
        const auto* a=Get(old,field);const auto* b=Get(now,field);
        if(a&&b&&a->value!=b->value)return false;
    }
    if(old.costs.empty()||now.costs.empty())return true;
    const auto known=[&](const Cost& c){
        return std::any_of(old.costs.begin(),old.costs.end(),[&](const auto& a){return a.reference==c.reference;});
    };
    if(CoherentCompleteCosts(now))
        return std::any_of(now.costs.begin(),now.costs.end(),known);
    return std::all_of(now.costs.begin(),now.costs.end(),known);
}
void MergeIdentity(Identity& old,const Identity& incoming,Qualification q){
    if(old.type==E::WikiPage&&incoming.type!=E::WikiPage)old.type=incoming.type;
    if(old.type!=incoming.type)return;
    if(incoming.id&&old.id&&incoming.id!=old.id){
        // Even equal-age conflicting exact observations veto the typed join.
        // Never fall through and replace the retained mapping with a dispute.
        if(incoming.observed>=old.observed&&incoming.observed>=old.candidateAt){
            if(incoming.observed>old.candidateAt)old.candidates.clear();
            old.candidates.push_back(*old.id);old.candidates.push_back(*incoming.id);
            std::sort(old.candidates.begin(),old.candidates.end());
            old.candidates.erase(std::unique(old.candidates.begin(),old.candidates.end()),old.candidates.end());
            if(old.candidates.size()>512)old.candidates.resize(512);
            if(incoming.observed>old.candidateAt||old.candidateSource.empty())old.candidateSource=incoming.associationSource;
            old.candidateAt=incoming.observed;
        }
    }else if(WikiAcquisition::ApplyAssociation(q,incoming.observed,old.id?old.observed:0,incoming.association)){
        const auto candidates=old.candidates;const auto age=old.candidateAt;const auto source=old.candidateSource;
        old=incoming;
        if(age>=incoming.observed){old.candidates=candidates;old.candidateAt=age;old.candidateSource=source;}
    }
    if(incoming.candidateAt>0&&incoming.candidateAt>=old.candidateAt&&incoming.candidateAt>=old.observed){
        // An unresolved singleton agreeing with a retained ID is not a
        // qualified resolution of an earlier contradiction. Preserve the
        // contradictory evidence and its original age/source until qualified
        // association evidence (or a newer actual contradiction) supersedes it.
        if(EndpointContradicted(old)&&std::all_of(incoming.candidates.begin(),incoming.candidates.end(),
                [&](auto candidate){return candidate==*old.id;}))return;
        if(incoming.candidateAt>old.candidateAt){
            old.candidates=incoming.candidates;old.candidateAt=incoming.candidateAt;old.candidateSource=incoming.candidateSource;
        }else{
            old.candidates.insert(old.candidates.end(),incoming.candidates.begin(),incoming.candidates.end());
            std::sort(old.candidates.begin(),old.candidates.end());
            old.candidates.erase(std::unique(old.candidates.begin(),old.candidates.end()),old.candidates.end());
            if(old.candidates.size()>512)old.candidates.resize(512);
        }
        if(!old.id){old.association=incoming.association;old.observed=incoming.observed;}
    }
}
// Compare all durable identity fields, including unresolved candidate ages.
auto IdentityFields(const Identity& v){
    return std::tie(v.type,v.page,v.id,v.association,v.observed,v.candidates,
        v.candidateAt,v.associationSource,v.candidateSource);
}
bool MergeFields(Relationship& old,const Relationship& incoming,Qualification q){
    const Identity subject=old.subject,object=old.object;
    const auto completeness=old.costsCompleteAt;
    MergeIdentity(old.subject,incoming.subject,q);MergeIdentity(old.object,incoming.object,q);
    bool changed=IdentityFields(subject)!=IdentityFields(old.subject)||
        IdentityFields(object)!=IdentityFields(old.object);
    for(const auto& f:incoming.facts){
        auto i=std::find_if(old.facts.begin(),old.facts.end(),[&](const auto& x){return x.field==f.field;});
        if(i==old.facts.end()){old.facts.push_back(f);changed=true;}
        else if(WikiAcquisition::ApplyFact(q,f.observed,i->observed,true)){*i=f;changed=true;}
    }
    // A complete cost list is a qualified field, not complete query coverage.
    // Only replace its membership if newer than every retained price.
    const bool replace=CoherentCompleteCosts(incoming)&&incoming.costsCompleteAt>old.costsCompleteAt&&
        std::all_of(old.costs.begin(),old.costs.end(),[&](const auto& c){return incoming.costsCompleteAt>c.observed;});
    const bool initiallyEmpty=old.costs.empty();
    bool costChanged=false;
    if(replace){
        const auto priorSize=old.costs.size();
        old.costs.erase(std::remove_if(old.costs.begin(),old.costs.end(),[&](const auto& c){
            return std::none_of(incoming.costs.begin(),incoming.costs.end(),[&](const auto& v){return v.reference==c.reference;});
        }),old.costs.end());
        costChanged=priorSize!=old.costs.size();changed|=costChanged;
    }
    for(const auto& c:incoming.costs){
        auto i=std::find_if(old.costs.begin(),old.costs.end(),[&](const auto& x){return x.reference==c.reference;});
        if(i==old.costs.end()){
            // Defensive: no reconciliation path may manufacture a union
            // of cost components from different incomplete observations.
            if(!replace&&!initiallyEmpty)continue;
            old.costs.push_back(c);costChanged=true;changed=true;
        }
        else {
            if(WikiAcquisition::ApplyFact(q,c.observed,i->observed,true)){
                costChanged|=i->amount!=c.amount;
                i->amount=c.amount;i->observed=c.observed;i->sourceKey=c.sourceKey;changed=true;
            }
            // Direct reviewed proof can supersede a local corroboration.
            // Local inference must not replace independently qualified proof.
            const bool replacesLocal=i->mapped&&LocalVendorProof(i->mappingSource)&&
                !LocalVendorProof(c.mappingSource)&&!TokenProof(c.mappingSource);
            if(c.mapped&&WikiAcquisition::ApplyAssociation(q,c.mappedAt,i->mappedAt,Association::Qualified)&&
                (!i->mapped||(i->mapped->type==c.mapped->type&&i->mapped->id==c.mapped->id&&
                    (i->unitMultiplier==c.unitMultiplier||!ValidCostUnits(i->reference,*i->mapped,i->unitMultiplier)))||replacesLocal)&&
                (!i->mapped||!TokenProof(c.mappingSource)||TokenProof(i->mappingSource))&&
                (!i->mapped||!LocalVendorProof(c.mappingSource)||LocalVendorProof(i->mappingSource))){
                i->mapped=c.mapped;i->mappedAt=c.mappedAt;i->mappingSource=c.mappingSource;i->unitMultiplier=c.unitMultiplier;changed=true;
            }
        }
    }
    if(replace)old.costsCompleteAt=incoming.costsCompleteAt;
    else if(costChanged)old.costsCompleteAt=0;
    for(const auto& l:incoming.locations){
        auto i=std::find_if(old.locations.begin(),old.locations.end(),[&](const auto& x){return x.page==l.page;});
        if(i==old.locations.end()){old.locations.push_back(l);changed=true;}
        else if(WikiAcquisition::ApplyFact(q,l.observed,i->observed,true)){*i=l;changed=true;}
    }
    if(incoming.observed>old.observed){old.sourceKey=incoming.sourceKey;old.observed=incoming.observed;changed=true;}
    if(old.costsCompleteAt&&!CoherentCompleteCosts(old))old.costsCompleteAt=0;
    return changed||old.costsCompleteAt!=completeness;
}
void BindIdentity(Database::Statement& q,int n,const Identity& i){
    q.Bind(n,N(i.type));q.Bind(n+1,i.page);BindOptional(q,n+2,i.id);
    q.Bind(n+3,N(i.association));q.Bind(n+4,i.observed);q.Bind(n+5,i.associationSource);
}
// Statements are scoped to one merge transaction, not a persistent connection cache.
struct RelationshipWriter {
    Database::Connection& db;
    Database::Statement q,clear,candidate,f,c,existing,erase,l;
    explicit RelationshipWriter(Database::Connection& connection):db(connection),
        q(db.Prepare("INSERT INTO wiki_relationship(id,kind,source_key,subject_type,subject_page,subject_id,subject_association,subject_at,subject_source,object_type,object_page,object_id,object_association,object_at,object_source,observed,costs_complete_at,source_context) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?) ON CONFLICT(id) DO UPDATE SET source_key=excluded.source_key,subject_type=excluded.subject_type,subject_id=excluded.subject_id,subject_association=excluded.subject_association,subject_at=excluded.subject_at,subject_source=excluded.subject_source,object_type=excluded.object_type,object_id=excluded.object_id,object_association=excluded.object_association,object_at=excluded.object_at,object_source=excluded.object_source,observed=excluded.observed,costs_complete_at=excluded.costs_complete_at,source_context=excluded.source_context")),
        clear(db.Prepare("DELETE FROM wiki_relationship_candidate WHERE relationship=?")),
        candidate(db.Prepare("INSERT INTO wiki_relationship_candidate VALUES(?,?,?,?,?)")),
        f(db.Prepare("INSERT INTO wiki_relationship_fact VALUES(?,?,?,?,?) ON CONFLICT(relationship,field) DO UPDATE SET value=excluded.value,observed=excluded.observed,source_key=excluded.source_key WHERE excluded.observed>wiki_relationship_fact.observed")),
        c(db.Prepare("INSERT INTO wiki_relationship_cost(relationship,reference,amount,observed,mapped_type,mapped_id,mapped_at,source_key,mapping_source,unit_multiplier) VALUES(?,?,?,?,?,?,?,?,?,?) ON CONFLICT(relationship,reference) DO UPDATE SET amount=excluded.amount,observed=excluded.observed,mapped_type=excluded.mapped_type,mapped_id=excluded.mapped_id,mapped_at=excluded.mapped_at,source_key=excluded.source_key,mapping_source=excluded.mapping_source,unit_multiplier=excluded.unit_multiplier")),
        existing(db.Prepare("SELECT reference FROM wiki_relationship_cost WHERE relationship=?")),
        erase(db.Prepare("DELETE FROM wiki_relationship_cost WHERE relationship=? AND reference=?")),
        l(db.Prepare("INSERT INTO wiki_relationship_location VALUES(?,?,?,?) ON CONFLICT(relationship,page) DO UPDATE SET observed=excluded.observed,source_key=excluded.source_key WHERE excluded.observed>wiki_relationship_location.observed")){}
    int64_t Save(const Relationship& r){
        if(r.rowId)q.Bind(1,r.rowId);else q.BindNull(1);
        q.Bind(2,N(r.kind));q.Bind(3,r.sourceKey);BindIdentity(q,4,r.subject);BindIdentity(q,10,r.object);
        q.Bind(16,r.observed);q.Bind(17,r.costsCompleteAt);q.Bind(18,r.sourceContext);q.Execute();q.Reset();
        const auto id=r.rowId?r.rowId:db.Scalar("SELECT last_insert_rowid()");
        clear.Bind(1,id);clear.Execute();clear.Reset();
        for(int side=0;side<2;++side){
            const auto& identity=side==0?r.subject:r.object;
            for(auto v:identity.candidates){candidate.Bind(1,id);candidate.Bind(2,side);candidate.Bind(3,v);
                candidate.Bind(4,identity.candidateAt);candidate.Bind(5,identity.candidateSource);candidate.Execute();candidate.Reset();}
        }
        const auto writeFact=[&](Database::Statement& stmt,const Fact& v){
            stmt.Bind(1,id);stmt.Bind(2,N(v.field));stmt.Bind(3,v.value);stmt.Bind(4,v.observed);stmt.Bind(5,v.sourceKey);stmt.Execute();stmt.Reset();
        };
        for(const auto& v:r.facts)if(!RestrictionField(v.field))writeFact(f,v);
        if(std::any_of(r.facts.begin(),r.facts.end(),[](const auto& v){return RestrictionField(v.field);})){
            auto restrictions=db.Prepare("INSERT INTO wiki_relationship_restriction VALUES(?,?,?,?,?) ON CONFLICT(relationship,field) DO UPDATE SET value=excluded.value,observed=excluded.observed,source_key=excluded.source_key WHERE excluded.observed>wiki_relationship_restriction.observed");
            for(const auto& v:r.facts)if(RestrictionField(v.field))writeFact(restrictions,v);
        }
        for(const auto& v:r.costs){
            c.Bind(1,id);c.Bind(2,v.reference);c.Bind(3,v.amount);c.Bind(4,v.observed);
            if(v.mapped){c.Bind(5,N(v.mapped->type));c.Bind(6,v.mapped->id);}else{c.BindNull(5);c.BindNull(6);}
            c.Bind(7,v.mappedAt);c.Bind(8,v.sourceKey);c.Bind(9,v.mappingSource);c.Bind(10,v.unitMultiplier);c.Execute();c.Reset();
        }
        // Save receives the reconciled list, so only an explicitly qualified
        // replacement (never a missing or malformed source field) can omit a cost.
        std::vector<std::string> removed;
        {
         existing.Bind(1,id);while(existing.Step()){
            const auto ref=existing.Text(0);
            if(std::none_of(r.costs.begin(),r.costs.end(),[&](const auto& v){return v.reference==ref;}))removed.push_back(ref);
         }existing.Reset();}
        for(const auto& ref:removed){erase.Bind(1,id);erase.Bind(2,ref);erase.Execute();erase.Reset();}
        for(const auto& v:r.locations){l.Bind(1,id);l.Bind(2,v.page);l.Bind(3,v.observed);l.Bind(4,v.sourceKey);l.Execute();l.Reset();}
        return id;
    }
};
int64_t Save(Database::Connection& db,const Relationship& r){
    return RelationshipWriter(db).Save(r);
}
std::vector<Relationship> Results(Database::Connection& db,Database::Statement& q,bool projection=false,
        size_t limit=std::numeric_limits<size_t>::max(),bool soldOnly=false,std::set<int64_t>* repairs=nullptr,
        std::unique_ptr<RelationshipReader>* reusable=nullptr){
    std::vector<Relationship> out;
    // Sparse Shopping ID batches often return no rows. Do not prepare the
    // decoder or inspect its schemas until a row actually needs decoding.
    if(!limit||!q.Step())return out;
    std::unique_ptr<RelationshipReader> local;
    auto& storage=reusable?*reusable:local;
    if(!storage)storage=std::make_unique<RelationshipReader>(db);
    auto& reader=*storage;
    // Only consumer projections suppress contradicted contract-wide proof.
    // Storage/reconciliation retains independent evidence and original ages.
    std::map<std::tuple<std::string,ScopeIdentity,int64_t>,bool> conflicts;
    std::map<std::tuple<std::string,std::string,ScopeIdentity>,bool> contextual;
    std::map<std::string,bool> walletConflicts;
    const bool amountSchema=reader.amountSchema;
    do {bool repaired=false;if(auto r=reader.Read(q.Integer(0),&repaired)){
        if(repaired&&repairs)repairs->insert(r->rowId);
        if(projection){
            if(soldOnly&&!QualifiedEndpoint(r->object))continue;
        }
        if(projection)for(auto& c:r->costs)if(c.mapped){
            bool conflict=!ValidCostUnits(c.reference,*c.mapped,c.unitMultiplier);
            if(!conflict&&TokenProof(c.mappingSource)){
                auto [it,inserted]=conflicts.try_emplace(std::make_tuple(c.reference,*c.mapped,c.unitMultiplier),false);
                if(inserted)it->second=ConflictingCostIdentity(db,c.reference,*c.mapped,c.unitMultiplier,amountSchema);
                conflict=it->second;
            }else if(!conflict&&LocalVendorProof(c.mappingSource)){
                auto [it,inserted]=contextual.try_emplace(std::make_tuple(r->subject.page,c.reference,*c.mapped),false);
                if(inserted)it->second=VendorResourceConflict(db,r->subject.page,c.reference,*c.mapped);
                conflict=it->second;
            }
            if(!conflict&&WalletClassProof(c.mappingSource)){
                auto [it,inserted]=walletConflicts.try_emplace(c.reference,false);
                if(inserted)it->second=WalletClassConflict(db,c.reference);
                conflict=it->second;
            }
            if(conflict){c.mapped.reset();c.mappedAt=0;c.mappingSource.clear();c.unitMultiplier=1;}
        }
        out.push_back(std::move(*r));
    }}while(out.size()<limit&&q.Step());
    return out;
}
}
void CreateSchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TABLE wiki_relationship(id INTEGER PRIMARY KEY,kind INTEGER NOT NULL CHECK(kind BETWEEN 0 AND 6),
source_key TEXT NOT NULL CHECK(length(source_key)>0),
subject_type INTEGER NOT NULL CHECK(subject_type BETWEEN 0 AND 14),subject_page TEXT NOT NULL CHECK(length(subject_page)>0),
subject_id INTEGER CHECK(subject_id BETWEEN 1 AND 4294967295),subject_association INTEGER NOT NULL CHECK(subject_association BETWEEN 0 AND 2),
subject_at INTEGER NOT NULL CHECK(subject_at>0),subject_source TEXT NOT NULL,
object_type INTEGER NOT NULL CHECK(object_type BETWEEN 0 AND 14),object_page TEXT NOT NULL CHECK(length(object_page)>0),
object_id INTEGER CHECK(object_id BETWEEN 1 AND 4294967295),object_association INTEGER NOT NULL CHECK(object_association BETWEEN 0 AND 2),
object_at INTEGER NOT NULL CHECK(object_at>0),object_source TEXT NOT NULL,observed INTEGER NOT NULL CHECK(observed>0),
costs_complete_at INTEGER NOT NULL CHECK(costs_complete_at>=0 AND costs_complete_at<=observed),source_context TEXT NOT NULL,
CHECK((subject_id IS NOT NULL)=(subject_association=1)),CHECK((object_id IS NOT NULL)=(object_association=1))) STRICT;
CREATE INDEX wiki_relationship_subject_id ON wiki_relationship(kind,subject_type,subject_id);
CREATE INDEX wiki_relationship_object_id ON wiki_relationship(kind,object_type,object_id);
CREATE INDEX wiki_relationship_subject_page ON wiki_relationship(kind,subject_page);
CREATE INDEX wiki_relationship_object_page ON wiki_relationship(kind,object_page);
CREATE INDEX wiki_relationship_pair ON wiki_relationship(kind,subject_page,object_page);
CREATE TABLE wiki_relationship_candidate(relationship INTEGER NOT NULL REFERENCES wiki_relationship(id) ON DELETE CASCADE,
side INTEGER NOT NULL CHECK(side IN (0,1)),candidate INTEGER NOT NULL CHECK(candidate BETWEEN 1 AND 4294967295),
observed INTEGER NOT NULL CHECK(observed>0),source_key TEXT NOT NULL CHECK(length(source_key)>0),
PRIMARY KEY(relationship,side,candidate)) STRICT;
CREATE TABLE wiki_relationship_fact(relationship INTEGER NOT NULL REFERENCES wiki_relationship(id) ON DELETE CASCADE,
field INTEGER NOT NULL CHECK(field BETWEEN 0 AND 6),value TEXT NOT NULL CHECK(length(value)>0),
observed INTEGER NOT NULL CHECK(observed>0),source_key TEXT NOT NULL CHECK(length(source_key)>0),
PRIMARY KEY(relationship,field)) STRICT;
CREATE TABLE wiki_relationship_cost(relationship INTEGER NOT NULL REFERENCES wiki_relationship(id) ON DELETE CASCADE,
reference TEXT NOT NULL CHECK(length(reference)>0),amount INTEGER NOT NULL CHECK(amount>=0),
observed INTEGER NOT NULL CHECK(observed>0),mapped_type INTEGER CHECK(mapped_type IN (0,3)),
mapped_id INTEGER CHECK(mapped_id BETWEEN 1 AND 4294967295),mapped_at INTEGER NOT NULL CHECK(mapped_at>=0),
source_key TEXT NOT NULL CHECK(length(source_key)>0),mapping_source TEXT NOT NULL,
CHECK((mapped_type IS NULL)=(mapped_id IS NULL)),CHECK((mapped_id IS NOT NULL)=(mapped_at>0)),
PRIMARY KEY(relationship,reference)) STRICT;
CREATE INDEX wiki_relationship_cost_id ON wiki_relationship_cost(mapped_type,mapped_id);
CREATE INDEX wiki_relationship_cost_reference ON wiki_relationship_cost(reference);
CREATE TABLE wiki_relationship_location(relationship INTEGER NOT NULL REFERENCES wiki_relationship(id) ON DELETE CASCADE,
page TEXT NOT NULL CHECK(length(page)>0),observed INTEGER NOT NULL CHECK(observed>0),
source_key TEXT NOT NULL CHECK(length(source_key)>0),PRIMARY KEY(relationship,page)) STRICT;
CREATE TABLE wiki_relationship_age(dataset INTEGER NOT NULL CHECK(dataset BETWEEN 0 AND 2),
role INTEGER NOT NULL CHECK(role BETWEEN 0 AND 8),page TEXT NOT NULL CHECK(length(page)>0),
qualified INTEGER NOT NULL CHECK(qualified>=0),coverage INTEGER NOT NULL CHECK(coverage>=0),
attempt INTEGER NOT NULL CHECK(attempt>=0),PRIMARY KEY(dataset,role,page)) STRICT;
)SQL");
}
// The additional field is an exact-layout gate: older DLLs must reject
// rather than interpret a raw Gold amount as copper. All earlier layouts
// remain read-only inspectable and writable migration preserves their rows.
bool HasAmountSchema(Database::Connection& db){
    return db.Scalar("SELECT count(*) FROM sqlite_schema WHERE type='table' AND name='wiki_relationship_cost' AND instr(sql,'unit_multiplier')>0")!=0;
}
void CreateAmountSchema(Database::Connection& db){
    db.Exec("ALTER TABLE wiki_relationship_cost ADD COLUMN unit_multiplier INTEGER NOT NULL DEFAULT 1 CHECK(unit_multiplier IN (1,100,10000))");
}
bool HasResourceSchema(Database::Connection& db){
    return db.Scalar("SELECT count(*) FROM sqlite_schema WHERE type='table' AND name='wiki_relationship_wallet_resource'")!=0;
}
void CreateResourceSchema(Database::Connection& db){
    // Same Wiki owner, same Rev 1. Normalized positive facts only; no
    // source bodies, account eligibility, or guessed absence.
    db.Exec(R"SQL(
CREATE TABLE wiki_relationship_wallet_resource(reference TEXT NOT NULL CHECK(length(reference)>0),
 canonical TEXT NOT NULL CHECK(length(canonical)>0),observed INTEGER NOT NULL CHECK(observed>0),
 revision INTEGER NOT NULL CHECK(revision>0),PRIMARY KEY(reference,canonical)) STRICT;
CREATE TABLE wiki_relationship_wallet_attempt(singleton INTEGER PRIMARY KEY CHECK(singleton=1),
 observed INTEGER NOT NULL CHECK(observed>0)) STRICT;
CREATE TABLE wiki_relationship_restriction(relationship INTEGER NOT NULL REFERENCES wiki_relationship(id) ON DELETE CASCADE,
 field INTEGER NOT NULL CHECK(field BETWEEN 7 AND 13),value TEXT NOT NULL CHECK(length(value)>0),
 observed INTEGER NOT NULL CHECK(observed>0),source_key TEXT NOT NULL CHECK(length(source_key)>0),
 PRIMARY KEY(relationship,field)) STRICT;
)SQL");
}
std::vector<WalletResource> ReadWalletResources(Database::Connection& db,int64_t maximumObserved){
    std::vector<WalletResource> out;if(!HasResourceSchema(db))return out;
    auto q=db.Prepare("SELECT reference,canonical,observed,revision FROM wiki_relationship_wallet_resource ORDER BY reference,canonical");
    while(q.Step()){
        WalletResource f{q.Text(0),q.Text(1),q.Integer(2),q.Integer(3)};
        if(out.size()>=2048||!ValidWalletResource(f,maximumObserved))
            throw std::runtime_error("Invalid retained Wiki wallet resource");
        out.push_back(std::move(f));
    }
    return out;
}
size_t MergeWalletResources(Database::Connection& db,const std::vector<WalletResource>& facts,int64_t maximumObserved){
    if(facts.empty()||!HasResourceSchema(db))return 0;
    if(facts.size()>2048)throw std::runtime_error("Excessive Wiki resource class evidence");
    auto q=db.Prepare("INSERT INTO wiki_relationship_wallet_resource VALUES(?,?,?,?) ON CONFLICT(reference,canonical) DO UPDATE SET observed=excluded.observed,revision=excluded.revision WHERE excluded.observed>wiki_relationship_wallet_resource.observed");
    size_t merged=0;
    for(const auto& f:facts)if(ValidWalletResource(f,maximumObserved)){
        q.Bind(1,f.reference);q.Bind(2,f.canonical);q.Bind(3,f.observed);q.Bind(4,f.revision);
        q.Execute();q.Reset();merged+=static_cast<size_t>(db.Scalar("SELECT changes()"));
    }
    if(db.Scalar("SELECT count(*) FROM wiki_relationship_wallet_resource")>2048)
        throw std::runtime_error("Excessive retained Wiki resource class evidence");
    return merged;
}
bool WalletClassConflict(Database::Connection& db,const std::string& reference){
    if(!HasResourceSchema(db))return true;
    auto q=db.Prepare("SELECT count(*) FROM wiki_relationship_wallet_resource WHERE reference=?");
    q.Bind(1,reference);if(!q.Step()||q.Integer(0)!=1)return true;
    auto conflicts=db.Prepare(R"SQL(SELECT 1 FROM wiki_relationship_wallet_resource a
        JOIN wiki_relationship_wallet_resource b ON b.canonical=a.canonical
        JOIN wiki_relationship_wallet_resource c ON c.reference=b.reference AND c.canonical<>b.canonical
        WHERE a.reference=? LIMIT 1)SQL");
    conflicts.Bind(1,reference);return conflicts.Step();
}
Age ReadWalletAge(Database::Connection& db){
    if(!HasResourceSchema(db))return {};
    return {db.Scalar("SELECT coalesce(max(observed),0) FROM wiki_relationship_wallet_resource"),0,
        db.Scalar("SELECT coalesce(max(observed),0) FROM wiki_relationship_wallet_attempt")};
}
void RecordWalletAttempt(Database::Connection& db,int64_t observed){
    if(observed<=0||!HasResourceSchema(db))return;
    auto q=db.Prepare("INSERT INTO wiki_relationship_wallet_attempt VALUES(1,?) ON CONFLICT(singleton) DO UPDATE SET observed=max(observed,excluded.observed)");
    q.Bind(1,observed);q.Execute();
}
namespace {
// Reuse merge statements and the schema probe only for this transaction.
// No state or evidence cache survives the merge. Reuse cost-token proof
// results only across groups with no intervening relationship write; a
// write may introduce/remove a conflicting identity or a stronger proof.
struct MergeSession {
    bool amountSchema;
    Database::Statement pair,age;
    std::unique_ptr<RelationshipWriter> writer;
    std::unique_ptr<RelationshipReader> reader;
    std::map<std::string,std::optional<TokenAssociation>> tokenProofs;
    explicit MergeSession(Database::Connection& db):amountSchema(HasAmountSchema(db)),
        pair(db.Prepare("SELECT id FROM wiki_relationship WHERE kind=? AND subject_page=? AND object_page=? AND source_context=?")),
        age(db.Prepare(AgeUpsert)){}
};
MergeResult MergeRows(Database::Connection& db,const Observation& o,int64_t observed,Origin origin,
        std::unique_ptr<MergeSession>& session){
    MergeResult result;
    if(!ValidScope(o.scope)||observed<=0)return result;
    if(origin==Origin::Live&&o.qualification!=Qualification::Cancelled&&o.qualification!=Qualification::Unattempted&&
       o.qualification!=Qualification::NoFacts)
        SetAge(db,o.scope,0,observed);
    if(!WikiAcquisition::ApplyFact(o.qualification,observed,0,true))return result;
    // Reserve semantic matches across the batch before using source keys.
    // Swapped ordinals and reordered costs do not manufacture new offers.
    std::map<std::tuple<Kind,std::string,std::string,std::string>,std::vector<Relationship>> groups;
    if(!session)session=std::make_unique<MergeSession>(db);
    const bool amountSchema=session->amountSchema;
    // Keep the existing pre-write batch semantics. Between portable groups,
    // retained rows/age-only updates cannot alter any token association.
    auto& tokenProofs=session->tokenProofs;
    if(tokenProofs.size()>2048)tokenProofs.clear();
    for(auto r:o.relationships){
        // Scope-wide explicit token evidence may fill missing mappings;
        // never promote the raw string or re-stamp its price. Imported
        // older observations keep their original admissible evidence age.
        for(auto& c:r.costs)ReuseCostAssociation(db,c,observed,amountSchema,tokenProofs);
        // Downgrade only the unsupported completeness claim, retaining
        // independently valid fields. Invalid component data still fails validation.
        if(r.costsCompleteAt>0&&!CoherentCompleteCosts(r))r.costsCompleteAt=0;
        if(!ValidRelationship(r,o.scope,observed)){++result.conflicts;continue;}
        groups[{r.kind,r.subject.page,r.object.page,r.sourceContext}].push_back(std::move(r));
    }
    auto save=[&](const Relationship& r){
        // The canonical writer may insert, replace or remove cost components.
        // Invalidate positive, negative and disputed proof results before it
        // runs, even when a write ultimately rolls back. Age UPSERTs alone
        // cannot change this evidence. No other cost writer runs in this session.
        tokenProofs.clear();
        if(!session->writer)session->writer=std::make_unique<RelationshipWriter>(db);
        return session->writer->Save(r);
    };
    int64_t accepted=0;
    for(auto& [key,incoming]:groups){
        auto& q=session->pair;
        q.Bind(1,N(std::get<0>(key)));q.Bind(2,std::get<1>(key));q.Bind(3,std::get<2>(key));q.Bind(4,std::get<3>(key));
        std::set<int64_t> repairs;
        auto prior=Results(db,q,false,std::numeric_limits<size_t>::max(),false,&repairs,&session->reader);q.Reset();
        const auto reconcile=[&](Relationship& old,const Relationship& incoming){
            const bool changed=MergeFields(old,incoming,o.qualification);
            const bool repair=repairs.erase(old.rowId)!=0;
            // A decoded legacy completeness downgrade is a real repair,
            // even if all other incoming facts are already retained.
            if(changed||repair)save(old);
        };
        const auto baseline=prior.size();
        std::vector<int64_t> match(incoming.size(),0);
        std::set<int64_t> used;
        for(size_t n=0;n<incoming.size();++n){
            std::vector<int64_t> exact;
            for(const auto& old:prior)if(!used.count(old.rowId)&&ExactOffer(old,incoming[n]))exact.push_back(old.rowId);
            if(exact.size()==1){match[n]=exact.front();used.insert(match[n]);}
        }
        for(size_t n=0;n<incoming.size();++n){
            if(match[n])continue;
            const auto& r=incoming[n];
            if(r.kind==Kind::Vendor){
                // Do not shrink the candidate set after exact matches: a
                // matched competing alternative is still a competing identity.
                if(prior.size()==1&&incoming.size()==1&&!used.count(prior.front().rowId)&&CanUpdateVendor(prior.front(),r)){
                    match[n]=prior.front().rowId;used.insert(match[n]);
                }
                continue;
            }
            std::vector<int64_t> compatible;
            for(const auto& old:prior)if(!used.count(old.rowId)&&Compatible(old,r))compatible.push_back(old.rowId);
            if(compatible.size()==1){
                auto it=std::find_if(prior.begin(),prior.end(),[&](const auto& x){return x.rowId==compatible.front();});
                bool competing=false;
                for(size_t m=0;m<incoming.size();++m)
                    if(m!=n&&!match[m]&&!ExactOffer(incoming[m],r)&&Compatible(*it,incoming[m]))competing=true;
                if(!competing){match[n]=compatible.front();used.insert(match[n]);continue;}
            }
            // A lone exact source subobject with the same endpoint pair may
            // update economics; do not use ordinal alone across alternatives.
            if(prior.size()==1&&incoming.size()==1&&!used.count(prior.front().rowId)&&
                SamePair(prior.front(),r)&&prior.front().sourceKey==r.sourceKey){
                match[n]=prior.front().rowId;used.insert(match[n]);
            }
        }
        for(size_t n=0;n<incoming.size();++n){
            const auto& r=incoming[n];
            if(match[n]){
                auto it=std::find_if(prior.begin(),prior.end(),[&](const auto& x){return x.rowId==match[n];});
                if(r.observed<=it->observed)++result.retained;else ++result.merged;
                reconcile(*it,r);
            }else{
                auto identical=std::find_if(prior.begin(),prior.end(),[&](const auto& old){return ExactOffer(old,r);});
                if(identical!=prior.end()){
                    reconcile(*identical,r);++result.retained;
                }else{
                    const bool ambiguous=std::any_of(prior.begin(),prior.begin()+static_cast<std::ptrdiff_t>(baseline),[&](const auto& old){
                        return (r.kind==Kind::Vendor||!used.count(old.rowId))&&Compatible(old,r);
                    });
                    const bool collision=std::any_of(prior.begin(),prior.begin()+static_cast<std::ptrdiff_t>(baseline),[&](const auto& old){
                        return (r.kind==Kind::Vendor||!used.count(old.rowId))&&old.sourceKey==r.sourceKey;
                    });
                    if((ambiguous||collision)&&r.kind!=Kind::Vendor){
                        // Vendor-wide/location facts and exact endpoint
                        // associations are independent of ambiguous offer
                        // economics. Preserve those safe observations.
                        for(auto& old:prior)if(SamePair(old,r)){
                            Relationship shared=r;
                            shared.costs.clear();shared.costsCompleteAt=0;
                            shared.facts.erase(std::remove_if(shared.facts.begin(),shared.facts.end(),[](const auto& f){
                                return f.field!=Field::VendorAvailability;
                            }),shared.facts.end());
                            shared.observed=old.observed;shared.sourceKey=old.sourceKey;shared.sourceContext=old.sourceContext;
                            reconcile(old,shared);
                        }
                        ++result.conflicts;continue;
                    }
                    // For unresolved vendor matches retain the actual
                    // independently observed source row, not a synthetic
                    // joined price. Partial rows remain partial, and may
                    // describe alternatives or an unresolved identity.
                    if(r.kind==Kind::Vendor&&(ambiguous||collision))++result.conflicts;
                    auto fresh=r;fresh.rowId=0;fresh.rowId=save(fresh);prior.push_back(std::move(fresh));++result.merged;
                }
            }
            accepted=std::max(accepted,r.observed);
        }
    }
    if(accepted)SetAge(session->age,o.scope,accepted,origin==Origin::Live?observed:0);
    return result;
}
Scope ScopeFor(const Relationship& r){
    if(r.kind==Kind::Vendor)return {D::Vendors,F::SoldItem,r.object.page,0};
    if(r.kind==Kind::Container)return {D::Containers,F::Child,r.object.page,0};
    if(r.kind==Kind::Collection)return {D::Collections,F::Group,r.subject.page,0};
    if(r.kind==Kind::SkinAssociation)return {D::Collections,F::Group,r.sourceContext,0};
    throw std::runtime_error("Unqualified Wiki relationship dataset");
}
}
MergeResult Merge(Database::Connection& db,const Observation& o,int64_t observed,Origin origin){
    Database::Transaction tx(db);std::unique_ptr<MergeSession> session;
    auto result=MergeRows(db,o,observed,origin,session);session.reset();tx.Commit();return result;
}
MergeResult MergePortable(Database::Connection& destination,Database::Connection& source,int64_t maximumObserved){
    if(&destination==&source||maximumObserved<=0)throw std::invalid_argument("Invalid Wiki merge owners");
    Database::Transaction input(source,Database::Transaction::Mode::Read);
    if(source.Scalar("PRAGMA application_id")!=Storage::Rev1::Wiki.applicationId||
        source.Scalar("PRAGMA user_version")!=Storage::Rev1::Wiki.schemaVersion)
        throw Database::Error(SQLITE_NOTADB,"Unexpected Wiki merge source identity");
    Cache::VerifyWikiLayout(source);source.Verify();
    if(!HasSchema(source)){input.Commit();return {};}
    Database::Transaction output(destination);
    if(destination.Scalar("PRAGMA application_id")!=Storage::Rev1::Wiki.applicationId||
        destination.Scalar("PRAGMA user_version")!=Storage::Rev1::Wiki.schemaVersion||!HasSchema(destination))
        throw Database::Error(SQLITE_NOTADB,"Unexpected Wiki merge destination identity");
    Cache::VerifyWikiLayout(destination);
    const auto total=MergePortableRows(destination,source,maximumObserved);
    input.Commit();output.Commit();return total;
}
namespace {
template<class Visit>
void VisitPortableRows(Database::Connection& source,int64_t maximumObserved,Visit visit,const std::function<void()>& checkpoint){
    auto rows=source.Prepare("SELECT id,kind,subject_page,object_page FROM wiki_relationship ORDER BY kind,subject_page,object_page,source_context,id");
    RelationshipReader reader(source);
    while(rows.Step()){
        if(checkpoint)checkpoint();
        auto r=reader.Read(rows.Integer(0));
        if(!r)throw std::runtime_error("Missing staged Wiki relationship");
        const auto scope=ScopeFor(*r);
        if(!ValidRelationship(*r,scope,maximumObserved))throw std::runtime_error("Invalid staged Wiki relationship");
        visit(std::move(*r),scope);
    }
}
}
namespace {
struct PortableAges {
    std::map<std::tuple<int64_t,int64_t,std::string>,int64_t> scopes;
    void Observe(const Relationship& row,const Scope& scope){
        auto& observed=scopes[{N(scope.dataset),N(scope.role),scope.page}];
        observed=std::max(observed,row.observed);
        if(row.costsCompleteAt&&!CoherentCompleteCosts(row))
            throw std::runtime_error("Unqualified staged Wiki cost membership");
    }
    void Verify(Database::Connection& source){
        auto ages=source.Prepare("SELECT dataset,role,page,qualified FROM wiki_relationship_age");
        while(ages.Step()){
            const auto it=scopes.find({ages.Integer(0),ages.Integer(1),ages.Text(2)});
            if(it==scopes.end()||it->second!=ages.Integer(3))throw std::runtime_error("Unlinked staged Wiki scope age");
            scopes.erase(it);
        }
        if(!scopes.empty())throw std::runtime_error("Missing staged Wiki scope ages");
    }
};
}
void VerifyPortableRows(Database::Connection& source,int64_t maximumObserved,const std::function<void()>& checkpoint){
    (void)ReadWalletResources(source,maximumObserved);
    PortableAges ages;
    VisitPortableRows(source,maximumObserved,[&](const Relationship& row,const Scope& scope){
        ages.Observe(row,scope);
    },checkpoint);
    if(checkpoint)checkpoint();
    ages.Verify(source);
}
MergeResult MergePortableRows(Database::Connection& destination,Database::Connection& source,int64_t maximumObserved,
        PortableMergeMode mode,const std::function<void()>& checkpoint){
    MergeResult total;
    // The caller owns both transactions. Independent class evidence can be
    // merged even when some relationship rows do not resolve.
    MergeWalletResources(destination,ReadWalletResources(source,maximumObserved),maximumObserved);
    Observation batch;batch.qualification=Qualification::Partial;
    std::optional<PortableAges> ages;
    if(mode==PortableMergeMode::StandaloneSeed)ages.emplace();
    std::set<std::string> tokenReferences;
    std::unique_ptr<MergeSession> session;
    auto flush=[&]{
        if(batch.relationships.empty())return;
        if(checkpoint)checkpoint();
        const auto merged=MergeRows(destination,batch,maximumObserved,Origin::Seed,session);
        total.merged+=merged.merged;total.retained+=merged.retained;total.conflicts+=merged.conflicts;
        batch.relationships.clear();
    };
    VisitPortableRows(source,maximumObserved,[&](Relationship r,Scope scope){
        if(ages)ages->Observe(r,scope);
        if(!batch.relationships.empty()){
            const auto& first=batch.relationships.front();
            if(r.kind!=first.kind||r.subject.page!=first.subject.page||r.object.page!=first.object.page||r.sourceContext!=first.sourceContext)flush();
        }
        if(batch.relationships.size()>=4096)throw std::runtime_error("Wiki relationship group exceeds merge budget");
        for(const auto& cost:r.costs)if(cost.mapped&&TokenProof(cost.mappingSource))
            tokenReferences.insert(cost.reference);
        batch.scope=scope;r.rowId=0;batch.relationships.push_back(std::move(r));
    },checkpoint);
    flush();
    session.reset();
    // Standalone age linkage is checked before the caller can commit the
    // destination transaction, including when a late mismatch follows writes.
    if(ages)ages->Verify(source);
    // An admitted token proof can also qualify older cached offers absent
    // from the seed, without advancing any economic observation timestamp.
    const bool sourceAmounts=HasAmountSchema(source),destinationAmounts=HasAmountSchema(destination);
    for(const auto& ref:tokenReferences){
        if(checkpoint)checkpoint();
        auto proof=ReadTokenAssociation(source,ref,sourceAmounts);
        if(!proof||proof->observed>maximumObserved)continue;
        if(const auto local=ReadTokenAssociation(destination,ref,destinationAmounts);local&&local->observed>proof->observed)
            proof=local;
        WriteTokenAssociation(destination,ref,*proof);
    }
    return total;
}
Age ReadAge(Database::Connection& db,const Scope& s){
    if(!ValidScope(s)||!HasSchema(db))return {};
    auto q=db.Prepare("SELECT qualified,coverage,attempt FROM wiki_relationship_age WHERE dataset=? AND role=? AND page=?");
    ScopeBind(q,s);if(!q.Step())return {};
    return {q.Integer(0),q.Integer(1),q.Integer(2)};
}
void RecordAttempt(Database::Connection& db,const Scope& s,int64_t observed){
    if(ValidScope(s)&&observed>0)SetAge(db,s,0,observed);
}
VendorResourceWitness ReadVendorResourceWitness(Database::Connection& db,const std::string& vendor,const std::string& reference){
    VendorResourceWitness out;
    if(!Exact(vendor)||!Exact(reference)||!HasSchema(db))return out;
    // Indexed exact pair. An old retained ID plus conflicting new candidates
    // cannot establish a fresh identity. Historical offers are not witnesses.
    auto q=db.Prepare(R"SQL(SELECT r.object_type,r.object_id,r.object_association,r.object_at,r.object_source,
        EXISTS(SELECT 1 FROM wiki_relationship_candidate a WHERE a.relationship=r.id AND a.side=1
            AND a.observed>=r.object_at AND (r.object_id IS NULL OR a.candidate<>r.object_id)),
        EXISTS(SELECT 1 FROM wiki_relationship_fact f WHERE f.relationship=r.id AND f.field=2 AND f.value='Current'),
        EXISTS(SELECT 1 FROM wiki_relationship_fact f WHERE f.relationship=r.id AND f.field IN (1,2) AND f.value='Historical')
        FROM wiki_relationship r WHERE r.kind=? AND r.subject_page=? AND r.object_page=? LIMIT 129)SQL");
    q.Bind(1,N(Kind::Vendor));q.Bind(2,vendor);q.Bind(3,reference);
    std::optional<ScopeIdentity> seen;size_t count=0;
    while(q.Step()){
        if(++count>128){out.conflicting=true;break;}
        if(q.Integer(7))continue;
        if(q.Integer(5)||q.Integer(2)==N(Association::Ambiguous)){out.conflicting=true;continue;}
        if(q.IsNull(1)||q.Integer(2)!=N(Association::Qualified))continue;
        const auto id=q.Integer(1);
        if(q.Integer(0)!=N(E::Item)||id<=0||id>UINT32_MAX){out.conflicting=true;continue;}
        const auto identity=ScopeIdentity::Numeric(E::Item,static_cast<uint32_t>(id));
        if(seen&&(seen->type!=identity.type||seen->id!=identity.id)){out.conflicting=true;continue;}
        seen=identity;
        if(q.Integer(6)&&q.Integer(3)>out.observed&&Exact(q.Text(4))){
            out.identity=identity;out.observed=q.Integer(3);out.source=q.Text(4);
        }
    }
    if(out.conflicting){out.identity.reset();out.observed=0;out.source.clear();}
    return out;
}
bool VendorResourceConflict(Database::Connection& db,const std::string& vendor,const std::string& reference,const ScopeIdentity& identity){
    auto q=db.Prepare(R"SQL(SELECT 1 FROM wiki_relationship_cost c JOIN wiki_relationship r ON r.id=c.relationship
        WHERE c.reference=? AND r.kind=? AND r.subject_page=? AND c.mapped_id IS NOT NULL
        AND (c.mapped_type<>? OR c.mapped_id<>?) LIMIT 1)SQL");
    q.Bind(1,reference);q.Bind(2,N(Kind::Vendor));q.Bind(3,vendor);q.Bind(4,N(identity.type));q.Bind(5,identity.id);
    if(q.Step())return true;
    if(identity.type==E::Item){
        const auto witness=ReadVendorResourceWitness(db,vendor,reference);
        return witness.conflicting||(witness.identity&&witness.identity->id!=identity.id);
    }
    return false;
}
bool AssociateCost(Database::Connection& db,int64_t relationship,const std::string& reference,const ScopeIdentity& qualified,int64_t observed,const std::string& sourceKey,int64_t multiplier){
    if(relationship<=0||!Exact(reference)||!ValidCostUnits(reference,qualified,multiplier)||observed<=0||!Exact(sourceKey)||!HasAmountSchema(db))return false;
    auto q=db.Prepare("UPDATE wiki_relationship_cost SET mapped_type=?,mapped_id=?,mapped_at=?,mapping_source=?,unit_multiplier=?10 WHERE relationship=?5 AND reference=?6 AND mapped_at<?7 AND (mapped_id IS NULL OR (mapped_type=?8 AND mapped_id=?9))");
    q.Bind(1,N(qualified.type));q.Bind(2,qualified.id);q.Bind(3,observed);q.Bind(4,sourceKey);q.Bind(5,relationship);
    q.Bind(6,reference);q.Bind(7,observed);q.Bind(8,N(qualified.type));q.Bind(9,qualified.id);q.Bind(10,multiplier);q.Execute();
    return db.Scalar("SELECT changes()")>0;
}
size_t AssociateCostToken(Database::Connection& db,const std::string& reference,
        const ScopeIdentity& qualified,int64_t observed,const std::string& sourceKey,int64_t multiplier){
    const auto proof=std::string(TokenProofPrefix)+sourceKey;
    if(!HasSchema(db)||!Exact(reference)||!ValidCostType(qualified)||observed<=0||!Exact(sourceKey)||!Exact(proof))return 0;
    Database::Transaction tx(db);
    const auto count=WriteTokenAssociation(db,reference,{qualified,observed,proof,multiplier});
    tx.Commit();return count;
}
bool AssociateEndpoint(Database::Connection& db,int64_t relationship,bool subject,const std::string& page,
                       const ScopeIdentity& qualified,int64_t observed,const std::string& sourceKey){
    if(relationship<=0||!Exact(page)||!qualified.Valid()||!qualified.id||
        (qualified.type!=E::Item&&qualified.type!=E::Skin)||observed<=0||!Exact(sourceKey))return false;
    Database::Transaction tx(db);
    auto r=ReadOne(db,relationship);
    if(!r)return false;
    auto& i=subject?r->subject:r->object;
    if(i.page!=page||i.type!=qualified.type||(i.id&&*i.id!=qualified.id&&!EndpointContradicted(i))||
        observed<=i.candidateAt||(i.id&&observed<=i.observed))return false;
    i.id=qualified.id;i.association=Association::Qualified;i.observed=observed;i.associationSource=sourceKey;
    i.candidates.clear();i.candidateAt=0;i.candidateSource.clear();
    Save(db,*r);tx.Commit();return true;
}
PageEvidence ReadPageEvidence(Database::Connection& db,const std::string& page){
    PageEvidence out;if(!HasSchema(db))return out;
    for(int side=0;side<2;++side){
        const std::string prefix=side?"object_":"subject_";
        const auto fields=prefix+"type,r."+prefix+"page,r."+prefix+"id";
        const auto where=" WHERE r.kind IN (0,1,2,4) AND r."+prefix+"type IN (0,1)"+(page.empty()?std::string{}:" AND r."+prefix+"page=?");
        auto rows=db.Prepare(("SELECT r."+fields+" FROM wiki_relationship r"+where).c_str());
        if(!page.empty())rows.Bind(1,page);
        while(rows.Step()){
            auto& e=out[{static_cast<E>(rows.Integer(0)),rows.Text(1)}];
            if(rows.IsNull(2))e.missing=true;else e.ids.insert(static_cast<uint32_t>(rows.Integer(2)));
        }
        auto candidates=db.Prepare(("SELECT r."+prefix+"type,r."+prefix+"page,c.candidate FROM wiki_relationship r JOIN wiki_relationship_candidate c ON c.relationship=r.id AND c.side="+std::to_string(side)+where).c_str());
        if(!page.empty())candidates.Bind(1,page);
        while(candidates.Step())out[{static_cast<E>(candidates.Integer(0)),candidates.Text(1)}].ids.insert(static_cast<uint32_t>(candidates.Integer(2)));
    }
    const auto where=std::string(" WHERE r.kind=4 AND r.subject_type=0 AND r.object_type=1")+(page.empty()?"":" AND r.subject_page=?");
    auto skins=db.Prepare(("SELECT r.subject_page,r.object_id FROM wiki_relationship r"+where+" AND r.object_id IS NOT NULL").c_str());
    if(!page.empty())skins.Bind(1,page);
    while(skins.Step())out[{E::Item,skins.Text(0)}].skinIds.insert(static_cast<uint32_t>(skins.Integer(1)));
    auto candidates=db.Prepare(("SELECT r.subject_page,c.candidate FROM wiki_relationship r JOIN wiki_relationship_candidate c ON c.relationship=r.id AND c.side=1"+where).c_str());
    if(!page.empty())candidates.Bind(1,page);
    while(candidates.Step())out[{E::Item,candidates.Text(0)}].skinIds.insert(static_cast<uint32_t>(candidates.Integer(1)));
    return out;
}
size_t PersistMissingEndpoints(Database::Connection& db,const std::vector<PageEndpointProof>& proofs,
        const std::string& source,const std::function<void()>& checkpoint){
    if(proofs.empty()||!Exact(source))return 0;
    Database::Transaction tx(db);
    const auto evidence=ReadPageEvidence(db);
    auto subject=db.Prepare("UPDATE wiki_relationship SET subject_id=?,subject_association=1,subject_at=min(subject_at,?),subject_source=? WHERE kind IN (0,1,2,4) AND subject_type=? AND subject_page=? AND subject_id IS NULL AND subject_association<>2");
    auto object=db.Prepare("UPDATE wiki_relationship SET object_id=?,object_association=1,object_at=min(object_at,?),object_source=? WHERE kind IN (0,1,2,4) AND object_type=? AND object_page=? AND object_id IS NULL AND object_association<>2");
    size_t count=0;
    for(const auto& proof:proofs){
        if(checkpoint)checkpoint();
        const auto& [type,page]=proof.key;
        if(!proof.id||proof.observed<=0||!Exact(page)||(type!=E::Item&&type!=E::Skin))continue;
        const auto it=evidence.find(proof.key);
        if(it==evidence.end()||!it->second.missing||
            std::any_of(it->second.ids.begin(),it->second.ids.end(),[&](auto id){return id!=proof.id;}))continue;
        for(auto* q:{&subject,&object}){
            q->Bind(1,proof.id);q->Bind(2,proof.observed);q->Bind(3,source);
            q->Bind(4,N(type));q->Bind(5,page);q->Execute();q->Reset();
            count+=static_cast<size_t>(db.Scalar("SELECT changes()"));
        }
    }
    tx.Commit();return count;
}
std::vector<std::pair<uint32_t,Relationship>> SkinPageRows(Database::Connection& db,Kind kind,
        const SkinPageProofs& proofs,size_t limit,bool& truncated){
    truncated=false;
    std::vector<std::pair<uint32_t,Relationship>> out;
    if(proofs.empty()||!limit||!HasSchema(db)||(kind!=Kind::Vendor&&kind!=Kind::Container&&kind!=Kind::Collection))return out;
    limit=std::min<size_t>(limit,16384);
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    const auto all=proofs.size()>32?ReadPageEvidence(db):PageEvidence{};
    std::vector<std::string> pages;
    for(const auto& [page,proof]:proofs){
        if(!proof.skin||proof.items.empty()||proof.observed<=0)continue;
        const auto small=proofs.size()<=32?ReadPageEvidence(db,page):PageEvidence{};
        const auto& evidence=proofs.size()<=32?small:all;
        auto it=evidence.find({E::Item,page});
        if(it==evidence.end()||!std::includes(proof.items.begin(),proof.items.end(),it->second.ids.begin(),it->second.ids.end())||
            std::any_of(it->second.skinIds.begin(),it->second.skinIds.end(),[&](auto id){return id!=proof.skin;}))continue;
        pages.push_back(page);
    }
    constexpr size_t batch=128;
    std::string sql="SELECT id FROM wiki_relationship WHERE kind=? AND object_type=0 AND object_page IN (";
    for(size_t n=0;n<batch;++n){if(n)sql+=",";sql+="?";}
    sql+=") AND (object_id IS NULL OR EXISTS(SELECT 1 FROM wiki_relationship_candidate c WHERE c.relationship=wiki_relationship.id AND c.side=1 AND c.observed>=object_at AND c.candidate<>object_id)) ORDER BY object_page,id";
    auto q=db.Prepare(sql.c_str());
    for(size_t begin=0;begin<pages.size()&&!truncated;begin+=batch){
        q.Bind(1,N(kind));
        for(size_t n=0;n<batch;++n)q.Bind(static_cast<int>(n+2),begin+n<pages.size()?pages[begin+n]:std::string{});
        auto rows=Results(db,q,true);q.Reset();
        for(auto& row:rows){
            if(QualifiedEndpoint(row.object)||ReadAvailability(row,Field::Availability)==Availability::Historical||
                ReadAvailability(row,Field::VendorAvailability)==Availability::Historical)continue;
            if(out.size()==limit){truncated=true;break;}
            out.emplace_back(proofs.at(row.object.page).skin,std::move(row));
        }
    }
    tx.Commit();return out;
}
std::vector<Relationship> ByEndpoint(Database::Connection& db,Kind k,bool subject,const ScopeIdentity& i){
    if(!i.Valid()||k>Kind::AchievementReward||i.type==E::ReferenceContext||!HasSchema(db))return {};
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    const bool page=i.type==E::WikiPage;
    const char* sql=subject?(page?"SELECT id FROM wiki_relationship WHERE kind=? AND subject_page=?":"SELECT id FROM wiki_relationship WHERE kind=? AND subject_type=? AND subject_id=?"):
        (page?"SELECT id FROM wiki_relationship WHERE kind=? AND object_page=?":"SELECT id FROM wiki_relationship WHERE kind=? AND object_type=? AND object_id=?");
    auto q=db.Prepare(sql);q.Bind(1,N(k));
    if(page)q.Bind(2,i.text);else{q.Bind(2,N(i.type));q.Bind(3,i.id);}
    auto out=Results(db,q,true);
    if(!page)out.erase(std::remove_if(out.begin(),out.end(),[&](const auto& r){
        return !QualifiedEndpoint(subject?r.subject:r.object);
    }),out.end());
    tx.Commit();return out;
}
std::vector<Relationship> QualifiedVendorOffers(Database::Connection& db,size_t limit,bool& truncated){
    truncated=false;
    if(!limit||!HasSchema(db))return {};
    limit=std::min<size_t>(limit,16384);
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    auto q=db.Prepare("SELECT id FROM wiki_relationship WHERE kind=? AND object_type=? AND object_id IS NOT NULL ORDER BY id LIMIT ?");
    q.Bind(1,N(Kind::Vendor));q.Bind(2,N(E::Item));q.Bind(3,static_cast<int64_t>(limit+1));
    auto rows=Results(db,q,true);truncated=rows.size()>limit;if(truncated)rows.resize(limit);
    rows.erase(std::remove_if(rows.begin(),rows.end(),[](const auto& row){
        return !QualifiedEndpoint(row.object);
    }),rows.end());
    tx.Commit();return rows;
}
std::vector<Relationship> VendorQualificationPage(Database::Connection& db,int64_t after,size_t limit,bool& more){
    more=false;
    if(!limit||after<0||!HasSchema(db))return {};
    limit=std::min<size_t>(limit,16384);
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    auto q=db.Prepare("SELECT id FROM wiki_relationship WHERE id>? AND kind=? ORDER BY id LIMIT ?");
    q.Bind(1,after);q.Bind(2,N(Kind::Vendor));q.Bind(3,static_cast<int64_t>(limit+1));
    auto rows=Results(db,q,true);more=rows.size()>limit;if(more)rows.resize(limit);
    tx.Commit();return rows;
}
std::vector<Relationship> QualifiedVendorOffers(Database::Connection& db,const std::set<uint32_t>& items,size_t limit,bool& truncated){
    truncated=false;
    if(!limit||items.empty()||!HasSchema(db))return {};
    limit=std::min<size_t>(limit,16384);
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    constexpr size_t batch=128;
    std::string sql="SELECT id FROM wiki_relationship WHERE kind=? AND object_type=? AND object_id IN (";
    for(size_t n=0;n<batch;++n){if(n)sql+=",";sql+="?";}
    sql+=") AND EXISTS(SELECT 1 FROM wiki_relationship_fact f WHERE f.relationship=wiki_relationship.id AND f.field IN (1,2) AND f.value='Historical')=? ORDER BY object_id,id";
    auto q=db.Prepare(sql.c_str());
    std::vector<Relationship> rows;
    // Keep historical quotes, but never let them crowd out nonhistorical
    // relevant offers. The same indexed ID batches are used for both passes.
    for(int historic=0;historic<=1&&rows.size()<=limit;++historic){
        auto it=items.begin();
        while(it!=items.end()&&rows.size()<=limit){
            q.Bind(1,N(Kind::Vendor));q.Bind(2,N(E::Item));
            for(size_t n=0;n<batch;++n)q.Bind(static_cast<int>(n+3),it==items.end()?0:*it++);
            q.Bind(static_cast<int>(batch+3),historic);
            auto part=Results(db,q,true,limit+1-rows.size(),true);
            q.Reset();
            for(auto& row:part)rows.push_back(std::move(row));
        }
    }
    truncated=rows.size()>limit;if(truncated)rows.resize(limit);
    tx.Commit();return rows;
}
std::vector<Relationship> ByCost(Database::Connection& db,const ScopeIdentity& i){
    if(!ValidCostType(i)||!HasSchema(db))return {};
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    auto q=db.Prepare("SELECT DISTINCT relationship FROM wiki_relationship_cost WHERE mapped_type=? AND mapped_id=?");
    q.Bind(1,N(i.type));q.Bind(2,i.id);auto out=Results(db,q,true);
    out.erase(std::remove_if(out.begin(),out.end(),[&](const auto& r){
        return std::none_of(r.costs.begin(),r.costs.end(),[&](const auto& c){
            return c.mapped&&c.mapped->type==i.type&&c.mapped->id==i.id;
        });
    }),out.end());
    tx.Commit();return out;
}
std::vector<Relationship> ByCostReference(Database::Connection& db,const std::string& reference){
    if(!Exact(reference)||!HasSchema(db))return {};
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    auto q=db.Prepare("SELECT relationship FROM wiki_relationship_cost WHERE reference=?");
    q.Bind(1,reference);auto out=Results(db,q,true);tx.Commit();return out;
}
Availability ReadAvailability(const Relationship& r,Field f){
    if(f!=Field::Availability&&f!=Field::VendorAvailability)return Availability::Unknown;
    if(f==Field::VendorAvailability&&r.kind==Kind::Vendor&&HistoricalVendorPage(r.subject.page))return Availability::Historical;
    auto v=Get(r,f);if(v){if(v->value=="Current")return Availability::Current;if(v->value=="Historical")return Availability::Historical;}
    return Availability::Unknown;
}
Selection ReadSelection(const Relationship& r){
    auto v=Get(r,Field::Selection);return v&&v->value=="Choice"?Selection::Choice:Selection::Unknown;
}
}
