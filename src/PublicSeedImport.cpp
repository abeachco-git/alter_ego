#include "PublicSeedImport.h"
#include "PublicSeedValidation.h"

namespace AlterEgo::PublicSeed {
namespace {
struct Column {const char* name;const char* type;int key=0;};

// All names/projections below are compiled into the client. No SQL is taken
// from the input, and a view or generated column cannot impersonate a field.
bool OrdinaryTable(Database::Connection& db,const char* table){
    auto q=db.Prepare("SELECT type,strict FROM pragma_table_list WHERE schema='main' AND name=?");
    q.Bind(1,std::string(table));
    return q.Step()&&q.Text(0)=="table"&&q.Integer(1)==1&&!q.Step();
}
bool Projection(Database::Connection& db,const char* table,std::initializer_list<Column> required){
    if(!OrdinaryTable(db,table))return false;
    auto q=db.Prepare("SELECT name,type,pk,hidden FROM pragma_table_xinfo(?, 'main')");
    q.Bind(1,std::string(table));
    size_t matched=0;
    while(q.Step()){
        auto name=q.Text(0);
        auto field=std::find_if(required.begin(),required.end(),[&](const Column& c){return name==c.name;});
        if(field==required.end()){if(q.Integer(2)!=0)return false;continue;}
        if(q.Text(1)!=field->type||q.Integer(2)!=field->key||q.Integer(3)!=0)return false;
        ++matched;
    }
    return matched==required.size();
}
bool ItemsV1(Database::Connection& db,int64_t version){
    // Published Rev 1 databases predate per-dataset revision declarations.
    // Future containers may declare the same representation explicitly.
    auto revision=db.Prepare("SELECT count(*) FROM sqlite_schema WHERE name='public_seed_dataset_revisions'");
    RequireSeed(revision.Step(),"Missing revision schema result");
    const auto declared=revision.Integer(0);
    if(revision.Step())throw std::runtime_error("Unexpected revision schema result");
    if(declared){
        if(!Projection(db,"public_seed_dataset_revisions",{{"dataset","TEXT",1},{"revision","INTEGER"}}))return false;
        auto row=db.Prepare("SELECT revision FROM public_seed_dataset_revisions WHERE dataset='item_details'");
        if(!row.Step()||row.IsNull(0)||row.Integer(0)!=1||row.Step())return false;
    }else if(version!=1)return false;
    return Projection(db,"reference_items",{
        {"id","INTEGER",1},{"name","TEXT"},{"icon","TEXT"},{"rarity","TEXT"},
        {"type","TEXT"},{"description","TEXT"},{"chat_link","TEXT"},{"default_skin","INTEGER"},
        {"details","TEXT"},{"complete","INTEGER"},{"verified_at","INTEGER"},{"optional_metadata","TEXT"}})
        &&Projection(db,"native_item_flags",{{"item_id","INTEGER",1},{"account_bound","INTEGER"},{"soulbound","INTEGER"},{"bind_on_use","INTEGER"}})
        &&Projection(db,"reference_record_watermarks",{{"dataset","TEXT",1},{"id","INTEGER",2},{"request_at","INTEGER"}});
}
void CheckContainer(Database::Connection& db){
    RequireSeed(db.Scalar("PRAGMA application_id")==Cache::kPublicApplicationId
        &&db.Scalar("PRAGMA user_version")>0,"Foreign seed identity");
    auto journal=db.Prepare("PRAGMA journal_mode");
    RequireSeed(journal.Step()&&journal.Text(0)=="delete"&&!journal.Step(),"Seed must be standalone DELETE journal");
    // Unknown ordinary tables and indexes may be ignored. Executable schema
    // objects and virtual/shadow tables are not supported by this boundary.
    RequireSeed(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE type NOT IN ('table','index')")==0,"Unsupported seed schema object");
    RequireSeed(db.Scalar("SELECT count(*) FROM pragma_table_list WHERE schema='main' AND type NOT IN ('table')")==0,"Unsupported seed table kind");
    db.Verify();
}
}
ItemImportReport ImportItemDetails(Database::Connection& destination,
    const std::filesystem::path& stagedSource,const SeedCancellation& cancel){
    cancel.Checkpoint();
    RequireSeed(RegularSeedFile(stagedSource,MaxSeedDatabaseBytes),"Invalid seed file");
    RequireStandaloneSeedFile(stagedSource);
    const auto bytes=std::filesystem::file_size(stagedSource);
    const auto digest=DigestFile(stagedSource,bytes,MaxSeedDatabaseBytes,cancel);
    Database::Connection source(stagedSource.u8string(),Database::Connection::OpenMode::ReadOnly);
    source.BoundUntrustedRead(std::chrono::seconds(90),cancel.cancelled,cancel.context);
    Database::Transaction read(source,Database::Transaction::Mode::Read);
    CheckContainer(source);
    ItemImportReport report;
    if(!ItemsV1(source,source.Scalar("PRAGMA user_version")))return report;
    report.supported=true;
    RequireSeed(source.Scalar("SELECT count(*) FROM reference_items")<=static_cast<int64_t>(MaxItems),"Item count exceeds seed limit");
    RequireSeed(destination.Scalar("PRAGMA application_id")==Cache::kPublicApplicationId
        &&destination.Scalar("PRAGMA user_version")==Cache::kPublicSchemaVersion,"Foreign destination identity");
    Database::Transaction write(destination);
    {
        auto q=source.Prepare(R"SQL(
SELECT i.id,i.name,i.icon,i.rarity,i.type,i.description,i.chat_link,i.default_skin,
       i.details,i.verified_at,i.optional_metadata,f.account_bound,f.soulbound,f.bind_on_use,w.request_at
FROM reference_items i
LEFT JOIN native_item_flags f ON f.item_id=i.id
LEFT JOIN reference_record_watermarks w ON w.dataset='native_item_flags' AND w.id=i.id
WHERE i.complete=1 ORDER BY i.id
)SQL");
        auto previous=destination.Prepare("SELECT complete FROM reference_items WHERE id=?");
        Json batch=Json::array();
        Cache::ItemRequestStamps stamps;
        std::set<uint32_t> existing;
        int64_t newest=0;
        const auto maximum=Cache::ReferenceSnapshotTime()+60000000;
        auto flush=[&]{
            if(batch.empty())return;
            Json accepted=Json::array();
            Cache::StoreItemSnapshot(destination,Cache::ItemDataset::Details,batch,newest,&stamps,&accepted,
                Cache::ItemWriteOrigin::SeedImport);
            for(const auto& row:accepted){
                if(existing.count(PublicCatalog::ItemIdentity(row)))++report.updated;
                else ++report.inserted;
            }
            report.retained+=batch.size()-accepted.size();
            batch=Json::array();stamps.clear();existing.clear();newest=0;
        };
        while(q.Step()){
            cancel.Checkpoint();
            Json row;
            uint32_t id=0;int64_t stamp=0;
            try{
                for(int i:{0,1,2,3,4,5,6,7,9,10,11,12,13,14})
                    RequireSeed(!q.IsNull(i),"Missing item source evidence");
                id=PublicCatalog::Id(Json(q.Integer(0)));stamp=q.Integer(9);
                RequireSeed(stamp>0&&stamp<=maximum&&q.Integer(14)==stamp,"Invalid item timestamp");
                row={{"id",id},{"name",q.Text(1)},{"icon",q.Text(2)},{"rarity",q.Text(3)},
                     {"type",q.Text(4)},{"description",q.Text(5)},{"chat_link",q.Text(6)},
                     {"default_skin",Cache::ReferenceId(Json(q.Integer(7)))}};
                if(!q.IsNull(8))row["details"]=Untrusted::Parse(q.Text(8),Untrusted::PublicApi);
                const auto extras=Untrusted::Parse(q.Text(10),Untrusted::PublicApi);
                RequireSeed(extras.is_object()&&extras==ReferenceExtras::ProjectItem(extras),"Invalid item extras");
                const auto flags=NativeInventory::ParseFlags(extras.at("flags"));
                RequireSeed(q.Integer(11)==int(flags.accountBound)&&q.Integer(12)==int(flags.soulbound)
                    &&q.Integer(13)==int(flags.bindOnUse),"Inconsistent item flags");
                ReferenceExtras::Merge(row,extras);
                auto normalized=PublicCatalog::NormalizeItems(Json::array({row}),{id},true);
                RequireSeed(normalized.rows.size()==1,"Invalid item observation");
            }catch(const Database::Error&){throw;}
            catch(const std::runtime_error&){++report.rejected;continue;}
            catch(const Json::exception&){++report.rejected;continue;}
            previous.Bind(1,id);
            if(previous.Step())existing.insert(id);
            previous.Reset();
            stamps.emplace(id,stamp);newest=std::max(newest,stamp);
            batch.push_back(std::move(row));
            if(batch.size()>=BatchLimit)flush();
        }
        flush();
    }
    // Do not publish any changes if cancellation or source replacement is
    // detected. Import does not change index/Commerce coverage or retry state.
    cancel.Checkpoint();
    RequireStandaloneSeedFile(stagedSource);
    RequireSeed(RegularSeedFile(stagedSource,MaxSeedDatabaseBytes)
        &&DigestFile(stagedSource,bytes,MaxSeedDatabaseBytes,cancel)==digest,"Seed changed during import");
    read.Commit();
    cancel.Checkpoint();write.Commit();
    return report;
}
}
