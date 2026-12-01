#include "Geography.h"
#include "ChatLink.h"
#include "SeedChecksum.h"
#include "UntrustedInput.h"
#include <charconv>
#include <cmath>
#include <limits>
namespace AlterEgo::Geography {
namespace {
void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int64_t Number(const Json& v,bool sign=false){
    Require(v.is_number_integer(),"Invalid geography identity");
    if(v.is_number_unsigned())Require(v.get<uint64_t>()<=static_cast<uint64_t>(INT64_MAX),"Geography integer out of range");
    const auto n=v.get<int64_t>();
    Require(sign||n>=0,"Negative unsigned geography identity");
    return n;
}
int64_t ParseNumber(const std::string& s,bool sign=false){
    int64_t n=0;const auto r=std::from_chars(s.data(),s.data()+s.size(),n);
    Require(r.ec==std::errc{}&&r.ptr==s.data()+s.size()&&std::to_string(n)==s,"Invalid geography identity text");
    return Number(Json(n),sign);
}
std::string Identity(const Json& v,bool stringAllowed=false){
    if(stringAllowed&&v.is_string()){
        auto s=v.get<std::string>();
        Require(!s.empty()&&Untrusted::DisplayText(s,false,128),"Invalid geography string identity");return s;
    }
    return std::to_string(Number(v));
}
template<class T> Json Value(const std::optional<T>& v){return v?Json(*v):Json();}
template<class T> void Bind(Database::Statement& q,int i,const std::optional<T>& v){
    if(!v)q.BindNull(i);
    else if constexpr(std::is_same_v<T,double>)q.BindReal(i,*v);
    else q.Bind(i,*v);
}
template<class T> std::optional<T> ReadValue(Database::Statement& q,int i){
    if(q.IsNull(i))return {};
    if constexpr(std::is_same_v<T,std::string>)return q.Text(i);
    else if constexpr(std::is_same_v<T,double>)return q.Real(i);
    else return q.Integer(i);
}
void BindRect(Database::Statement& q,int i,const std::optional<Fact::Rect>& v){
    for(int j=0;j<4;++j){if(v)q.BindReal(i+j,(*v)[static_cast<size_t>(j)]);else q.BindNull(i+j);}
}
std::optional<Fact::Rect> ReadRect(Database::Statement& q,int i){
    Fact::Rect values{};bool present=!q.IsNull(i);
    for(int j=0;j<4;++j){
        Require(present!=q.IsNull(i+j),"Incomplete geography rectangle");
        if(present)values[static_cast<size_t>(j)]=q.Real(i+j);
    }
    return present?std::optional<Fact::Rect>(values):std::nullopt;
}
Fact ReadFact(Database::Statement& q,int i){
    Fact f;f.kind=q.Text(i++);f.id=ReadValue<std::string>(q,i++);
    f.continent=ReadValue<int64_t>(q,i++);f.region=ReadValue<int64_t>(q,i++);f.map=ReadValue<int64_t>(q,i++);
    f.floor=ReadValue<int64_t>(q,i++);f.name=ReadValue<std::string>(q,i++);f.type=ReadValue<std::string>(q,i++);
    f.detail=ReadValue<std::string>(q,i++);f.link=ReadValue<std::string>(q,i++);
    f.x=ReadValue<double>(q,i++);f.y=ReadValue<double>(q,i++);f.level=ReadValue<int64_t>(q,i++);
    f.maxLevel=ReadValue<int64_t>(q,i++);f.mapRect=ReadRect(q,i);f.continentRect=ReadRect(q,i+4);
    return f;
}
const char* FactColumns="kind,source_id,continent_id,region_id,map_id,source_floor,name,marker_type,detail,chat_link,x,y,level,max_level,map_x1,map_y1,map_x2,map_y2,continent_x1,continent_y1,continent_x2,continent_y2";
bool LinkValid(const Fact& f){
    if(!f.link||!f.id)return false;
    try{
        const auto id=ParseNumber(*f.id);
        return id<=0xffffff&&ChatLink::EntityIdValid(static_cast<uint32_t>(id))&&
            *f.link==ChatLink::EncodeEntity(LINK_MAP,static_cast<uint32_t>(id));
    }catch(const std::exception&){return false;}
}
bool FactValid(const Fact& f){
    static const std::set<std::string> kinds{"map","continent","floor","region","floor_map","poi","hero","mastery","heart"};
    if(!kinds.count(f.kind)||(!f.id&&f.kind!="hero")||(f.id&&f.id->empty()))return false;
    try{
        if(f.id){
            if(f.kind=="hero"){if(!Untrusted::DisplayText(*f.id,false,128))return false;}
            else (void)ParseNumber(*f.id,f.kind=="floor");
        }
        for(const auto& n:{f.continent,f.region,f.map})if(n)(void)Number(Json(*n));
        if(f.floor)(void)Number(Json(*f.floor),true);
        if(f.level)(void)Number(Json(*f.level),true);
        if(f.maxLevel)(void)Number(Json(*f.maxLevel),true);
        for(const auto& rect:{f.mapRect,f.continentRect})if(rect)for(auto v:*rect)if(!std::isfinite(v))return false;
        for(const auto& t:{f.name,f.type,f.detail,f.link})if(t&&!Untrusted::DisplayText(*t,true,8192))return false;
        if(bool(f.x)!=bool(f.y)||(f.x&&(!std::isfinite(*f.x)||!std::isfinite(*f.y))))return false;
        if(f.link&&(!(f.kind=="poi"||f.kind=="heart")||!LinkValid(f)))return false;
        return true;
    }catch(const std::exception&){return false;}
}
std::string EntryKey(const Fact& f,size_t ordinal=0){
    return Json::array({f.kind,Value(f.continent),Value(f.region),Value(f.map),
        Value(f.id),f.id?Json():Json(ordinal)}).dump();
}
bool ScopeMatches(const Scope& s,const Fact& f){
    if(s.kind=="map")return f.kind=="map"&&f.id==std::to_string(s.id)&&f.map==s.id;
    if(s.kind=="continent")return f.kind=="continent"&&f.id==std::to_string(s.id)&&f.continent==s.id;
    if(f.continent!=s.id||f.kind=="map"||f.kind=="continent")return false;
    if(s.kind=="floor_map"&&(f.region!=s.region||f.map!=s.map||f.kind=="floor"||f.kind=="region"))return false;
    if(f.kind=="floor")return f.id==std::to_string(s.floor)&&f.floor==s.floor;
    if(f.kind=="region")return f.region&&f.id==std::to_string(*f.region);
    if(f.kind=="floor_map")return f.region&&f.map&&f.id==std::to_string(*f.map);
    return f.region&&f.map;
}
bool EntryMatches(const std::string& key,const Fact& f){
    if(f.id)return key==EntryKey(f);
    try{auto v=Untrusted::Parse(key,{4096,64,1024,8});
        return v.is_array()&&v.size()==6&&v[5].is_number_unsigned()&&v[5].get<uint64_t>()<250000&&
            key==EntryKey(f,v[5].get<size_t>());
    }catch(const std::exception&){return false;}
}
}
std::string Scope::Key() const{
    Require(kind=="map"||kind=="continent"||kind=="floor"||kind=="floor_map","Invalid geography scope");
    (void)Number(Json(id));
    if(kind=="floor_map"){
        (void)Number(Json(floor),true);(void)Number(Json(region));(void)Number(Json(map));
        return kind+"/"+std::to_string(id)+"/"+std::to_string(floor)+"/"+std::to_string(region)+"/"+std::to_string(map);
    }
    Require(region==0&&map==0,"Unexpected geography map scope");
    if(kind=="floor"){(void)Number(Json(floor),true);return kind+"/"+std::to_string(id)+"/"+std::to_string(floor);}
    Require(floor==0,"Unexpected floor scope");return kind+"/"+std::to_string(id);
}
std::string Scope::Path() const{
    (void)Key();
    if(kind=="map")return "/v2/maps/"+std::to_string(id)+"?lang=en";
    auto path="/v2/continents/"+std::to_string(id);
    if(kind=="floor"||kind=="floor_map")path+="/floors/"+std::to_string(floor);
    if(kind=="floor_map")path+="/regions/"+std::to_string(region)+"/maps/"+std::to_string(map);
    return path+"?lang=en";
}
Scope ParseScope(const std::string& key){
    Require(key.size()<=128,"Invalid geography scope length");
    std::vector<std::string> parts;
    for(size_t p=0;;){auto q=key.find('/',p);parts.push_back(key.substr(p,q==std::string::npos?q:q-p));if(q==std::string::npos)break;p=q+1;}
    Require(parts.size()==2||parts.size()==3||parts.size()==5,"Invalid geography scope");
    Scope s{parts[0],ParseNumber(parts[1]),0};
    if(parts.size()>=3)s.floor=ParseNumber(parts[2],true);
    if(parts.size()==5){s.region=ParseNumber(parts[3]);s.map=ParseNumber(parts[4]);}
    Require(s.Key()==key,"Invalid geography scope");return s;
}
std::set<std::string> ScopeIndex(const Json& rows){
    Require(rows.is_array()&&rows.size()<=MaxScopes,"Invalid geography coverage index");
    std::set<std::string> out;for(const auto& v:rows)out.insert(ParseScope(v.get<std::string>()).Key());return out;
}
std::set<int64_t> NumericIndex(const Json& rows,bool signedIds){
    Require(rows.is_array()&&rows.size()<=MaxScopes,"Invalid geography numeric index");
    std::set<int64_t> out;for(const auto& v:rows)out.insert(Number(v,signedIds));return out;
}
Json Fact::Values() const{return Json::array({kind,Value(id),Value(continent),Value(region),Value(map),
    Value(floor),Value(name),Value(type),Value(detail),Value(link),Value(x),Value(y),Value(level),Value(maxLevel),Value(mapRect),Value(continentRect)});}
std::string Fact::Key() const{return PublicSeed::Digest(Values().dump());}
bool Fact::Teleportable() const{return kind=="poi"&&type=="waypoint"&&LinkValid(*this);}
Projection Normalize(const Scope& scope,const Json& raw){
    (void)scope.Key();Projection out;
    std::map<std::string,Fact> rows;std::set<std::string> conflicts;
    auto issue=[&](const std::string& why){out.complete=false;if(out.issues.size()<32)out.issues.push_back(scope.Key()+": "+why);};
    auto text=[&](const Json& r,const char* k)->std::optional<std::string>{
        auto i=r.find(k);if(i==r.end()||i->is_null())return {};
        if(i->is_string()&&Untrusted::DisplayText(i->get_ref<const std::string&>(),true,8192))return i->get<std::string>();
        issue(std::string("Invalid optional ")+k);return {};
    };
    auto integer=[&](const Json& r,const char* k,bool sign=false)->std::optional<int64_t>{
        auto i=r.find(k);if(i==r.end()||i->is_null())return {};
        try{return Number(*i,sign);}catch(const std::exception&){issue(std::string("Invalid optional ")+k);return {};}
    };
    auto point=[&](const Json& r,const char* k,Fact& f){
        auto i=r.find(k);if(i==r.end()||i->is_null())return;
        if(i->is_array()&&i->size()==2&&(*i)[0].is_number()&&(*i)[1].is_number()){
            double x=(*i)[0].get<double>(),y=(*i)[1].get<double>();
            if(std::isfinite(x)&&std::isfinite(y)){f.x=x==0?0:x;f.y=y==0?0:y;return;}
        }
        issue(std::string("Invalid optional ")+k);
    };
    auto rect=[&](const Json& r,const char* k)->std::optional<Fact::Rect>{
        auto i=r.find(k);if(i==r.end()||i->is_null())return {};
        if(i->is_array()&&i->size()==2){
            Fact::Rect values{};size_t pos=0;bool valid=true;
            for(const auto& pair:*i){
                if(!pair.is_array()||pair.size()!=2){valid=false;break;}
                for(const auto& coordinate:pair){
                    if(!coordinate.is_number()){valid=false;break;}
                    auto n=coordinate.get<double>();if(!std::isfinite(n)){valid=false;break;}
                    values[pos++]=n==0?0:n;
                }
                if(!valid)break;
            }
            if(valid&&pos==4)return values;
        }
        issue(std::string("Invalid optional ")+k);return {};
    };
    auto insert=[&](Fact f,size_t ordinal=0){
        if(rows.size()>=250000)throw std::runtime_error("Geography observation limit");
        auto key=EntryKey(f,ordinal);
        auto [i,added]=rows.emplace(key,f);
        if(!added&&i->second.Values()!=f.Values()){conflicts.insert(key);issue("Conflicting scoped identity "+key);}
    };
    auto objectId=[&](const Json& r,const std::string& key)->int64_t{
        auto id=key.empty()?Number(r.at("id")):ParseNumber(key);
        if(r.contains("id")&&!r.at("id").is_null())Require(Number(r.at("id"))==id,"Geography object key/ID mismatch");
        return id;
    };
    auto children=[&](const Json& r,const char* field,auto fn){
        auto i=r.find(field);
        if(i==r.end()||i->is_null()){issue(std::string("Missing ")+field);return;}
        if(!i->is_object()&&!i->is_array()){issue(std::string("Invalid ")+field);return;}
        if(i->size()>250000)throw std::runtime_error("Geography collection limit");
        size_t ordinal=0;
        for(auto j=i->begin();j!=i->end();++j,++ordinal){
            try{Require(j->is_object(),"Invalid geography child");fn(*j,i->is_object()?j.key():std::string{},ordinal);}
            catch(const std::exception& e){issue(e.what());}
        }
    };
    auto mapChildren=[&](const Json& map,int64_t rid,int64_t mid){
        Fact mf;mf.kind="floor_map";mf.id=std::to_string(mid);mf.continent=scope.id;mf.region=rid;mf.map=mid;
        mf.name=text(map,"name");mf.type=text(map,"type");mf.floor=integer(map,"default_floor",true);
        mf.level=integer(map,"min_level",true);mf.maxLevel=integer(map,"max_level",true);
        mf.mapRect=rect(map,"map_rect");mf.continentRect=rect(map,"continent_rect");point(map,"label_coord",mf);insert(mf);
        for(const auto& pair:std::initializer_list<std::pair<const char*,const char*>>{
            {"points_of_interest","poi"},{"skill_challenges","hero"},{"mastery_points","mastery"},{"tasks","heart"}}){
            children(map,pair.first,[&](const Json& r,const std::string& k,size_t ordinal){
                Fact f;f.kind=pair.second;f.continent=scope.id;f.region=rid;f.map=mid;
                if(f.kind=="hero"){
                    if(r.contains("id")&&!r.at("id").is_null()){
                        try{f.id=Identity(r.at("id"),true);}catch(const std::exception&){issue("Invalid hero ID; retained anonymous observation");}
                    }
                }else if(!k.empty())f.id=std::to_string(objectId(r,k));
                else f.id=Identity(r.at("id"));
                f.name=text(r,"name");f.type=text(r,"type");f.floor=integer(r,"floor",true);
                f.level=integer(r,"level",true);f.detail=text(r,f.kind=="heart"?"objective":"region");
                point(r,"coord",f);f.link=text(r,"chat_link");
                if(f.link&&f.link->empty())f.link.reset();
                if(f.link&&!LinkValid(f)){issue("Unqualified geography chat link");f.link.reset();}
                insert(std::move(f),ordinal);
            });
        }
    };
    if(!raw.is_object()){issue("Invalid geography envelope");return out;}
    try{
        const auto rootId=scope.kind=="floor"?scope.floor:scope.kind=="floor_map"?scope.map:scope.id;
        Require(Number(raw.at("id"),scope.kind=="floor")==rootId,"Unexpected geography response identity");
        if(scope.kind=="floor_map")mapChildren(raw,scope.region,scope.map);
        else {
        Fact root;root.kind=scope.kind;root.id=std::to_string(scope.kind=="floor"?scope.floor:scope.id);
        root.name=text(raw,"name");root.type=text(raw,"type");
        if(scope.kind=="map"){
            root.map=scope.id;root.continent=integer(raw,"continent_id");root.region=integer(raw,"region_id");
            root.floor=integer(raw,"default_floor",true);root.level=integer(raw,"min_level",true);root.maxLevel=integer(raw,"max_level",true);
            root.mapRect=rect(raw,"map_rect");root.continentRect=rect(raw,"continent_rect");
        }else{root.continent=scope.id;if(scope.kind=="floor")root.floor=scope.floor;}
        insert(root);
        if(scope.kind=="floor"){
            children(raw,"regions",[&](const Json& region,const std::string& rk,size_t){
                const auto rid=objectId(region,rk);
                Fact rf;rf.kind="region";rf.id=std::to_string(rid);rf.continent=scope.id;rf.region=rid;
                rf.name=text(region,"name");rf.continentRect=rect(region,"continent_rect");point(region,"label_coord",rf);insert(rf);
                children(region,"maps",[&](const Json& map,const std::string& mk,size_t){
                    const auto mid=objectId(map,mk);
                    mapChildren(map,rid,mid);
                });
            });
        }
        }
    }catch(const std::exception& e){issue(e.what());}
    for(auto& [key,f]:rows)if(!conflicts.count(key)){
        if(FactValid(f)&&ScopeMatches(scope,f))out.entries.push_back({key,std::move(f)});
        else issue("Invalid scoped geography fact");
    }
    if(out.entries.empty())out.complete=false;
    return out;
}
void CreateSchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TABLE geography_scopes(scope TEXT PRIMARY KEY,observed_us INTEGER NOT NULL,success_us INTEGER NOT NULL,complete INTEGER NOT NULL) STRICT;
CREATE TABLE geography_facts(fact_id INTEGER PRIMARY KEY,digest TEXT NOT NULL UNIQUE,kind TEXT NOT NULL,source_id TEXT,
    continent_id INTEGER,region_id INTEGER,map_id INTEGER,source_floor INTEGER,name TEXT,marker_type TEXT,detail TEXT,chat_link TEXT,
    x REAL,y REAL,level INTEGER,max_level INTEGER,map_x1 REAL,map_y1 REAL,map_x2 REAL,map_y2 REAL,
    continent_x1 REAL,continent_y1 REAL,continent_x2 REAL,continent_y2 REAL) STRICT;
CREATE TABLE geography_occurrences(scope TEXT NOT NULL REFERENCES geography_scopes(scope) ON DELETE CASCADE,
    entry_key TEXT NOT NULL,fact_id INTEGER NOT NULL REFERENCES geography_facts(fact_id),observed_us INTEGER NOT NULL,
    PRIMARY KEY(scope,entry_key)) STRICT;
CREATE INDEX geography_occurrence_fact ON geography_occurrences(fact_id);
CREATE INDEX geography_map_lookup ON geography_facts(map_id,kind);
CREATE TABLE geography_expected(scope TEXT PRIMARY KEY) STRICT;
CREATE TABLE geography_catalog(singleton INTEGER PRIMARY KEY,observed_us INTEGER NOT NULL,stable INTEGER NOT NULL) STRICT;
)SQL");
}
void EnsureSchema(Database::Connection& db){
    const auto n=db.Scalar("SELECT count(*) FROM sqlite_schema WHERE name GLOB 'geography_*'");
    if(n==0){
        Database::Transaction tx(db);CreateSchema(db);db.Verify();tx.Commit();return;
    }
    Database::Connection expected(":memory:",Database::Connection::OpenMode::Create);
    CreateSchema(expected);
    const char* sql="SELECT type,name,tbl_name,sql FROM sqlite_schema WHERE name GLOB 'geography_*' ORDER BY name";
    auto actual=db.Prepare(sql),canonical=expected.Prepare(sql);
    while(canonical.Step()){
        Require(actual.Step(),"Incomplete geography schema; existing database retained");
        for(int i=0;i<4;++i)Require(actual.Text(i)==canonical.Text(i),"Incompatible geography schema; existing database retained");
    }
    Require(!actual.Step(),"Unexpected geography schema object; existing database retained");
}
LocationResolution ResolveLocation(Database::Connection& db,uint32_t id,const std::string& link){
    LocationResolution out;
    if(!ChatLink::EntityIdValid(id)||ChatLink::EncodeEntity(LINK_MAP,id)!=link)return out;
    auto q=db.Prepare((std::string("SELECT ")+FactColumns+
        ",o.observed_us,o.scope FROM geography_facts f JOIN geography_occurrences o USING(fact_id)"
        " WHERE f.source_id=? AND f.kind IN ('poi','heart')").c_str());
    q.Bind(1,std::to_string(id));
    QualifiedLocation fact;bool found=false,exact=false;
    std::set<std::string> names,types,mapNames;
    while(q.Step()){
        const auto f=ReadFact(q,0);const auto stamp=q.Integer(22);
        if(!FactValid(f)||!ScopeMatches(ParseScope(q.Text(23)),f)||stamp<=0||!f.map){
            out.ambiguous=true;return out;
        }
        if(found&&(fact.map!=*f.map||fact.kind!=f.kind)){out.ambiguous=true;return out;}
        if(!found){fact.map=*f.map;fact.kind=f.kind;fact.observedUs=stamp;found=true;}
        else fact.observedUs=std::min(fact.observedUs,stamp);
        // An occurrence without a link may establish ambiguity, but it is
        // not itself a positively qualified source-reported destination.
        if(f.link&&*f.link==link){
            exact=true;
            if(f.name&&!f.name->empty()&&Untrusted::DisplayText(*f.name,false,8192))names.insert(*f.name);
            if(f.type&&!f.type->empty()&&Untrusted::DisplayText(*f.type,false,8192))types.insert(*f.type);
        }
    }
    if(!found||!exact)return out;
    if(names.size()==1)fact.name=*names.begin();
    if(types.size()==1)fact.type=*types.begin();
    // Only exact canonical map identities; a name alone is not a map match.
    auto maps=db.Prepare((std::string("SELECT ")+FactColumns+
        ",o.observed_us,o.scope FROM geography_facts f JOIN geography_occurrences o USING(fact_id)"
        " WHERE f.kind='map' AND f.source_id=? AND f.map_id=?").c_str());
    maps.Bind(1,std::to_string(fact.map));maps.Bind(2,fact.map);
    while(maps.Step()){
        const auto f=ReadFact(maps,0);const auto stamp=maps.Integer(22);
        if(FactValid(f)&&ScopeMatches(ParseScope(maps.Text(23)),f)&&stamp>0&&
           f.name&&!f.name->empty()&&Untrusted::DisplayText(*f.name,false,8192)){
            mapNames.insert(*f.name);fact.observedUs=std::min(fact.observedUs,stamp);
        }
    }
    if(mapNames.size()==1)fact.mapName=*mapNames.begin();
    out.fact=std::move(fact);return out;
}
State ReadState(Database::Connection& db,const Scope& scope){
    auto q=db.Prepare("SELECT observed_us,success_us,complete FROM geography_scopes WHERE scope=?");
    q.Bind(1,scope.Key());if(!q.Step())return {};
    return {q.Integer(0),q.Integer(1),q.Integer(2)==1};
}
std::vector<Entry> Read(Database::Connection& db,const Scope& scope){
    std::vector<Entry> out;auto q=db.Prepare((std::string("SELECT o.entry_key,")+FactColumns+
        " FROM geography_occurrences o JOIN geography_facts f USING(fact_id) WHERE o.scope=? ORDER BY o.entry_key").c_str());
    q.Bind(1,scope.Key());while(q.Step())out.push_back({q.Text(0),ReadFact(q,1)});return out;
}
bool Store(Database::Connection& db,const Scope& scope,const Projection& p,int64_t stamp,const ScopeEvidence* evidence){
    Require(stamp>0,"Invalid geography observation time");
    const auto key=scope.Key();const auto previous=ReadState(db,scope);
    if(stamp<=previous.observed)return false;
    if(p.entries.empty())return false;
    if(evidence)Require(evidence->state.observed==stamp&&evidence->state.complete==p.complete,"Invalid imported scope evidence");
    auto state=db.Prepare("INSERT INTO geography_scopes VALUES(?,?,?,?) ON CONFLICT(scope) DO UPDATE SET observed_us=excluded.observed_us,success_us=excluded.success_us,complete=excluded.complete");
    state.Bind(1,key);state.Bind(2,stamp);state.Bind(3,p.complete?stamp:std::max(previous.success,evidence?evidence->state.success:int64_t(0)));state.Bind(4,p.complete?1:0);state.Execute();
    if(p.complete){auto d=db.Prepare("DELETE FROM geography_occurrences WHERE scope=?");d.Bind(1,key);d.Execute();}
    auto insert=db.Prepare("INSERT INTO geography_facts(digest,kind,source_id,continent_id,region_id,map_id,source_floor,name,marker_type,detail,chat_link,x,y,level,max_level,map_x1,map_y1,map_x2,map_y2,continent_x1,continent_y1,continent_x2,continent_y2) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?) ON CONFLICT(digest) DO NOTHING");
    auto find=db.Prepare((std::string("SELECT fact_id,")+FactColumns+" FROM geography_facts WHERE digest=?").c_str());
    auto occurrence=db.Prepare("INSERT INTO geography_occurrences VALUES(?,?,?,?) ON CONFLICT(scope,entry_key) DO UPDATE SET fact_id=excluded.fact_id,observed_us=excluded.observed_us");
    std::map<std::string,Fact> prior;
    if(!p.complete)for(auto& e:Read(db,scope))prior.emplace(e.key,std::move(e.fact));
    auto oldStamp=db.Prepare("SELECT observed_us FROM geography_occurrences WHERE scope=? AND entry_key=?");
    std::set<std::string> seen;
    for(const auto& e:p.entries){
        const auto& f=e.fact;Require(FactValid(f)&&ScopeMatches(scope,f)&&EntryMatches(e.key,f)&&seen.insert(e.key).second,"Invalid geography projection");
        const auto observed=evidence?evidence->occurrenceStamps.at(e.key):stamp;
        Require(observed>0&&observed<=stamp&&(!p.complete||observed==stamp),"Invalid imported occurrence stamp");
        if(evidence&&!p.complete){
            oldStamp.Bind(1,key);oldStamp.Bind(2,e.key);const bool stale=oldStamp.Step()&&oldStamp.Integer(0)>=observed;
            oldStamp.Reset();if(stale)continue;
        }
        const auto old=prior.find(e.key);
        if(old!=prior.end()){
            const auto& v=old->second;
            // Retain prior complete evidence when the new partial row omits it; do not restamp carried fields.
            if((v.name&&!f.name)||(v.type&&!f.type)||(v.detail&&!f.detail)||(v.link&&!f.link)||
               (v.x&&!f.x)||(v.floor&&!f.floor)||(v.level&&!f.level)||(v.maxLevel&&!f.maxLevel)||
               (v.mapRect&&!f.mapRect)||(v.continentRect&&!f.continentRect)||(v.region&&!f.region)||(v.continent&&!f.continent))continue;
        }
        const auto digest=f.Key();insert.Bind(1,digest);insert.Bind(2,f.kind);Bind(insert,3,f.id);Bind(insert,4,f.continent);
        Bind(insert,5,f.region);Bind(insert,6,f.map);Bind(insert,7,f.floor);Bind(insert,8,f.name);Bind(insert,9,f.type);
        Bind(insert,10,f.detail);Bind(insert,11,f.link);Bind(insert,12,f.x);Bind(insert,13,f.y);Bind(insert,14,f.level);
        Bind(insert,15,f.maxLevel);BindRect(insert,16,f.mapRect);BindRect(insert,20,f.continentRect);
        insert.Execute();insert.Reset();
        find.Bind(1,digest);Require(find.Step()&&ReadFact(find,1).Values()==f.Values(),"Geography fact digest collision");
        const auto id=find.Integer(0);find.Reset();
        occurrence.Bind(1,key);occurrence.Bind(2,e.key);occurrence.Bind(3,id);occurrence.Bind(4,observed);occurrence.Execute();occurrence.Reset();
    }
    db.Exec("DELETE FROM geography_facts WHERE NOT EXISTS(SELECT 1 FROM geography_occurrences o WHERE o.fact_id=geography_facts.fact_id)");
    return true;
}
void SetCoverage(Database::Connection& db,const std::set<std::string>& expected,int64_t stamp,bool stable){
    Require(stamp>0&&expected.size()<=MaxScopes,"Invalid geography coverage");
    db.Exec("DELETE FROM geography_expected");
    auto q=db.Prepare("INSERT INTO geography_expected VALUES(?)");
    for(const auto& key:expected){(void)ParseScope(key);q.Bind(1,key);q.Execute();q.Reset();}
    auto s=db.Prepare("INSERT INTO geography_catalog VALUES(1,?,?) ON CONFLICT(singleton) DO UPDATE SET observed_us=excluded.observed_us,stable=excluded.stable");
    s.Bind(1,stamp);s.Bind(2,stable?1:0);s.Execute();
}
Json Coverage(Database::Connection& db){
    auto c=db.Prepare("SELECT observed_us,stable FROM geography_catalog WHERE singleton=1");
    if(!c.Step())return Json();
    const auto stamp=c.Integer(0);bool complete=c.Integer(1)==1;
    std::set<std::string> expected,observed;
    auto q=db.Prepare("SELECT scope FROM geography_expected");while(q.Step())expected.insert(q.Text(0));
    Json scopes=Json::object();
    auto s=db.Prepare("SELECT scope,complete,observed_us,success_us FROM geography_scopes ORDER BY scope");
    auto rows=db.Prepare("SELECT o.entry_key,f.digest,o.observed_us FROM geography_occurrences o JOIN geography_facts f USING(fact_id) WHERE o.scope=? ORDER BY o.entry_key");
    while(s.Step()){
        auto key=s.Text(0);observed.insert(key);
        if(expected.count(key)&&s.Integer(1)!=1)complete=false;
        PublicSeed::Sha256 digest;int64_t count=0;rows.Bind(1,key);
        while(rows.Step()){
            auto line=Json::array({rows.Text(0),rows.Text(1),rows.Integer(2)}).dump()+"\n";
            digest.Update(line.data(),line.size());++count;
        }
        rows.Reset();
        scopes[key]={{"count",count},{"sha256",digest.Finish()},{"complete",s.Integer(1)==1},{"observed_us",s.Integer(2)},{"success_us",s.Integer(3)}};
    }
    complete=complete&&!expected.empty()&&std::includes(observed.begin(),observed.end(),expected.begin(),expected.end());
    return {{"ids",expected},{"observed_ids",observed},{"complete",complete},{"request_us",stamp},{"scopes",scopes}};
}
ScopeEvidence ReadEvidence(Database::Connection& db,const Scope& scope,int64_t maximumStamp){
    ScopeEvidence out;
    auto state=db.Prepare("SELECT observed_us,success_us,complete FROM geography_scopes WHERE scope=?");
    state.Bind(1,scope.Key());Require(state.Step(),"Missing geography scope");
    const auto stamp=state.Integer(0),success=state.Integer(1),complete=state.Integer(2);
    Require(stamp>0&&stamp<=maximumStamp&&success>=0&&success<=stamp&&(complete==0||complete==1)&&(!complete||success==stamp),"Invalid geography scope timestamps");
    out.state={stamp,success,complete==1};out.projection.complete=complete==1;
    auto q=db.Prepare((std::string("SELECT o.entry_key,o.observed_us,f.digest,")+FactColumns+
        " FROM geography_occurrences o JOIN geography_facts f USING(fact_id) WHERE o.scope=? ORDER BY o.entry_key").c_str());
    q.Bind(1,scope.Key());bool root=false;
    while(q.Step()){
        auto f=ReadFact(q,3);const auto at=q.Integer(1);auto key=q.Text(0);
        Require(at>0&&at<=stamp&&(!complete||at==stamp)&&FactValid(f)&&ScopeMatches(scope,f)&&
                EntryMatches(key,f)&&q.Text(2)==f.Key()&&out.occurrenceStamps.emplace(key,at).second,"Invalid stored geography observation");
        if(f.kind==scope.kind)root=true;
        out.projection.entries.push_back({std::move(key),std::move(f)});
        Require(out.projection.entries.size()<=250000,"Geography scope row limit");
    }
    Require(!out.projection.entries.empty()&&(!complete||root),"Empty or incomplete geography scope");
    return out;
}
void Verify(Database::Connection& db,int64_t maximumStamp){
    auto scopes=db.Prepare("SELECT scope FROM geography_scopes");
    while(scopes.Step())(void)ReadEvidence(db,ParseScope(scopes.Text(0)),maximumStamp);
    Require(db.Scalar("SELECT count(*) FROM geography_facts f WHERE NOT EXISTS(SELECT 1 FROM geography_occurrences o WHERE o.fact_id=f.fact_id)")==0,"Orphan geography facts");
    auto expected=db.Prepare("SELECT scope FROM geography_expected");while(expected.Step())(void)ParseScope(expected.Text(0));
    auto c=db.Prepare("SELECT singleton,observed_us,stable FROM geography_catalog");if(c.Step()){
        Require(c.Integer(0)==1&&c.Integer(1)>0&&c.Integer(1)<=maximumStamp&&(c.Integer(2)==0||c.Integer(2)==1)&&!c.Step(),"Invalid geography coverage state");
    }else Require(db.Scalar("SELECT count(*) FROM geography_expected")==0,"Orphan geography coverage");
}
}
