#include "AdditionalCatalogStore.h"

namespace AlterEgo::AdditionalCatalog {
int64_t Stamp(Database::Connection& db,const std::string& d){
    (void)Fields(d);auto q=db.Prepare("SELECT observed_us,complete FROM public_additional_snapshots WHERE dataset=?");q.Bind(1,d);if(!q.Step())return 0;
    const auto observed=q.Integer(0);if(q.Integer(1)==1)return observed;
    auto prior=db.Prepare("SELECT captured_at FROM reference_metadata_snapshots WHERE dataset=?");prior.Bind(1,"seed_additional_coverage:"+d);
    return prior.Step()&&prior.Integer(0)<=observed?prior.Integer(0):0;
}

std::set<std::string> ReadQualifiedIdentities(Database::Connection& db,const std::string& dataset){
    (void)Fields(dataset);
    std::set<std::string> out;
    // A partial or mixed-generation catalogue can retain useful definitions.
    // Completion requires that all retained IDs belong to one complete index.
    auto q=db.Prepare(R"(SELECT d.id FROM public_additional_snapshots h
        JOIN public_additional_definitions d USING(dataset)
        WHERE h.dataset=? AND h.complete=1 AND NOT EXISTS(
            SELECT 1 FROM public_additional_definitions other
            WHERE other.dataset=h.dataset AND other.observed_us<>h.observed_us))");
    q.Bind(1,dataset);
    while(q.Step()){
        auto id=q.Text(0);
        try{(void)SourceId(dataset,id);}catch(const std::exception&){return {};}
        out.insert(std::move(id));
    }
    return out;
}

void RememberImportedCoverage(Database::Connection& db,const std::string& d,int64_t stamp){
    (void)Fields(d);if(stamp<=0)return;
    auto q=db.Prepare("SELECT observed_us,complete FROM public_additional_snapshots WHERE dataset=?");q.Bind(1,d);
    if(!q.Step()||q.Integer(1)==1||stamp>q.Integer(0))return;
    auto mark=db.Prepare("INSERT INTO reference_metadata_snapshots VALUES(?,?) ON CONFLICT(dataset) DO UPDATE SET captured_at=max(captured_at,excluded.captured_at) WHERE excluded.captured_at>reference_metadata_snapshots.captured_at");
    mark.Bind(1,"seed_additional_coverage:"+d);mark.Bind(2,stamp);mark.Execute();
}

namespace {
template<class Rows,class ProjectRow>
bool StoreRows(Database::Connection& db,const std::string& d,const Rows& rows,int64_t stamp,bool complete,
                  const std::map<std::string,int64_t>* sourceStamps,bool importing,ProjectRow project,bool retainCoverage=false){
    if(stamp<=0)throw std::runtime_error("Invalid catalog timestamp");
    auto prior=db.Prepare("SELECT observed_us FROM public_additional_snapshots WHERE dataset=?");prior.Bind(1,d);
    const auto latest=prior.Step()?prior.Integer(0):0;prior.Reset();
    bool changed=false;
    if(stamp>latest){
        const auto priorComplete=retainCoverage&&!complete?Stamp(db,d):0;
        if(!importing){auto clear=db.Prepare("DELETE FROM reference_metadata_snapshots WHERE dataset=?");clear.Bind(1,"seed_additional_coverage:"+d);clear.Execute();}
        auto mark=db.Prepare("INSERT INTO public_additional_snapshots VALUES(?,?,?) ON CONFLICT(dataset) DO UPDATE SET observed_us=excluded.observed_us,complete=excluded.complete");
        mark.Bind(1,d);mark.Bind(2,stamp);mark.Bind(3,complete?1:0);mark.Execute();changed=true;
        if(priorComplete>0)RememberImportedCoverage(db,d,priorComplete);
    }
    auto old=db.Prepare("SELECT observed_us FROM public_additional_definitions WHERE dataset=? AND id=?");
    auto erase=db.Prepare("DELETE FROM public_additional_definitions WHERE dataset=? AND id=?");
    auto def=db.Prepare("INSERT INTO public_additional_definitions VALUES(?,?,?)"),value=db.Prepare("INSERT INTO public_additional_values VALUES(?,?,?,?,?,?,?,?)");
    for(const auto& row:rows){
        const auto& item=project(row);
        const auto observed=sourceStamps?sourceStamps->at(item.id):stamp;
        if(observed<=0||observed>stamp)throw std::runtime_error("Invalid catalog record timestamp");
        old.Bind(1,d);old.Bind(2,item.id);const auto previous=old.Step()?old.Integer(0):0;old.Reset();
        if(previous>=observed)continue;
        erase.Bind(1,d);erase.Bind(2,item.id);erase.Execute();erase.Reset();
        def.Bind(1,d);def.Bind(2,item.id);def.Bind(3,observed);def.Execute();def.Reset();changed=true;
        for(const auto& v:item.values){value.Bind(1,d);value.Bind(2,item.id);value.Bind(3,v.field);value.Bind(4,v.ordinal);value.Bind(5,v.kind);
            if(v.number)value.Bind(6,*v.number);else value.BindNull(6);if(v.text)value.Bind(7,*v.text);else value.BindNull(7);value.Bind(8,v.mask);value.Execute();value.Reset();}
    }return changed;
}
}
bool Store(Database::Connection& db,const std::string& d,const Json& index,const Json& rows,int64_t stamp,bool stable,
                  const std::map<std::string,int64_t>* sourceStamps,bool importing,bool retainCoverage){
    if(stamp<=0)throw std::runtime_error("Invalid catalog timestamp");
    const auto normalized=Normalize(d,index,rows);
    return StoreRows(db,d,normalized.rows,stamp,stable&&normalized.complete,sourceStamps,importing,
        [&](const Json& row){return Project(d,row);},retainCoverage);
}
bool StoreImportedDefinitions(Database::Connection& db,const std::string& d,
    const std::vector<Definition>& rows,int64_t stamp,bool stable,
    const std::map<std::string,int64_t>& sourceStamps){
    (void)Fields(d);
    if(stamp<=0||rows.empty()||rows.size()>250000||sourceStamps.size()!=rows.size())
        throw std::runtime_error("Invalid imported catalog envelope");
    std::set<std::string> identities;
    for(const auto& row:rows){
        if(!identities.insert(row.id).second)throw std::runtime_error("Duplicate imported catalog identity");
        const auto observed=sourceStamps.at(row.id);
        if(observed<=0||observed>stamp)throw std::runtime_error("Invalid imported catalog timestamp");
        (void)Decode(d,row); // includes exact Project/typed round-trip comparison
    }
    return StoreRows(db,d,rows,stamp,stable,&sourceStamps,true,
        [](const Definition& row)->const Definition&{return row;});
}

Snapshot Read(Database::Connection& db,const std::string& d,std::vector<std::string>* rejected){
    Snapshot out;auto mark=db.Prepare("SELECT observed_us,complete FROM public_additional_snapshots WHERE dataset=?");mark.Bind(1,d);
    if(mark.Step()){out.observed=mark.Integer(0);if(mark.Integer(1)==1)out.stamp=out.observed;else if(mark.Integer(1)!=0)throw std::runtime_error("Invalid catalog completion state");}
    auto q=db.Prepare("SELECT id,observed_us FROM public_additional_definitions WHERE dataset=? ORDER BY id");q.Bind(1,d);
    auto v=db.Prepare("SELECT id,field,ordinal,kind,number_value,text_value,present_mask FROM public_additional_values WHERE dataset=? ORDER BY id,field,ordinal");v.Bind(1,d);
    bool has=v.Step();while(q.Step()){
        Definition def{q.Text(0),{}};
        const auto stamp=q.Integer(1);
        size_t fieldsRead=0;
        while(has&&v.Text(0)==def.id){if(++fieldsRead>20000)throw std::runtime_error("Stored catalog row too large");Value field{v.Text(1),v.Integer(2),v.Text(3),{},{},v.Integer(6)};
            if(!v.IsNull(4))field.number=v.Integer(4);
            if(!v.IsNull(5))field.text=v.Text(5);
            bool known=true;
            if(rejected){
                const auto split=field.field.find('.');
                const auto& rules=Fields(d);
                const auto rule=rules.find(field.field.substr(0,split));
                known=rule!=rules.end();
                if(known&&split!=std::string::npos)
                    known=Structured(rule->second)&&MemberFields(rule->second).count(field.field.substr(split+1));
            }
            if(known)def.values.push_back(std::move(field));
            has=v.Step();if(def.values.size()>20000)throw std::runtime_error("Stored catalog row too large");}
        try{
            if(stamp<=0||stamp>out.observed)throw std::runtime_error("Invalid stored catalog observation time");
            (void)Decode(d,def);
        }catch(const std::runtime_error&){if(!rejected)throw;rejected->push_back(def.id);continue;}
        catch(const Json::exception&){if(!rejected)throw;rejected->push_back(def.id);continue;}
        out.recordStamps.emplace(def.id,stamp);out.definitions.push_back(std::move(def));
        if(out.definitions.size()>250000)throw std::runtime_error("Stored catalog too large");
    }
    if(has||(!out.observed&&!out.definitions.empty())||(out.stamp&&out.definitions.empty()&&(!rejected||rejected->empty())))throw std::runtime_error("Invalid stored catalog coverage");
    return out;
}

Snapshot ReadCached(const std::string& root,const std::string& dataset){
    (void)Fields(dataset);
    std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
    const auto path=Storage::Paths(root).PublicCache();
    if(!std::filesystem::exists(path))return {};
    return Cache::WithPublicCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db){
        Database::Transaction tx(db,Database::Transaction::Mode::Read);
        auto result=Read(db,dataset);result.stamp=Stamp(db,dataset);tx.Commit();return result;
    });
}

void Verify(Database::Connection& db,const std::string& d,const Json& index,int64_t stamp){
    auto expected=Index(d,index);auto observed=Read(db,d);
    if(observed.stamp!=stamp)throw std::runtime_error("Unexpected catalog watermark");
    for(const auto& def:observed.definitions)if(!expected.erase(def.id))throw std::runtime_error("Unexpected catalog identity");
    if(!expected.empty())throw std::runtime_error("Missing catalog identity");
}
}
