#include "NativeLibrary.h"
#include "NativeLibraryCodec.h"
#include "NativeLibrarySchema.h"
#include <unordered_map>

namespace AlterEgo::NativeLibrary {
using namespace Codec;
using Composable::Document;
using Composable::Component;
using Composable::Loadout;

std::string ExactFingerprint(const Json& data) {
    std::uint64_t hash=14695981039346656037ull;
    for(unsigned char c:data.dump()) {hash^=c;hash*=1099511628211ull;}
    static const char* digits="0123456789abcdef";
    std::string result(16,'0');
    for(int i=15;i>=0;--i) {result[static_cast<size_t>(i)]=digits[hash&15u];hash>>=4;}
    return result;
}
bool ExactContent(const Json& a,const Json& b) {return a.dump()==b.dump();}

namespace {
void ValidateSnapshot(const Snapshot& snapshot,bool current=true) {
    std::string error;
    if(!Composable::Validate(snapshot.loadouts,error)||
       (current&&!Composable::ValidateCurrentCompanionOwnership(snapshot.loadouts,error)))
        throw Database::Error(SQLITE_CONSTRAINT,error);
    std::set<std::string> fashion;
    for(const auto& look:snapshot.fashion) {
        DecodedWardrobeLink w{};
        if(look.id.empty()||look.name.empty()||!fashion.insert(look.id).second||
           !Fashion::DecodeValid(look.wardrobe_link,w)||!look.extension.is_object()||!Fashion::ValidProvenance(look))
            throw Database::Error(SQLITE_CONSTRAINT,"Invalid or duplicate Fashion record");
    }
    for(const auto& loadout:snapshot.loadouts.loadouts)
        if(!loadout.fashion_id.empty()&&!fashion.count(loadout.fashion_id))
            throw Database::Error(SQLITE_CONSTRAINT,"Unknown Fashion association");
}
template<class T> using Index=std::unordered_map<std::string,std::pair<size_t,const T*>>;
template<class T> Index<T> MakeIndex(const std::vector<T>& rows) {
    Index<T> result;
    for(size_t i=0;i<rows.size();++i) result.emplace(rows[i].id,std::make_pair(i,&rows[i]));
    return result;
}
bool SameLoadout(const Loadout& a,const Loadout& b) {
    return ExactContent(a.metadata,b.metadata)&&a.refs==b.refs&&a.fashion_id==b.fashion_id&&a.equipment_set_id==b.equipment_set_id;
}
}

Repository::Repository(const std::string& path,Database::Connection::OpenMode mode,Fingerprint fingerprint,bool verify,std::int64_t backedUpV4Revision)
    :db_(path,mode),fingerprint_(std::move(fingerprint)) {
    const auto id=db_.Scalar("PRAGMA application_id");
    const auto version=db_.Scalar("PRAGMA user_version");
    if(mode==Database::Connection::OpenMode::Existing && (id!=kApplicationId||version<=0))
        throw Database::Error(SQLITE_NOTADB,"Existing library is not an initialized Alter Ego database");
    if(id==kApplicationId&&version>=4&&version<kSchemaVersion&&
        (version!=4||backedUpV4Revision>=0)){
        UpgradeBackedUpLibrary(static_cast<int>(version),backedUpV4Revision);return;
    }
    if(id==kApplicationId&&version>0&&version!=kSchemaVersion)
        throw Database::Error(SQLITE_NOTADB,"Archive experimental library.db and migrate the original v2 library; schema is not supported.");
    if(id==kApplicationId&&version==kSchemaVersion) {
        if(verify) db_.Verify();
    } else Database::Migrate(db_,kApplicationId,kSchemaVersion,[&](Database::Connection& db,int v){
        if(v==7&&backedUpV4Revision>=0&&db.Scalar("SELECT revision FROM library_state WHERE singleton=1")!=backedUpV4Revision)
            throw Database::Error(SQLITE_BUSY,"Library changed after schema backup; reopen.");
        UpgradeSchema(db,v);
    });
}
Snapshot Repository::ReadUnlocked() {
    Snapshot snapshot;
    const auto schema=db_.Scalar("PRAGMA user_version");
    const bool provenance=schema>=6;
    snapshot.revision=db_.Scalar("SELECT revision FROM library_state WHERE singleton=1");
    {
        auto q=db_.Prepare(schema>=7?
            "SELECT kind,id,name,fingerprint,name_origin FROM components ORDER BY kind,ordinal,id":
            "SELECT kind,id,name,fingerprint,0 FROM components ORDER BY kind,ordinal,id");
        while(q.Step()) {
            const auto kind=q.Text(0); Component c{q.Text(1),q.Text(2),ReadPayload(db_,kind,q.Text(1),schema>=9,schema>=11)};
            const auto nameOrigin=q.Integer(4);
            if(nameOrigin<0||nameOrigin>3)throw Database::Error(SQLITE_CORRUPT,"Invalid component name provenance");
            c.nameOrigin=static_cast<Composable::NameOrigin>(nameOrigin);
            if(!Composable::ValidNameOrigin(c.nameOrigin))
                throw Database::Error(SQLITE_CORRUPT,"Invalid component name provenance");
            if(fingerprint_(c.data)!=q.Text(3))
                throw Database::Error(SQLITE_CORRUPT,"Component fingerprint verification failed");
            snapshot.loadouts.components[kind].push_back(std::move(c));
        }
    }
    {
        auto q=db_.Prepare("SELECT id,name,notes,weight,origin,source_character,source_tab,complete,created,visibility_flags,extension_json FROM fashion ORDER BY ordinal,id");
        while(q.Step()) snapshot.fashion.push_back(ReadFashion(db_,q,provenance));
    }
    {
        auto q=db_.Prepare(("SELECT id,fashion_id,modes_present,equipment_set_id,"+Select(metadataFields)+
            " FROM loadouts ORDER BY ordinal,id").c_str());
        while(q.Step()) snapshot.loadouts.loadouts.push_back(ReadLoadout(db_,q,provenance));
    }
    {
        auto q=db_.Prepare("SELECT id,name FROM equipment_sets ORDER BY ordinal,id");
        while(q.Step()) {
            Composable::EquipmentSet set{q.Text(0),q.Text(1),{}};
            auto refs=db_.Prepare("SELECT kind,component_id FROM equipment_set_components WHERE set_id=?");
            BindKeys(refs,{set.id});
            while(refs.Step())set.refs.emplace(refs.Text(0),refs.Text(1));
            snapshot.loadouts.equipment_sets.push_back(std::move(set));
        }
    }
    if(schema<10){
        // Historical Revenant conversion was explicitly retired. Detect even
        // unused records before a protected rebuild can touch existing tables.
        for(const auto& [kind,parts]:snapshot.loadouts.components)for(const auto& part:parts){
            const auto profession=Composable::StoredSkillsProfession(part.data);
            const bool unresolvedRevEvidence=kind=="skills"&&profession.empty()&&
                (part.data.contains("rev_active_palettes")||part.data.contains("rev_inactive_context")||
                 part.data.contains("inactive_rev_skills"));
            if(kind=="legends"||((kind=="base_build"||kind=="skills")&&profession=="Revenant")||unresolvedRevEvidence)
                throw Database::Error(SQLITE_CONSTRAINT,"Historical Revenant record '"+part.name+"' requires review before the Stances schema upgrade; original library retained.");
        }
    }
    ValidateSnapshot(snapshot,schema>=8);
    return snapshot;
}
Snapshot Repository::Read() {
    Database::Transaction tx(db_);auto snapshot=ReadUnlocked();tx.Commit();return snapshot;
}
std::int64_t Repository::Commit(const Snapshot& before,const Snapshot& after) {
    Database::Transaction tx(db_);
    const auto revision=CommitUnlocked(before,after);
    tx.Commit();return revision;
}
std::int64_t Repository::CommitUnlocked(const Snapshot& before,const Snapshot& after) {
    ValidateSnapshot(after);
    if(before.revision!=db_.Scalar("SELECT revision FROM library_state WHERE singleton=1"))
        throw Database::Error(SQLITE_BUSY,"Library changed while edit was prepared");
    bool changed=false;
    const auto oldFashion=MakeIndex(before.fashion),newFashion=MakeIndex(after.fashion);
    for(size_t i=0;i<after.fashion.size();++i) {
        const auto& look=after.fashion[i];auto old=oldFashion.find(look.id);
        if(old!=oldFashion.end()&&old->second.first==i&&
           Fashion::ToJson(*old->second.second)==Fashion::ToJson(look)) continue;
        WriteFashion(db_,look,i);changed=true;
    }
    const std::vector<Component> empty;
    for(const auto& kind:Composable::Kinds()) {
        auto a=after.loadouts.components.find(kind),b=before.loadouts.components.find(kind);
        const auto& current=a==after.loadouts.components.end()?empty:a->second;
        const auto& previous=b==before.loadouts.components.end()?empty:b->second;
        const auto old=MakeIndex(previous);
        for(size_t i=0;i<current.size();++i) {
            const auto& c=current[i];auto found=old.find(c.id);
            const bool exists=found!=old.end();
            const bool sameData=exists&&ExactContent(found->second.second->data,c.data);
            if(sameData&&found->second.first==i&&found->second.second->name==c.name&&
                found->second.second->nameOrigin==c.nameOrigin)continue;
            Run(db_,"INSERT INTO components(kind,id,name,ordinal,fingerprint,name_origin) VALUES(?,?,?,?,?,?) ON CONFLICT(kind,id) DO UPDATE SET "
                "name=excluded.name,ordinal=excluded.ordinal,fingerprint=excluded.fingerprint,name_origin=excluded.name_origin",
                {kind,c.id,c.name,Number(i),fingerprint_(c.data),static_cast<std::int64_t>(c.nameOrigin)});
            if(!sameData) {
                Run(db_,"DELETE FROM component_payloads WHERE kind=? AND component_id=?",{kind,c.id});
                WritePayload(db_,kind,c);
                if(!ExactContent(ReadPayload(db_,kind,c.id),c.data))
                    throw Database::Error(SQLITE_CONSTRAINT,"Component relational round-trip failed");
            }
            changed=true;
        }
    }
    // Remove changed/deleted Loadout references before set membership moves.
    // Both directions are protected by SQL triggers; the transaction is atomic.
    const auto oldLoads=MakeIndex(before.loadouts.loadouts),newLoads=MakeIndex(after.loadouts.loadouts);
    for(const auto& old:before.loadouts.loadouts) {
        auto it=newLoads.find(old.id);
        if(it==newLoads.end()||!SameLoadout(old,*it->second.second))
            Run(db_,"DELETE FROM loadout_components WHERE loadout_id=?",{old.id});
    }
    const auto oldSets=MakeIndex(before.loadouts.equipment_sets),newSets=MakeIndex(after.loadouts.equipment_sets);
    for(size_t i=0;i<after.loadouts.equipment_sets.size();++i) {
        const auto& set=after.loadouts.equipment_sets[i];auto old=oldSets.find(set.id);
        if(old!=oldSets.end()&&old->second.first==i&&old->second.second->name==set.name&&
            old->second.second->refs==set.refs)continue;
        Run(db_,"INSERT INTO equipment_sets VALUES(?,?,?) ON CONFLICT(id) DO UPDATE SET name=excluded.name,ordinal=excluded.ordinal",
            {set.id,set.name,Number(i)});
        Run(db_,"DELETE FROM equipment_set_components WHERE set_id=?",{set.id});
        for(const auto& [kind,id]:set.refs)
            Run(db_,"INSERT INTO equipment_set_components VALUES(?,?,?)",{set.id,kind,id});
        changed=true;
    }
    for(size_t i=0;i<after.loadouts.loadouts.size();++i) {
        const auto& l=after.loadouts.loadouts[i];auto old=oldLoads.find(l.id);
        if(old!=oldLoads.end()&&old->second.first==i&&SameLoadout(*old->second.second,l))continue;
        WriteLoadout(db_,l,i);changed=true;
    }
    for(const auto& old:before.loadouts.loadouts) if(!newLoads.count(old.id)) {
        Run(db_,"DELETE FROM loadouts WHERE id=?",{old.id});changed=true;
    }
    for(const auto& set:before.loadouts.equipment_sets)if(!newSets.count(set.id)) {
        Run(db_,"DELETE FROM equipment_sets WHERE id=?",{set.id});changed=true;
    }
    for(const auto& entry:before.loadouts.components) {
        auto a=after.loadouts.components.find(entry.first);
        const auto current=MakeIndex(a==after.loadouts.components.end()?empty:a->second);
        for(const auto& old:entry.second) if(!current.count(old.id)) {
            Run(db_,"DELETE FROM components WHERE kind=? AND id=?",{entry.first,old.id});changed=true;
        }
    }
    for(const auto& old:before.fashion) if(!newFashion.count(old.id)) {
        Run(db_,"DELETE FROM fashion WHERE id=?",{old.id});changed=true;
    }
    if(changed) db_.Exec("UPDATE library_state SET revision=revision+1 WHERE singleton=1");
    auto revision=db_.Scalar("SELECT revision FROM library_state WHERE singleton=1");
    return revision;
}
// Rebuild old kind CHECK constraints and graph in one rollback-journal
// transaction. Foreign keys are disabled for the rebuild only, explicitly
// verified before commit, and re-enabled before returning.
void Repository::UpgradeBackedUpLibrary(int version,std::int64_t expectedRevision) {
    db_.Verify();db_.Exec("PRAGMA foreign_keys=OFF");
    try {
        Database::Transaction tx(db_);
        const auto before=ReadUnlocked();
        if(expectedRevision>=0&&before.revision!=expectedRevision)
            throw Database::Error(SQLITE_BUSY,"Library changed after schema backup; reopen.");
        auto after=before;std::string error;
        if((version==4&&!Composable::NormalizeAquatic(after.loadouts,error))||
           !Composable::NormalizeCompanions(after.loadouts,error))
            throw Database::Error(SQLITE_CONSTRAINT,error);
        const bool graphChanged=version==4||
            !ExactContent(Composable::ToJson(before.loadouts),Composable::ToJson(after.loadouts));
        if(version>=6)db_.Exec("DROP TABLE loadout_source_identity;DROP TABLE fashion_character_identity;");
        db_.Exec(R"SQL(
DROP TABLE loadout_components;
DROP TABLE loadout_game_modes;
DROP TABLE loadouts;
DROP TABLE equipment_set_components;
DROP TABLE equipment_sets;
DROP TABLE fashion_characters;
DROP TABLE fashion_dyes;
DROP TABLE fashion_skins;
DROP TABLE fashion;
DROP TABLE infusion_stats;
DROP TABLE infusion_requirements;
DROP TABLE gear_infusion_attributes;
DROP TABLE gear_infusion_ids;
DROP TABLE gear_slots;
DROP TABLE IF EXISTS stance_context_archive;
DROP TABLE IF EXISTS stance_context_state;
DROP TABLE utility_skills;
DROP TABLE skill_bars;
DROP TABLE build_choices;
DROP TABLE build_traits;
DROP TABLE build_specializations;
DROP TABLE component_payloads;
DROP TABLE components;
DROP TABLE library_state;
)SQL");
        UpgradeSchema(db_,5);
        UpgradeSchema(db_,6);
        UpgradeSchema(db_,7);
        UpgradeSchema(db_,8);
        UpgradeSchema(db_,9);
        UpgradeSchema(db_,10);
        UpgradeSchema(db_,11);
        UpgradeSchema(db_,12);
        db_.Exec("PRAGMA user_version=12");
        Snapshot empty;
        CommitUnlocked(empty,after);
        Run(db_,"UPDATE library_state SET revision=? WHERE singleton=1",{before.revision+(graphChanged?1:0)});
        const auto actual=ReadUnlocked();
        if(!ExactContent(Composable::ToJson(actual.loadouts),Composable::ToJson(after.loadouts))||
           actual.fashion.size()!=after.fashion.size())
            throw Database::Error(SQLITE_CONSTRAINT,"Library schema round-trip failed");
        for(size_t i=0;i<after.fashion.size();++i)
            if(!ExactContent(Fashion::ToJson(actual.fashion[i]),Fashion::ToJson(after.fashion[i])))
                throw Database::Error(SQLITE_CONSTRAINT,"Fashion schema round-trip failed");
        db_.Verify();tx.Commit();
    } catch(...) {db_.Exec("PRAGMA foreign_keys=ON");throw;}
    db_.Exec("PRAGMA foreign_keys=ON");
    if(db_.Scalar("PRAGMA foreign_keys")!=1)
        throw Database::Error(SQLITE_ERROR,"Foreign key enforcement unavailable");
}
std::vector<Match> Repository::ExactMatches(const std::string& kind,const Json& data) {
    if(!Composable::IsKind(kind)||!data.is_object())
        throw Database::Error(SQLITE_MISUSE,"Invalid component match request");
    auto q=db_.Prepare("SELECT c.id,c.name,(SELECT count(*) FROM loadout_components r "
        "WHERE r.kind=c.kind AND r.component_id=c.id)+(SELECT count(*) FROM equipment_set_components r "
        "WHERE r.kind=c.kind AND r.component_id=c.id) FROM components c "
        "WHERE c.kind=? AND c.fingerprint=? ORDER BY c.ordinal,c.id");
    BindKeys(q,{kind,fingerprint_(data)});
    std::vector<Match> result;
    while(q.Step()) {
        auto id=q.Text(0);
        if(ExactContent(ReadPayload(db_,kind,id),data))
            result.push_back({id,q.Text(1),q.Integer(2)});
    }
    return result;
}
std::vector<std::string> Repository::Users(const std::string& kind,const std::string& id) {
    auto q=db_.Prepare("SELECT l.id FROM loadout_components r JOIN loadouts l ON l.id=r.loadout_id "
        "WHERE r.kind=? AND r.component_id=? ORDER BY l.ordinal,l.id");
    BindKeys(q,{kind,id});std::vector<std::string> users;
    while(q.Step())users.push_back(q.Text(0));
    auto sets=db_.Prepare("SELECT s.id FROM equipment_set_components r JOIN equipment_sets s ON s.id=r.set_id "
        "WHERE r.kind=? AND r.component_id=? ORDER BY s.ordinal,s.id");
    BindKeys(sets,{kind,id});
    while(sets.Step())users.push_back(sets.Text(0));
    return users;
}

} // namespace AlterEgo::NativeLibrary
