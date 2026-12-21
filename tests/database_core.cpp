#include "../src/InfusionMatchCore.h"
#include "../src/EquipmentCaptureCore.h"
#include <set>
#include "BoundedWait.h"
#include "ScratchDirectory.h"
#include "../src/PublicCatalogCache.h"
#include "../src/AdditionalCatalogStore.h"
#include "../src/AdditionalCatalogAcquisition.h"
#include "../src/WikiEventCache.h"
#include "../src/WikiEventRuntime.h"
#include "../src/VaultObjectiveFacts.h"
#include "../src/WikiRotationCore.h"
#include "../src/ClearsRotation.h"
#include "../src/FractalScales.h"
#include "../src/WikiPreviewStore.h"
#include "../src/WikiMetadataCache.h"
#include "../src/WikiAcquisition.h"
#include "../src/Database.h"
#include "../src/SettingsStore.h"
#include "../src/StatisticsMosaic.h"
#include "LegacyMosaicSettings.h"
#include "../src/ExternalResourceSafety.h"
#include "../src/CacheDatabase.h"
#include "../src/AchievementCatalogCache.h"
#include "../src/AchievementDefinitionOwner.h"
#include "../src/ReferenceObservation.h"
#include "../src/ProfessionMetadataCore.h"
#include "../src/WeaponSkillResolution.h"
#include "../src/ItemMetadataOwner.h"
#include "../src/PublicCurrencyOwner.h"
#include <thread>
#include <atomic>
#include "../src/SkinDataCache.h"
#include "../src/CommerceCache.h"
#include "../src/MarketStore.h"
#include "../src/CommercePriceCore.h"
#include "../src/ReferenceMetadataCache.h"
#include "../src/ItemMetadataCache.h"
#include "../src/CacheDiagnostics.h"
#include "../src/CacheMaintenance.h"
#include "../src/CharacterCache.h"
#include "../src/InfusionTotalsCore.h"
#include "../src/PrivateObservations.h"
#include "../src/CharacterMeasurements.h"
#include "../src/LiveConfigurationStore.h"
#include "../src/LiveConfiguration.h"
#include "../src/LiveConfigurationPersistence.h"
#include "../src/PublicReferenceTypes.h"
#include "../src/LiveStorageStore.h"
#include "../src/LiveMaterialsStore.h"
#include "../src/LiveArmoryStore.h"
#include "../src/PrivateAccountAcquisition.h"
#include "../src/CharacterToolsCore.h"
#include "../src/CompletionCache.h"
#include "../src/NativeLibraryStore.h"
#include "../src/NativeInventoryStore.h"
#include "../src/CharacterIdentityStore.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>

namespace DB = AlterEgo::Database;
namespace {
using Scratch=TestSupport::ScratchDirectory;
void Upgrade(DB::Connection& db, int version) {
    if (version == 1) {
        db.Exec("CREATE TABLE parent(id INTEGER PRIMARY KEY, name TEXT NOT NULL);"
                "CREATE TABLE child(id INTEGER PRIMARY KEY, parent INTEGER NOT NULL "
                "REFERENCES parent(id));");
    } else if (version == 2) {
        db.Exec("CREATE INDEX child_parent ON child(parent)");
    } else {
        throw std::runtime_error("Unexpected migration");
    }
}
}

int case_database_core(int, char**) {
    {
        namespace C=AlterEgo::Cache;
        namespace N=AlterEgo::NativeInventory;
        namespace I=AlterEgo::CharacterIdentity;
        namespace S=AlterEgo::Storage;
        Scratch temp("live-armory-schema");
        const auto path=(temp.dir/"armory.db").u8string();
        {
            DB::Connection db(path,DB::Connection::OpenMode::Create);
            DB::Migrate(db,S::Rev1::AccountCacheApplicationId,23,C::UpgradeAccountCacheSchema);
            db.Exec("INSERT INTO cache_character_identity_state VALUES('A',1);"
                "INSERT INTO cache_character_bindings VALUES('A','Hero',1,'2021-02-03T04:05:06Z','Ranger','Human',1);");
        }
        C::AccountCacheConnection db(path,DB::Connection::OpenMode::Existing);
        const auto evidence=I::Normalize({"2021-02-03T04:05:06Z","Ranger","Human"});assert(evidence);
        const I::Address address{"A","Hero",{1,*evidence,1},1};
        auto capture=[&](int64_t stamp,GWL_Status status,std::vector<GWL_ArmoryRow> rows){
            DB::Transaction tx(db);
            if(!C::LiveArmoryStore::Store(db,address,stamp,status,rows))return false;
            tx.Commit();return true;
        };
        assert(capture(100,GWL_OK,{{10,0,{GWL_VALUE_KNOWN,3}},{20,0,{GWL_VALUE_KNOWN,0}}}));
        assert(capture(200,GWL_PARTIAL,{{10,0,{}},{30,0,{GWL_VALUE_KNOWN,7}}}));
        std::map<std::string,N::ArmorySnapshot> snapshots;
        C::LiveArmoryStore::Read(db,snapshots);
        const auto& partial=snapshots.at("A");
        assert(partial.latestUs==200&&partial.completeUs==100&&partial.members.size()==3&&!partial.CompleteQuantities());
        assert(partial.members.at(10).row.slot.count==3&&partial.members.at(10).quantityUs==100&&partial.members.at(10).memberUs==200);
        assert(partial.members.at(20).row.slot.count==0&&partial.members.at(20).quantityUs==100);
        assert(!capture(199,GWL_OK,{{30,0,{GWL_VALUE_KNOWN,2}}}));
        assert(!capture(201,GWL_OK,{}));
        assert(capture(300,GWL_OK,{{10,0,{GWL_VALUE_KNOWN,0}},{40,0,{}}}));
        snapshots.clear();C::LiveArmoryStore::Read(db,snapshots);
        const auto& complete=snapshots.at("A");
        assert(complete.completeUs==300&&complete.members.size()==2&&!complete.members.count(20)&&!complete.members.count(30));
        assert(complete.members.at(10).row.slot.count==0&&complete.members.at(10).quantityUs==300);
        assert(complete.members.at(40).quantityUs==0&&!complete.CompleteQuantities());
        assert(capture(400,GWL_OK,{{40,0,{GWL_VALUE_KNOWN,5}}}));
        snapshots.clear();C::LiveArmoryStore::Read(db,snapshots);
        assert(snapshots.at("A").CompleteQuantities()&&snapshots.at("A").members.at(40).row.slot.count==5);
    }

    {
        // Production dependency index versus the former ordered scan.
        // Full bounded dye coordinates, sorted as the durable query returns.
        namespace LC=AlterEgo::Cache::LiveConfigurationStore;
        using Index=AlterEgo::Live::Configuration::Persistence::DyeHistoryDependencies;
        std::vector<LC::Retained> history;
        for(int k=static_cast<int>(LC::Kind::Item);k<=static_cast<int>(LC::Kind::Dye4);++k){
            const auto kind=static_cast<LC::Kind>(k);
            if(kind!=LC::Kind::Item&&kind!=LC::Kind::Skin&&!LC::DyeKind(kind))continue;
            for(int tab=1;tab<=static_cast<int>(GWL_MAX_TEMPLATES);++tab)
                for(int pos=static_cast<int>(GWL_EQUIP_HELM_AQUATIC);pos<=static_cast<int>(GWL_EQUIP_SHOULDERS);++pos){
                    LC::Field f{kind,tab,pos,51,1,{9002}};
                    if(kind==LC::Kind::Item){f.dependency=0;f.values[0]=51;}
                    else if(LC::DyeKind(kind)){f.count=3;f.values={9002,2,42,0};}
                    assert(LC::Valid(f));history.push_back({f,200,100});
                }
        }
        size_t comparisons=0;
        const auto reference=[&](LC::Kind kind,const LC::Retained& dye){
            const auto it=std::find_if(history.begin(),history.end(),[&](const auto& v){
                ++comparisons;
                return v.field.kind==kind&&v.field.tab==dye.field.tab&&v.field.position==dye.field.position&&
                    LC::Valid(v.field)&&v.observedUs>=dye.observedUs;
            });
            return it==history.end()?static_cast<const LC::Retained*>(nullptr):&*it;
        };
        const auto start=std::chrono::steady_clock::now();
        std::vector<const LC::Retained*> expected;
        for(const auto& dye:history)if(LC::DyeKind(dye.field.kind)){
            expected.push_back(reference(LC::Kind::Item,dye));
            expected.push_back(reference(LC::Kind::Skin,dye));
        }
        const auto middle=std::chrono::steady_clock::now();
        const Index index(history);
        size_t n=0;
        for(const auto& dye:history)if(LC::DyeKind(dye.field.kind)){
            assert(index.Find(LC::Kind::Item,dye)==expected[n++]);
            assert(index.Find(LC::Kind::Skin,dye)==expected[n++]);
        }
        const auto end=std::chrono::steady_clock::now();
        assert(history.size()==768&&n==1024&&comparisons==131584);
        std::printf("D10.2 dye dependency fixture: rows=%zu lookups=%zu old_row_comparisons=%zu old_us=%lld indexed_us=%lld\n",
            history.size(),n,comparisons,
            static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(middle-start).count()),
            static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(end-middle).count()));
        // Missing, malformed, older and duplicate coordinates must preserve
        // the original ordered search and watermark, not pick a newer key.
        auto dye=history.back();dye.observedUs=201;
        assert(!index.Find(LC::Kind::Item,dye)&&!index.Find(LC::Kind::Skin,dye));
        dye.field.position=0;assert(!index.Find(LC::Kind::Item,dye));
        const LC::Retained validDye=history.back();
        auto prior=history[127];prior.observedUs=199;
        auto later=history[127];later.observedUs=201;
        std::vector<LC::Retained> duplicates{prior,later,history[127]};
        const Index exceptional(duplicates);
        assert(exceptional.Find(LC::Kind::Item,validDye)==&duplicates[1]);
        assert(!exceptional.Find(LC::Kind::Skin,validDye));
    }
    {
        namespace R=AlterEgo::WikiRotations;
        namespace Q=AlterEgo::WikiAcquisition;
        Scratch tmp("wiki-rotations");
        AlterEgo::Cache::WikiCacheConnection db(tmp.path("wiki.db"),DB::Connection::OpenMode::Create);
        const auto& baseline=R::Embedded();const auto now=std::max(baseline.raid.observed,baseline.fractals.observed)+100;
        {DB::Transaction tx(db);assert(R::MergeRaid(db,baseline.raid,Q::Qualification::Complete,now));
         assert(R::MergeFractals(db,baseline.fractals,Q::Qualification::Complete,now));tx.Commit();}
        auto raid=R::ReadRaid(db,now);auto fractals=R::ReadFractals(db,now);
        assert(raid&&fractals&&raid->names==baseline.raid.names&&fractals->scales==baseline.fractals.scales);
        auto bad=*raid;bad.observed=now;bad.names[0][6]="Broken repeat";
        auto wrong=*fractals;wrong.observed=now;wrong.sets[0].recNames[0]="Wrong";
        {DB::Transaction tx(db);assert(!R::MergeRaid(db,bad,Q::Qualification::Complete,now));
         assert(!R::MergeFractals(db,wrong,Q::Qualification::Complete,now));
         assert(!R::MergeFractals(db,*fractals,Q::Qualification::Partial,now));tx.Commit();}
        assert(R::ReadRaid(db,now)->observed==raid->observed&&R::ReadFractals(db,now)->observed==fractals->observed);
        auto candidate=*raid;candidate.embedded=false;candidate.revision=10;candidate.observed=now;
        candidate.anchorUtc=now-now%86400;candidate.anchorObserved=candidate.anchorUtc+60;
        candidate.anchorSet=3;
        std::vector<std::string> members;for(const auto& c:candidate.names)members.push_back(c[3]);
        {DB::Transaction tx(db);assert(!R::MergeRaid(db,candidate,Q::Qualification::Complete,now,{"Wrong"}));
         assert(R::MergeRaid(db,candidate,Q::Qualification::Complete,now,members));tx.Commit();}
        auto stored=R::ReadRaid(db,now);assert(stored&&stored->anchorSet==3);
        R::Publish(*stored,*fractals);
        {R::ReadScope held;assert(ClearsRotation::BountySet(candidate.anchorUtc)==3);
         R::Publish(baseline.raid,baseline.fractals);
         assert(ClearsRotation::BountySet(candidate.anchorUtc)==3);}
        {R::ReadScope held;assert(ClearsRotation::BountySet(ClearsRotation::kAnchorUtc)==1);}
        auto gated=*fractals;gated.embedded=false;gated.observed=now;gated.dailyRevision=1;gated.recommendedRevision=2;gated.scalesRevision=3;
        {DB::Transaction tx(db);assert(!R::MergeFractals(db,gated,Q::Qualification::Complete,now));tx.Commit();}
    }

    {
        namespace V=AlterEgo::VaultObjectiveFacts;
        namespace Q=AlterEgo::WikiAcquisition;
        Scratch tmp("vault-reference");
        AlterEgo::Cache::WikiCacheConnection db(tmp.path("wiki.db"),DB::Connection::OpenMode::Create);
        const auto now=V::EmbeddedVerifiedAt+100;
        {DB::Transaction tx(db);V::Merge(db,V::Embedded(),Q::Qualification::Partial,now);tx.Commit();}
        auto original=V::Read(db,now);
        assert(original.size()==V::Embedded().size());
        V::Observation castora{0,"PvE","Defeat 10 Enemies in the Castora Region",10,"Visions of Eternity",276,now-2,1,false};
        V::Observation janthir{0,"PvE","Defeat 10 Enemies in the Janthir Region",10,"Janthir Wilds",276,now-1,1,false};
        {DB::Transaction tx(db);V::Merge(db,{castora,janthir},Q::Qualification::Partial,now);tx.Commit();}
        auto rows=V::Read(db,now);
        assert(V::Description(rows,0,"PvE",castora.title,10,276)=="Requires the Visions of Eternity expansion.");
        assert(V::Description(rows,0,"PvE",janthir.title,10,276)=="Requires the Janthir Wilds expansion.");
        assert(V::Description(rows,1,"PvE",janthir.title,10,276).empty());
        janthir.expansion="";janthir.observed=now;
        {DB::Transaction tx(db);V::Merge(db,{janthir},Q::Qualification::Partial,now);tx.Commit();}
        assert(V::Description(V::Read(db,now),0,"PvE",janthir.title,10,276)=="Requires the Janthir Wilds expansion.");
        assert(db.Scalar("SELECT observed_at FROM wiki_vault_fact WHERE title LIKE '%Janthir%' AND source_id=276")==now-1);
        V::Publish(rows);auto held=V::Get();V::Publish(original);
        assert(V::Description(*held,0,"PvE",janthir.title,10,276)=="Requires the Janthir Wilds expansion.");
        V::Publish(V::Embedded());
    }

    {
        namespace T=DB::Timing;
        (void)T::Drain();
        DB::RepositoryWorker<int> worker("Private");
        worker.Call([](auto& state){state=std::make_unique<int>(7);});
        (void)T::Drain(); // existing startup timing
        worker.Call([](auto&){});assert(T::Drain().count==0);
        std::recursive_mutex gate;
        {
            T::PersistenceTrace trace;
            {T::PersistenceTrace disabled(false);assert(!T::persistenceTrace);}
            assert(T::persistenceTrace);
            T::TimedLock lock(gate,"Private","fixture gate wait","fixture gate hold");
            assert(worker.Call([](auto& state){return *state;})==7);
        }
        assert(!T::persistenceTrace);
        const auto sample=T::Drain();assert(sample.count==4&&!sample.dropped);
        std::set<std::string> phases;
        for(size_t i=0;i<sample.count;++i){
            const auto& event=sample.events[i];assert(event.success&&event.microseconds>=0);
            phases.insert(event.phase);
        }
        assert(phases.count("persistence repository execution")&&phases.count("persistence caller round trip")&&
               phases.count("fixture gate wait")&&phases.count("fixture gate hold"));
        bool failed=false;
        try{T::PersistenceTrace trace;worker.Call([](auto&){throw 17;});}catch(int value){failed=value==17;}
        assert(failed&&!T::persistenceTrace);
        const auto errors=T::Drain();assert(errors.count==2&&!errors.events[0].success&&!errors.events[1].success);
        worker.Call([](auto&){});assert(T::Drain().count==0);
    }
    {
        // Exercise the common void completion path with owned noncopyable
        // results/callables, simultaneous callers and non-std exceptions.
        std::thread::id destroyed,ownerId;
        struct Resource {
            std::thread::id& destroyed;
            int count=0;
            explicit Resource(std::thread::id& id):destroyed(id){}
            ~Resource(){destroyed=std::this_thread::get_id();}
        };
        {
            DB::RepositoryWorker<Resource> worker;
            ownerId=worker.Call([&](auto& state){
                state=std::make_unique<Resource>(destroyed);
                return std::this_thread::get_id();
            });
            assert(ownerId!=std::this_thread::get_id());
            auto owned=worker.Call([value=std::make_unique<int>(41),ownerId](auto& state) mutable{
                assert(state&&std::this_thread::get_id()==ownerId);
                ++*value;return std::move(value);
            });
            assert(owned&&*owned==42);
            bool failed=false;
            try{worker.Call([](auto&){throw 17;});}
            catch(int value){failed=value==17;}
            assert(failed);
            std::vector<std::thread> callers;
            for(int i=0;i<4;++i)callers.emplace_back([&]{
                for(int n=0;n<64;++n)worker.Call([&](auto& state){
                    assert(std::this_thread::get_id()==ownerId);
                    ++state->count;
                });
            });
            for(auto& caller:callers)caller.join();
            assert(worker.Call([](auto& state){return state->count;})==256);
            DB::RepositoryWorker<int> other;
            assert(worker.Call([&](auto&){
                bool same=false,cross=false,gate=false;
                try{worker.Call([](auto&){});}catch(const std::logic_error&){same=true;}
                try{other.Call([](auto&){});}catch(const std::logic_error&){cross=true;}
                try{(void)AlterEgo::Cache::AccountCacheMutex();}catch(const std::logic_error&){gate=true;}
                return same&&cross&&gate;
            }));
            assert(other.Call([](auto& state){state=std::make_unique<int>(7);return *state;})==7);
            assert(destroyed==std::thread::id{});
        }
        assert(destroyed==ownerId);
    }
    {
        Scratch scratch;
        const auto path=scratch.path("sync.db");
        using M=DB::Connection::OpenMode;
        using J=DB::Connection::JournalMode;
        using S=DB::Connection::SyncMode;
        bool rejected=false;
        try{DB::Connection db(path,M::Create,std::nullopt,J::Delete,S::Normal);}
        catch(const DB::Error&){rejected=true;}
        assert(rejected&&!std::filesystem::exists(path));
        // An expected owner must not create a dangling symlink target or
        // follow a non-regular sidecar. Windows test hosts may disallow symlinks.
        const auto link=scratch.dir/"dangling.db",target=scratch.dir/"target.db";
        std::error_code ec;std::filesystem::create_symlink(target,link,ec);
        if(!ec){
            bool blocked=false;
            try{DB::Connection db(link.u8string(),M::Create,DB::Connection::ExpectedSchema{1234,1});}
            catch(const DB::Error&){blocked=true;}
            assert(blocked&&!std::filesystem::exists(target)&&std::filesystem::is_symlink(link));
        }
        auto sidecar=std::filesystem::u8path(path);sidecar+="-wal";
        std::filesystem::create_directory(sidecar);
        bool blocked=false;
        try{DB::Connection db(path,M::Create,DB::Connection::ExpectedSchema{1234,1});}
        catch(const DB::Error&){blocked=true;}
        assert(blocked&&!std::filesystem::exists(path));std::filesystem::remove(sidecar);
        {DB::Connection db(path,M::Create,std::nullopt,J::Wal);
         assert(db.Scalar("PRAGMA synchronous")==2);
         db.Exec("CREATE TABLE marker(id INTEGER PRIMARY KEY);INSERT INTO marker VALUES(1)");}
        {DB::Connection db(path,M::Existing,std::nullopt,J::Wal,S::Normal);
         assert(db.Scalar("PRAGMA synchronous")==1&&db.Scalar("SELECT count(*) FROM marker")==1);
         {DB::Transaction tx(db);db.Exec("INSERT INTO marker VALUES(2)");}
         assert(db.Scalar("SELECT count(*) FROM marker")==1);
         db.Exec("INSERT INTO marker VALUES(3)");assert(db.Checkpoint());}
        {DB::Connection db(path,M::Existing,std::nullopt,J::Wal);
         assert(db.Scalar("PRAGMA synchronous")==2&&db.Scalar("SELECT count(*) FROM marker")==2);}
        {DB::Connection staging(scratch.path("recovery.db"),M::Create);
         assert(staging.Scalar("PRAGMA synchronous")==2);}
    }
    {
        namespace C=AlterEgo::Cache;
        Scratch scratch;
        const auto path=AlterEgo::Storage::Paths(scratch.dir.u8string()).AccountCache();
        DB::ConnectionOwner<C::AccountCacheConnection> owner;
        assert(owner.Reserve());
        bool reserved=false;
        try{owner.Call(path,DB::Connection::OpenMode::Create,[](DB::Connection&){});}catch(const DB::Error&){reserved=true;}
        assert(reserved&&!std::filesystem::exists(path));
        assert(owner.Start(path));
        assert(!owner.Reserve());
        assert(!std::filesystem::exists(path));
        std::filesystem::create_directories(path.parent_path());
        const auto id=owner.Call(path,DB::Connection::OpenMode::Create,[](DB::Connection& db){
            assert(db.Scalar("PRAGMA synchronous")==1);
            db.Exec("INSERT INTO achievement_snapshots(account,fetched_at) VALUES('account',10)");
            return std::this_thread::get_id();
        });
        assert(id!=std::this_thread::get_id());
        std::thread second([&]{
            assert(owner.Call(path,DB::Connection::OpenMode::Existing,[](DB::Connection& db){
                assert(db.Scalar("SELECT fetched_at FROM achievement_snapshots")==10);
                return std::this_thread::get_id();
            })==id);
        });second.join();
        bool failed=false;
        try{
            owner.Call(path,DB::Connection::OpenMode::Existing,[](DB::Connection& db){
                DB::Transaction tx(db);db.Exec("DELETE FROM achievement_snapshots");
                throw std::runtime_error("injected rollback");
            });
        }catch(const std::runtime_error&){failed=true;}
        assert(failed);
        assert(owner.Call(path,DB::Connection::OpenMode::Existing,[](DB::Connection& db){
            return db.Scalar("SELECT fetched_at FROM achievement_snapshots");
        })==10);
        assert(owner.Call(path,DB::Connection::OpenMode::Existing,[&](DB::Connection&){
            try{owner.Call(path,DB::Connection::OpenMode::Existing,[](DB::Connection&){});}
            catch(const std::logic_error&){return true;}
            return false;
        }));
        // A command that returns normally with an open transaction is not
        // a successful publication. The owner retires the connection, rolls
        // back, and revalidates before the next admitted command.
        bool leaked=false;
        try{owner.Call(path,DB::Connection::OpenMode::Existing,[](DB::Connection& db){
            db.Exec("BEGIN IMMEDIATE; DELETE FROM achievement_snapshots");
        });}catch(const DB::Error&){leaked=true;}
        assert(leaked);
        assert(owner.Call(path,DB::Connection::OpenMode::Existing,[](DB::Connection& db){
            return db.Scalar("SELECT fetched_at FROM achievement_snapshots");
        })==10);
        assert(owner.Call(path,DB::Connection::OpenMode::Existing,[](DB::Connection& db){
            DB::Transaction tx(db);bool refused=false;
            try{(void)db.Checkpoint();}catch(const DB::Error&){refused=true;}
            return refused;
        }));
        bool wrongPath=false;
        try{owner.Call(scratch.dir/"other.db",DB::Connection::OpenMode::Create,[](DB::Connection&){});}
        catch(...){wrongPath=true;}
        assert(wrongPath&&!std::filesystem::exists(scratch.dir/"other.db"));
        assert(owner.Close());
        bool closed=false;
        try{owner.Call(path,DB::Connection::OpenMode::Existing,[](DB::Connection&){});}catch(...){closed=true;}
        assert(closed);
        assert(owner.Start(path));
        assert(owner.Call(path,DB::Connection::OpenMode::Existing,[](DB::Connection& db){
            return db.Scalar("SELECT fetched_at FROM achievement_snapshots");
        })==10);
        assert(owner.Close());
    }
    {
        namespace I=AlterEgo::ItemMetadata;
        namespace R=AlterEgo::RefreshEngine;
        namespace B=AlterEgo::Background;
        using J=nlohmann::json;
        assert(B::Workers().Open());
        R::ResetMetadata();
        // Bootstrap scans and normal demand join the same raw observation;
        // only upgrades and ordinary records requested by a detail consumer
        // become durable. Full discovery alone retains its original scope.
        auto catalog=I::Admit({1,2,3},I::Demand::InitialDiscovery,true);
        auto details=I::Admit({1},I::Demand::Details,false);
        auto inventory=I::Admit({1,2},I::Demand::Inventory,false);
        assert(catalog->owned.size()==3&&details->owned.empty()&&inventory->owned.empty());
        int requests=0;std::set<uint32_t> persisted,aliases;
        auto send=[&](const std::string& path){
            assert(path=="/v2/items?ids=1,2,3");++requests;
            return Skinventory::HttpResponse{200,R"([{"id":1,"name":"Armor","type":"Armor","level":80,"restrictions":["Human"],"default_skin":7,"flags":[]},{"id":2,"name":"Material","type":"CraftingMaterial","flags":[]},{"id":3,"name":"Other","type":"CraftingMaterial"}])",true};
        };
        auto save=[&](const J& rows,int64_t stamp,J& accepted){
            assert(stamp>0);for(const auto& row:rows)persisted.insert(row.at("id").get<uint32_t>());
            accepted=rows;return true;
        };
        auto adopt=[&](const J& rows,bool alias){if(alias)for(const auto& row:rows)aliases.insert(row.at("id").get<uint32_t>());};
        I::Fetch(*catalog,send,save,adopt);
        assert(requests==1&&persisted==std::set<uint32_t>({1,2})&&aliases==std::set<uint32_t>({1}));
        auto result=I::Await(*catalog);assert(result.rows.size()==3&&result.stamps.size()==3&&result.rows[0]["restrictions"][0]=="Human");
        assert(result.attempts==result.stamps);
        assert(I::Await(*details).stamps.at(1)==result.stamps.at(1));
        assert(I::Await(*details).attempts.at(1)==result.attempts.at(1));
        assert(I::Await(*inventory).rows.size()==2);
        assert(!R::InspectId(I::Dataset,1).pending);
        catalog.reset();details.reset();inventory.reset();
        // A detail join during commit of an upgrade batch must still be
        // persisted before release, without a second HTTP request.
        auto initial=I::Admit({4,5},I::Demand::InitialDiscovery,true);
        std::shared_ptr<I::Work> late;
        auto lateSave=[&](const J& rows,int64_t stamp,J& accepted){
            if(!late)late=I::Admit({5},I::Demand::Inventory,true);
            return save(rows,stamp,accepted);
        };
        I::Fetch(*initial,[&](const std::string&){
            ++requests;return Skinventory::HttpResponse{200,R"([{"id":4,"name":"Rune","type":"UpgradeComponent","details":{"type":"Rune"}},{"id":5,"name":"Material","type":"CraftingMaterial"}])",true};
        },lateSave,adopt);
        assert(requests==2&&late&&late->owned.empty()&&persisted.count(4)&&persisted.count(5)&&I::Await(*late).rows.size()==1);
        initial.reset();late.reset();
        auto partial=I::Admit({6,7},I::Demand::Discovery,true);
        I::Fetch(*partial,[](const std::string&){return Skinventory::HttpResponse{200,R"([{"id":6,"name":"Material","type":"CraftingMaterial"}])",true};},save,adopt);
        const auto incomplete=I::Await(*partial);assert(incomplete.rows.size()==1&&incomplete.stamps.count(6));
        assert(incomplete.attempts.size()==2&&incomplete.attempts.at(6)==incomplete.stamps.at(6)&&incomplete.attempts.at(7)==incomplete.attempts.at(6));
        bool rejected=false;try{AlterEgo::PublicCatalog::ValidateBatch(incomplete.rows,{6,7});}catch(...){rejected=true;}assert(rejected);
        partial.reset();
        auto unnamed=I::Admit({63366,63367},I::Demand::InitialDiscovery,true);
        I::Fetch(*unnamed,[](const std::string&){return Skinventory::HttpResponse{200,R"([{"id":63366,"name":"","type":"UpgradeComponent","details":{"type":"Rune"}},{"id":63367,"name":"","type":"CraftingMaterial"}])",true};},save,adopt);
        const auto unknown=I::Await(*unnamed);assert(unknown.failure.empty()&&unknown.rows.size()==2&&persisted.count(63366)&&!persisted.count(63367));
        AlterEgo::PublicCatalog::ValidateBatch(unknown.rows,{63366,63367});unnamed.reset();
        for(const auto& bad:{J{{"id",63366}},J{{"id",63366},{"name",nullptr}},J{{"id",63366},{"name",7}}}){
            assert(I::Validate({63366},J::array({bad})).empty());
        }
        const auto sample=J{{"id",63366},{"name",""},{"type","CraftingMaterial"}};
        auto good=J{{"id",63367},{"name","Good"},{"type","CraftingMaterial"}};
        assert(I::Validate({63366,63367},J::array({sample,sample,good})).size()==2);
        auto conflicting=sample;conflicting["name"]="Different";
        assert(I::Validate({63366,63367},J::array({sample,conflicting,good}))==J::array({good}));
        auto abandoned=I::Admit({8},I::Demand::Details,true);
        auto joined=I::Admit({8},I::Demand::Discovery,true);
        abandoned.reset();assert(I::Await(*joined).rows.empty()&&!R::InspectId(I::Dataset,8).pending);
        joined.reset();
        // Late cache publication between a caller's initial miss and
        // admission does not issue another request.
        auto satisfied=I::Admit({9},I::Demand::Details,false,[](uint32_t){return false;});
        assert(satisfied->owned.empty()&&satisfied->wanted.empty());satisfied.reset();
        auto invalid=I::Admit({10},I::Demand::Discovery,true);
        I::Fetch(*invalid,[](const std::string&){return Skinventory::HttpResponse{200,R"([{"id":10,"name":"A"},{"id":10,"name":"B"}])",true};},save,adopt);
        assert(I::Await(*invalid).rows.empty()&&!persisted.count(10));invalid.reset();
        auto failed=I::Admit({11},I::Demand::Details,true);
        I::Fetch(*failed,[](const std::string&){return Skinventory::HttpResponse{200,R"([{"id":11,"name":"A"}])",true};},
            [](const J&,int64_t,J&){return false;},adopt);
        assert(I::Await(*failed).rows.empty()&&R::InspectId(I::Dataset,11).retrySeconds>=AlterEgo::PublicCatalog::Retry-1);failed.reset();
        auto cooldown=I::Admit({11},I::Demand::Inventory,false);
        assert(cooldown->owned.empty());cooldown.reset();
        using HD=Skinventory::HttpDisposition;
        const auto priorRetry=R::IdRetryDeadline(I::Dataset,11);
        for(const auto& neutral:{Skinventory::HttpResponse{},Skinventory::HttpResponse{0,{},false,HD::Deferred},
                Skinventory::HttpResponse{0,{},false,HD::Cancelled},Skinventory::HttpResponse{0,{},true,HD::Cancelled}}){
            auto manual=I::Admit({11},I::Demand::Inventory,true);assert(manual->owned.size()==1);
            I::Fetch(*manual,[&](const std::string&){return neutral;},save,adopt);
            auto observed=I::Await(*manual);assert(observed.attempts.empty()&&observed.rows.empty());
            manual.reset();assert(!R::InspectId(I::Dataset,11).pending&&R::IdRetryDeadline(I::Dataset,11)==priorRetry);
        }
        auto retry=I::Admit({11},I::Demand::Inventory,true);
        I::Fetch(*retry,[](const std::string&){return Skinventory::HttpResponse{200,R"([{"id":11,"name":"Recovered","type":"CraftingMaterial"}])",true};},save,adopt);
        assert(I::Await(*retry).rows.size()==1&&I::Await(*retry).attempts.size()==1);retry.reset();
        assert(R::InspectId(I::Dataset,11).retrySeconds==0);
        R::ResetMetadata();B::Workers().RequestStop();B::Workers().JoinAll();
    }

    {
        namespace P=AlterEgo::ProfessionMetadata;
        TestSupport::ScratchDirectory fixture("ae-profession");
        const auto root=fixture.dir/"data";
        std::filesystem::create_directories(root);
        {
            AlterEgo::Cache::PublicCacheConnection db((root/"cache.db").string(),AlterEgo::Database::Connection::OpenMode::Create);
            auto raw=P::Json::parse(R"({"id":"Elementalist","code":6,"name":"Elementalist","icon":"small","icon_big":"big","specializations":[1,2],"skills_by_palette":[[100,10],[100,11],[101,11]],"weapons":{"Dagger":{"flags":["Mainhand","Offhand"],"skills":[{"id":1001,"slot":"Weapon_1","attunement":"Fire"},{"id":1002,"slot":"Weapon_1","attunement":"Water"},{"id":1003,"slot":"Weapon_3","offhand":"Pistol"}]}}})");
            raw["flags"]=P::Json::array({"NoWeaponSwap"});
            raw["skills"]=P::Json::array({{{"id",10},{"slot","Utility"},{"type","Utility"},{"source","Other"}}});
            raw["training"]=P::Json::array({{{"id",2},{"category","Skills"},{"name","Training"},
                {"track",P::Json::array({{{"cost",0},{"type","Skill"},{"skill_id",10}},{{"cost",4},{"type","Trait"},{"trait_id",11}}})}},
                {{"id",3},{"category","Specializations"},{"name","Empty"},{"track",P::Json::array()}}});
            const auto r=P::Parse("Elementalist",raw);
            assert(r.paletteToSkill.at(100)==11&&r.skillToPalette.at(11)==101&&r.ambiguousPalettes.count(100)&&r.ambiguousSkills.count(11));
            assert(r.weapons.at("Dagger").attunement_skills.at("Fire")[0]==1001&&r.weapons.at("Dagger").attunement_skills.at("Water")[0]==1002);
            assert(r.weapons.at("Dagger").dual_wield.at("Pistol")==1003);
            auto alias=raw;alias["weapons"]["Dagger"]["skills"].push_back({{"id",1004},{"slot","Weapon_1"},{"attunement","Fire"}});
            const auto projected=P::Parse("Elementalist",alias);
            using AlterEgo::WeaponSlotEvidence;
            const auto& dagger=projected.weapons.at("Dagger");
            const auto fireKey=AlterEgo::WeaponSlotKey{"Fire","",0};
            const auto fire=AlterEgo::ResolveExactWeaponSlot(dagger.slot_candidates,fireKey);
            assert(fire.evidence==WeaponSlotEvidence::Ambiguous&&fire.UniqueId()==0);
            assert((fire.candidates==std::set<uint32_t>{1001,1004}));
            assert(dagger.attunement_skills.at("Fire")[0]==0&&projected.ambiguousWeaponSlots.size()==1);
            const auto water=AlterEgo::ResolveExactWeaponSlot(dagger.slot_candidates,{"Water","",0});
            assert(water.evidence==WeaponSlotEvidence::Resolved&&water.UniqueId()==1002);
            assert(AlterEgo::ResolveExactWeaponSlot(dagger.slot_candidates,{"Air","",0}).evidence==WeaponSlotEvidence::Missing);
            auto reversed=alias;
            auto& reversedRows=reversed["weapons"]["Dagger"]["skills"];
            std::reverse(reversedRows.begin(),reversedRows.end());
            reversedRows.push_back(reversedRows.at(0));
            const auto reversedRecord=P::Parse("Elementalist",reversed);
            assert(reversedRecord.weapons.at("Dagger").slot_candidates==dagger.slot_candidates);
            assert(reversedRecord.weapons.at("Dagger").attunement_skills==dagger.attunement_skills);
            assert(reversedRecord.ambiguousWeaponSlots==projected.ambiguousWeaponSlots);
            auto combined=alias;
            combined["weapons"]["Dagger"]["skills"].push_back({{"id",1005},{"slot","Weapon_3"},{"attunement","Fire"},{"offhand","Pistol"}});
            const auto combinedRecord=P::Parse("Elementalist",combined);
            const auto& combinedDagger=combinedRecord.weapons.at("Dagger");
            assert(AlterEgo::ResolveExactWeaponSlot(combinedDagger.slot_candidates,{"Fire","Pistol",2}).UniqueId()==1005);
            assert(combinedDagger.dual_wield.at("Pistol")==1003&&combinedDagger.attunement_skills.at("Fire")[2]==0);
            {AlterEgo::Database::Transaction tx(db);AlterEgo::PublicCatalog::MarkAttempt(db,P::Key("Elementalist")+"_attempt",100);P::Store(db,r,100);tx.Commit();}
            assert(P::ReadStamps(db,"Elementalist").attempt==0);
            assert(P::ReadExtras(db,"Elementalist")==r.extras);
            auto stored=P::Read(db,"Elementalist");
            assert(stored&&stored->palettes==r.palettes&&stored->paletteToSkill==r.paletteToSkill&&stored->skillToPalette==r.skillToPalette);
            assert(stored->weapons.at("Dagger").dual_wield.at("Pistol")==1003&&P::ReadStamps(db,"Elementalist").success==100);
            auto reject=[](auto action){try{action();return false;}catch(...){return true;}};
            auto malformed=raw;malformed["code"]=9;assert(reject([&]{P::Parse("Elementalist",malformed);}));
            malformed=raw;malformed["skills_by_palette"][0][0]=65536;assert(reject([&]{P::Parse("Elementalist",malformed);}));
            malformed=raw;malformed["specializations"]={1,1};assert(reject([&]{P::Parse("Elementalist",malformed);}));
            malformed=raw;malformed.erase("weapons");assert(reject([&]{P::Parse("Elementalist",malformed);}));
            assert(reject([&]{AlterEgo::Database::Transaction tx(db);P::Store(db,r,99);tx.Commit();}));
            assert(P::Read(db,"Elementalist")->info.icon_big_url=="big");
            auto sparse=raw;sparse.erase("training");sparse["flags"]=P::Json::array();
            {DB::Transaction tx(db);P::Store(db,P::Parse("Elementalist",sparse),101);tx.Commit();}
            auto retained=P::ReadExtras(db,"Elementalist");
            assert(retained.at("training")==r.extras.at("training")&&retained.at("flags").empty());
            auto invalidTrack=raw;invalidTrack["training"][0]["track"][0]["cost"]=-1;
            assert(reject([&]{P::Parse("Elementalist",invalidTrack);}));
            assert(!P::Due({100,0},100+AlterEgo::PublicCatalog::Week-1,false));
            assert(P::Due({100,0},100+AlterEgo::PublicCatalog::Week,false));
            assert(!P::Due({0,100},101,false)&&P::Due({0,100},101,true));
            // Rebuild candidate groups from the existing typed SQLite rows.
            {DB::Transaction tx(db);P::Store(db,projected,102);tx.Commit();}
            const auto restored=P::Read(db,"Elementalist");
            assert(restored&&restored->weapons.at("Dagger").slot_candidates==dagger.slot_candidates);
            assert(restored->ambiguousWeaponSlots==projected.ambiguousWeaponSlots);
            assert(restored->weapons.at("Dagger").attunement_skills.at("Fire")[0]==0);
        }
        std::filesystem::remove_all(root);
    }

    {
        namespace WS=AlterEgo::WeaponSkills;
        WS::Weapons weapons;
        auto& sword=weapons["Sword"];sword.mainhand=true;sword.specialization=57;
        sword.slot_candidates[{"","",0}]={43476,70514};
        sword.slot_candidates[{"","",1}]={44110,71121};
        sword.slot_candidates[{"","",2}]={40160,69565};
        auto& pistol=weapons["Pistol"];pistol.offhand=true;
        pistol.slot_candidates[{"","",3}]={100};pistol.slot_candidates[{"","",4}]={101};
        WS::Context c{"Engineer","Sword","Pistol",WS::Environment::Terrestrial,57,{},{}};
        auto bar=WS::Resolve(weapons,c);
        assert(bar[0].UniqueId()==43476&&bar[1].UniqueId()==44110&&bar[2].UniqueId()==40160&&bar[3].UniqueId()==100);
        c.elite=0;bar=WS::Resolve(weapons,c);
        assert(bar[0].UniqueId()==70514&&bar[1].UniqueId()==71121&&bar[2].UniqueId()==69565);
        c.elite.reset();bar=WS::Resolve(weapons,c);
        assert(bar[1].evidence==WS::Evidence::Conditional&&bar[1].candidates.size()==2&&!bar[1].UniqueId());
        sword.slot_candidates[{"","",1}].insert(999);
        assert(WS::Resolve(weapons,c)[1].evidence==WS::Evidence::Ambiguous);
        sword.slot_candidates[{"","",2}]={40160};c.elite=0;
        assert(WS::Resolve(weapons,c)[2].evidence==WS::Evidence::Missing);
        auto& spear=weapons["Spear"];spear.two_handed=true;
        spear.slot_candidates[{"","",0}]={72922,12553};spear.slot_candidates[{"","",1}]={700,701};
        WS::Definitions defs;
        auto def=[&](uint32_t id,const char* prof,const char* weapon,int index,bool dry,uint32_t flip=0){
            auto& d=defs[id];d.type="Weapon";d.weapon=weapon;d.slot="Weapon_"+std::to_string(index+1);d.professions={prof};d.noUnderwater=dry;d.verifiedAt=1;d.flip=flip;
        };
        def(72922,"Ranger","Spear",0,true);def(12553,"Ranger","Spear",0,false);
        c={"Ranger","Spear",{},WS::Environment::Terrestrial,std::nullopt,{},{}};
        bar=WS::Resolve(weapons,c,defs);assert(bar[0].UniqueId()==72922&&bar[1].evidence==WS::Evidence::Missing);
        c.environment=WS::Environment::Aquatic;c.mainhand="Harpoon";
        assert(WS::Resolve(weapons,c,defs)[0].UniqueId()==12553);
        defs[12553].noUnderwater.reset();assert(WS::Resolve(weapons,c,defs)[0].evidence==WS::Evidence::Missing);
        auto& axe=weapons["Axe"];axe.slot_candidates[{"","",1}]={69344,45243};
        c={"Mesmer","Axe",{},WS::Environment::Terrestrial,66,{},{}};
        assert(WS::Resolve(weapons,c)[1].UniqueId()==69344);
        c.elite=73;assert(WS::Resolve(weapons,c)[1].UniqueId()==69344);
        c.elite=59;assert(WS::Resolve(weapons,c)[1].UniqueId()==45243);
        c={"Thief","Sword","Pistol",WS::Environment::Terrestrial,0,{},{}};
        sword.slot_candidates[{"","",2}]={};sword.slot_candidates[{"","Pistol",2}]={80244};sword.slot_candidates[{"","Nothing",2}]={13112};
        assert(WS::Resolve(weapons,c)[2].UniqueId()==80244);
        c.offhand.clear();bar=WS::Resolve(weapons,c);
        assert(bar[2].evidence==WS::Evidence::Conditional&&bar[3].evidence==WS::Evidence::Inapplicable);
        c.offhandKnown=true;assert(WS::Resolve(weapons,c)[2].UniqueId()==13112);
        c.offhand="Focus";assert(WS::Resolve(weapons,c)[2].evidence==WS::Evidence::Missing);
        auto& dagger=weapons["Dagger"];dagger.mainhand=true;dagger.offhand=true;
        dagger.slot_candidates[{"Fire","",0}]={600};dagger.slot_candidates[{"Water","",0}]={601};
        dagger.slot_candidates[{"Fire","",2}]={5644,42330};dagger.slot_candidates[{"Water","",2}]={5487};
        dagger.slot_candidates[{"Water","",3}]={603};
        c={"Elementalist","Dagger","Dagger",WS::Environment::Terrestrial,56,"Fire","Water"};
        bar=WS::Resolve(weapons,c);assert(bar[0].UniqueId()==600&&bar[2].UniqueId()==42330&&bar[3].UniqueId()==603);
        c.primaryAttunement="Water";c.secondaryAttunement="Fire";assert(WS::Resolve(weapons,c)[2].UniqueId()==42330);
        c.secondaryAttunement="Water";assert(WS::Resolve(weapons,c)[2].UniqueId()==5487);
        c.elite=0;c.primaryAttunement="Fire";assert(WS::Resolve(weapons,c)[2].UniqueId()==5644);
        c.elite.reset();c.primaryAttunement.clear();c.secondaryAttunement.clear();
        assert(WS::Resolve(weapons,c)[0].evidence==WS::Evidence::Conditional);
        c.profession.clear();assert(WS::Resolve(weapons,c)[0].evidence==WS::Evidence::Inapplicable);
        auto& hammer=weapons["Hammer"];hammer.two_handed=true;hammer.slot_candidates[{"","",1}]={69167};
        def(69167,"Ranger","Hammer",1,true,63335);def(63366,"Ranger","Hammer",1,true,63335);def(63335,"Ranger","Hammer",1,true);
        c={"Ranger","Hammer",{},WS::Environment::Terrestrial,72,{},{}};
        assert(WS::ReferenceIds(weapons,c).size()==3);
        assert(WS::Resolve(weapons,c,defs)[1].evidence==WS::Evidence::Conditional);
        c.hammerUnleashed[1]=false;assert(WS::Resolve(weapons,c,defs)[1].UniqueId()==63366);
        c.hammerUnleashed[1]=true;assert(WS::Resolve(weapons,c,defs)[1].UniqueId()==63335);
        c.elite=0;c.hammerUnleashed[1]=false;assert(WS::Resolve(weapons,c,defs)[1].UniqueId()==69167);
    }

    {
        namespace WS=AlterEgo::WeaponSkills;
        using K=WS::ConditionalKind;
        WS::Weapons weapons;
        weapons["Shield"].offhand=true;
        weapons["Shield"].slot_candidates[{"","",3}]={15834,9087};
        WS::Definitions defs;
        auto def=[&](uint32_t id,const char* prof,const char* type,const char* weapon,const char* slot,bool dry,uint32_t elite=0){
            auto& d=defs[id];d.professions={prof};d.type=type;d.weapon=weapon;d.slot=slot;d.noUnderwater=dry;d.verifiedAt=1;d.specialization=elite;
        };
        for(auto id:{9087u,15834u}){
            def(id,"Guardian","Weapon","Shield","Weapon_4",true);
            defs[id].name="Shield of Judgment";defs[id].icon="same";defs[id].presentationSignature="qualified facts";
        }
        WS::Context c{"Guardian","","Shield",WS::Environment::Terrestrial,0,{},{}};
        auto ordinary=WS::Resolve(weapons,c,defs);
        assert(ordinary[3].UniqueId()==9087&&ordinary[3].candidates.front().sourceAliases.count(15834));
        defs[15834].icon="different";assert(WS::Resolve(weapons,c,defs)[3].evidence==WS::Evidence::Ambiguous);
        defs[15834].icon="same";defs[15834].presentationSignature="different facts";
        assert(WS::Resolve(weapons,c,defs)[3].evidence==WS::Evidence::Ambiguous);
        defs[15834].presentationSignature.reset();assert(WS::Resolve(weapons,c,defs)[3].evidence==WS::Evidence::Missing);
        defs.erase(15834);assert(WS::Resolve(weapons,c,defs)[3].evidence==WS::Evidence::Missing);
        WS::ConditionalState state;
        c={"Thief","Dagger",{},WS::Environment::Terrestrial,std::nullopt,{},{}};
        def(13005,"Thief","Weapon","Dagger","Weapon_1",true);
        def(50481,"Thief","Weapon","Dagger","Weapon_1",true,58);
        auto all=WS::ResolveConditional(c,state,defs);
        assert(all.size()==1&&all[0].kind==K::StealthAttack&&all[0].slots[0].evidence==WS::Evidence::Conditional&&all[0].slots[0].candidates.size()==2);
        state.stealthAttack=true;c.elite=58;
        assert(WS::ResolveConditional(c,state,defs)[0].slots[0].UniqueId()==50481);
        c.elite=7;assert(WS::ResolveConditional(c,state,defs)[0].slots[0].UniqueId()==13005);
        state.stealthAttack=false;assert(WS::ResolveConditional(c,state,defs)[0].slots[0].evidence==WS::Evidence::Inapplicable);
        state.stealthAttack=true;c.elite=58;defs[50481].verifiedAt=0;
        assert(WS::ResolveConditional(c,state,defs)[0].slots[0].evidence==WS::Evidence::Missing);
        c={"Ranger","Spear",{},WS::Environment::Terrestrial,0,{},{}};
        def(73030,"Ranger","Weapon","Spear","Weapon_2",true);
        def(72913,"Ranger","Weapon","Spear","Weapon_3",true);
        def(73150,"Ranger","Weapon","Spear","Weapon_4",true);
        def(72993,"Ranger","Weapon","Spear","Weapon_5",true);
        auto land=WS::ResolveConditional(c,state,defs);
        assert(land.size()==1&&land[0].slots[0].evidence==WS::Evidence::Inapplicable&&land[0].slots[4].UniqueId()==72993);
        c.environment=WS::Environment::Aquatic;assert(WS::ResolveConditional(c,state,defs).empty());
        c={"Mesmer","Sword",{},WS::Environment::Terrestrial,59,{},{}};
        def(45230,"Mesmer","Weapon","Sword","Weapon_1",true,59);state.mirageAmbush=true;
        assert(WS::ResolveConditional(c,state,defs)[0].slots[0].UniqueId()==45230);
        c.elite=66;assert(WS::ResolveConditional(c,state,defs).empty());
        c={"Ranger","Hammer",{},WS::Environment::Terrestrial,72,{},{}};
        def(63438,"Ranger","Weapon","Hammer","Weapon_1",true,72);state.unleashedAmbush=true;
        assert(WS::ResolveConditional(c,state,defs)[0].slots[0].UniqueId()==63438);
        c={"Necromancer","Axe",{},WS::Environment::Terrestrial,0,{},{}};
        def(10554,"Necromancer","Profession","","Downed_1",true);
        def(18504,"Necromancer","Profession","","Downed_1",true);
        def(10604,"Necromancer","Profession","","Downed_2",true);
        def(10588,"Necromancer","Profession","","Downed_3",true);
        def(10594,"Necromancer","Profession","","Downed_4",true);
        def(19504,"Necromancer","Profession","","Weapon_5",false);
        state.shroud=true;assert(WS::ResolveConditional(c,state,defs)[0].slots[0].evidence==WS::Evidence::Conditional);
        state.selectedTraits=std::set<uint32_t>{905};
        auto shroud=WS::ResolveConditional(c,state,defs)[0];
        assert(shroud.kind==K::Shroud&&shroud.slots[0].UniqueId()==18504&&shroud.slots[4].UniqueId()==19504);
        state.selectedTraits=std::set<uint32_t>{};assert(WS::ResolveConditional(c,state,defs)[0].slots[0].UniqueId()==10554);
        c.elite=60;assert(WS::ResolveConditional(c,state,defs).empty());
        c.elite=64;c.environment=WS::Environment::Aquatic;
        def(10643,"Necromancer","Profession","","Downed_4",false);
        def(63448,"Necromancer","Profession","","Downed_4",false,64);
        const auto conflict=WS::ResolveConditional(c,state,defs)[0].slots[3];
        assert(conflict.evidence==WS::Evidence::Ambiguous&&conflict.candidates.size()==2&&!conflict.UniqueId());
        c={"Engineer","Rifle",{},WS::Environment::Terrestrial,0,{},{}};
        def(5927,"Engineer","Utility","","Utility",true);
        def(5928,"Engineer","Bundle","","Weapon_1",true);def(5931,"Engineer","Bundle","","Weapon_2",true);
        defs[5927].bundles={5931,5928,5931};
        assert(WS::BundleReferenceIds(5927,defs).size()==2);
        auto bundle=WS::ResolveBundle(c,5927,true,defs);
        assert(bundle[0].UniqueId()==5928&&bundle[1].UniqueId()==5931);
        assert(WS::ResolveBundle(c,5927,std::nullopt,defs)[0].evidence==WS::Evidence::Conditional);
        defs.erase(5931);assert(WS::ResolveBundle(c,5927,true,defs)[0].evidence==WS::Evidence::Missing);
        // Druid and Grenade Kit supply paired physical slots, not a shared
        // universal NoUnderwater rule. Test actual source identity examples.
        c={"Ranger","Staff",{},WS::Environment::Terrestrial,5,{},{}};
        def(31869,"Ranger","Profession","","Profession_5",false,5);
        def(31796,"Ranger","Weapon","","Weapon_1",true);def(33387,"Ranger","Weapon","","Weapon_1",false);
        defs[31796].name=defs[33387].name="Cosmic Ray";defs[31869].bundles={33387,31796};
        assert(WS::ResolveBundle(c,31869,true,defs)[0].UniqueId()==31796);
        c.environment=WS::Environment::Aquatic;assert(WS::ResolveBundle(c,31869,true,defs)[0].UniqueId()==33387);
        c.elite.reset();assert(WS::ResolveBundle(c,31869,true,defs)[0].evidence==WS::Evidence::Conditional);
        c.elite=55;assert(WS::ResolveBundle(c,31869,true,defs)[0].evidence==WS::Evidence::Inapplicable);
        c={"Engineer","Rifle",{},WS::Environment::Terrestrial,0,{},{}};
        def(5805,"Engineer","Utility","","Utility",false);
        def(5882,"Engineer","Bundle","","Weapon_1",true);def(6171,"Engineer","Bundle","","Weapon_1",false);
        defs[5882].name=defs[6171].name="Grenade";defs[5805].bundles={5882,6171};
        assert(WS::ResolveBundle(c,5805,true,defs)[0].UniqueId()==5882);
        c.environment=WS::Environment::Aquatic;assert(WS::ResolveBundle(c,5805,true,defs)[0].UniqueId()==6171);
        defs[6171].noUnderwater.reset();assert(WS::ResolveBundle(c,5805,true,defs)[0].evidence==WS::Evidence::Missing);
    }

    {
        namespace U=AlterEgo::Untrusted;
        assert(U::Parse(R"({"name":"O'Brien; --","nested":[{"x":1},{"x":2}]})",U::Clipboard).at("name")=="O'Brien; --");
        const U::Limits small{100,30,10,3};
        for(const std::string bad:{R"({"a":1,"a":2})",R"({"a":{"x":1,"x":2}})",R"([[[[[[0]]]]]])",R"({"a":"01234567890"})"}){
            bool rejected=false;try{U::Parse(bad,small);}catch(...){rejected=true;}assert(rejected);
        }
        bool rejected=false;
        try{U::Parse(std::string("{}")+char(0)+"{}",small);}catch(...){rejected=true;}
        assert(rejected);
        assert(U::Parse(R"({"a":"\u0000"})",small).at("a").get<std::string>().size()==1);
    }
    {
        namespace F=AlterEgo::WikiFreshness;
        namespace W=AlterEgo::Cache::Wiki;
        using namespace AlterEgo;
        const int64_t now=10000000;
        static_assert(F::SpecialRetry==3600);
        assert(F::Due({},now,F::SkinInterval,F::SkinRetry));
        assert(!F::Due({now-F::SkinInterval+1,0},now,F::SkinInterval,F::SkinRetry));
        assert(F::Due({now-F::SkinInterval,0},now,F::SkinInterval,F::SkinRetry));
        assert(!F::Due({0,now-F::SkinRetry+1},now,F::SkinInterval,F::SkinRetry));
        assert(F::Due({0,now-F::SkinRetry},now,F::SkinInterval,F::SkinRetry));
        assert(!F::Due({now-F::SpecialInterval+1,0},now,F::SpecialInterval,F::SpecialRetry));
        assert(F::Due({now-F::SpecialInterval,0},now,F::SpecialInterval,F::SpecialRetry));
        assert(!F::Due({0,now-F::SpecialRetry+1},now,F::SpecialInterval,F::SpecialRetry));
        assert(F::Due({0,now-F::SpecialRetry},now,F::SpecialInterval,F::SpecialRetry));
        assert(!F::ValidSpecialBody("error")&&F::ValidSpecialBody("== Active events ==\n"));
        assert(F::DateMatches(20261101,20261125,20261125));
        assert(!F::DateMatches(20261101,20261124,20261125));
        Scratch scratch;
        Cache::WikiCacheConnection db(scratch.path("wiki-freshness.db"),DB::Connection::OpenMode::Create);
        W::Replace(db,W::Kind::Metadata,{{"42",{{"vendor","Old"}}}});
        assert(W::ReadFreshness(db).empty());
        assert(W::Project(db,W::Kind::Metadata).at("42").at("vendor")=="Old");
        W::MarkAttempt(db,42,now);
        auto stamp=W::ReadFreshness(db).at(42);
        assert(stamp.attempt==now&&stamp.success==0);
        bool failed=false;
        try{W::StoreVerified(db,42,nlohmann::json::object(),now);}catch(...){failed=true;}
        assert(failed&&W::ReadFreshness(db).at(42).success==0);
        assert(W::Project(db,W::Kind::Metadata).at("42").at("vendor")=="Old");
        W::StoreVerified(db,42,{{"vendor","New"}},now+1);
        failed=false;
        try{W::StoreVerified(db,42,{{"acquisition","Partial"}},now+2);}catch(...){failed=true;}
        assert(failed&&W::ReadFreshness(db).at(42).success==now+1);
        namespace R=AlterEgo::RefreshEngine;
        namespace A=AlterEgo::WikiAcquisition;
        using O=ApiActivity::ScopeOutcome;
        const R::ReferenceScope scope{R::ReferenceSource::Wiki,R::ReferenceDataset::SkinItemAcquisition,
            R::ScopeKind::Relationship,{R::ScopeIdentity::Numeric(R::EntityType::Skin,42)}};
        const auto due=now+F::SkinInterval+2;
        bool paused=false;unsigned recorded=0;
        auto stop=[&]{return paused;};
        auto record=[&]{++recorded;W::MarkAttempt(db,42,due);};
        Skinventory::HttpResponse rejected; // local admission rejection
        Skinventory::HttpResponse entered;entered.MarkTransportEntry();entered.status_code=503;entered.body="partial";
        assert(!rejected.attempted&&entered.Incomplete().attempted&&entered.Incomplete().body.empty()&&entered.Incomplete().status_code==0);
        {
            auto claim=R::ClaimScope(scope,false,F::SkinRetry);assert(claim);
            A::LegacyAttempt outcome(claim,stop,record);outcome.Observe(rejected);
        }
        assert(recorded==0&&W::ReadFreshness(db).at(42).attempt==now+1);
        {
            auto claim=R::ClaimScope(scope,false,F::SkinRetry);assert(claim);
            A::LegacyAttempt outcome(claim,stop,record);
            const auto cancelled=entered.CancelledResult();
            bool actual=false;cancelled.AccumulateAttempt(actual);
            assert(actual&&!cancelled.CompletedTransportAttempt());
            outcome.Observe(cancelled);
            cancelled.AccumulateCompletedAttempt(outcome.Attempted());
        }
        assert(recorded==0&&W::ReadFreshness(db).at(42).attempt==now+1);
        {
            auto claim=R::ClaimScope(scope,false,F::SkinRetry);assert(claim);
            A::LegacyAttempt outcome(claim,stop,record);outcome.Observe(entered.Incomplete());
            outcome.Observe(rejected);paused=true;
        }
        paused=false;assert(recorded==0&&W::ReadFreshness(db).at(42).attempt==now+1);
        {
            auto claim=R::ClaimScope(scope,false,F::SkinRetry);assert(claim);
            A::LegacyAttempt outcome(claim,stop,record);
            // Failed first attempt followed by local rejection must retain
            // the real attempt; partial replacement of accepted metadata fails.
            entered.AccumulateCompletedAttempt(outcome.Attempted());rejected.AccumulateCompletedAttempt(outcome.Attempted());
            entered.CancelledResult().AccumulateCompletedAttempt(outcome.Attempted());
            bool rejectedPartial=false;
            try{W::StoreVerified(db,42,{{"acquisition","Partial"}},due);}catch(...){rejectedPartial=true;}
            assert(rejectedPartial);
        }
        assert(recorded==1&&!R::ClaimScope(scope,false,F::SkinRetry));
        {
            auto claim=R::ClaimScope(scope,true,F::SkinRetry);assert(claim);
            A::LegacyAttempt outcome(claim,stop,record);outcome.Observe(rejected);
        }
        assert(recorded==1&&!R::ClaimScope(scope,false,F::SkinRetry));
        {
            Cache::WikiCacheConnection reopened(scratch.path("wiki-freshness.db"),DB::Connection::OpenMode::Existing);
            const auto durable=W::ReadFreshness(reopened).at(42);
            assert(durable.success==now+1&&durable.attempt==due);
            assert(!F::Due(durable,due+F::SkinRetry-1,F::SkinInterval,F::SkinRetry));
            assert(F::Due(durable,due+F::SkinRetry,F::SkinInterval,F::SkinRetry));
            assert(W::Project(reopened,W::Kind::Metadata).at("42").at("vendor")=="New");
        }
        stamp=W::ReadFreshness(db).at(42);
        assert(stamp.success==now+1&&stamp.attempt==due);
        {
            auto claim=R::ClaimScope(scope,true,F::SkinRetry);assert(claim);
            A::LegacyAttempt outcome(claim,stop,record);outcome.Observe(entered);
            W::StoreVerified(db,42,{{"vendor","New"}},due+1);
            outcome.Complete(O::LegacyAccepted);
        }
        assert(recorded==1&&R::ClaimScope(scope,false,F::SkinRetry));
        assert(W::ReadFreshness(db).at(42).success==due+1);
        R::ResetMetadata();
        assert(W::Project(db,W::Kind::Metadata).at("42").at("vendor")=="New");
        assert(W::ReadSpecialEvent(db,now).stamp.success==0);
        // Production attempt evidence gate: a local rejection or cancellation
        // cannot stamp a new special-event retry, including after entry.
        auto specialStamp=W::ReadSpecialEvent(db,now).stamp;
        using Disposition=Skinventory::HttpDisposition;
        const auto observeSpecial=[&](const Skinventory::HttpResponse& reply,int64_t started){
            if(F::ObserveAttempt(specialStamp,reply,started))W::MarkSpecialEventAttempt(db,specialStamp.attempt);
        };
        observeSpecial(rejected,now);
        observeSpecial({0,{},false,Disposition::Deferred},now);
        observeSpecial({0,{},true,Disposition::Cancelled},now);
        assert(W::ReadSpecialEvent(db,now).stamp.attempt==0);
        {
            auto pendingStamp=specialStamp;
            bool stopSpecial=false;
            const bool enteredSpecial=F::ObserveAttempt(pendingStamp,entered,now);
            assert(enteredSpecial);
            AlterEgo::Background::CompletedAttempt finalizer([&]{return stopSpecial;},[&]{
                W::MarkSpecialEventAttempt(db,pendingStamp.attempt);
            });
            stopSpecial=true; // cancellation between response and qualification
        }
        assert(W::ReadSpecialEvent(db,now).stamp.attempt==0);
        observeSpecial(entered,now);
        assert(W::ReadSpecialEvent(db,now).stamp.attempt==now);
        const std::string body="== Active events ==\nTest";
        W::StoreSpecialEventVerified(db,{{now+1,now},body});
        specialStamp=W::ReadSpecialEvent(db,now+1).stamp;
        observeSpecial(entered,now+F::SpecialInterval);
        observeSpecial(rejected,now+F::SpecialInterval+1);
        observeSpecial({0,{},true,Disposition::Cancelled},now+F::SpecialInterval+2);
        auto special=W::ReadSpecialEvent(db,now+F::SpecialInterval);
        assert(special.body==body&&special.stamp.success==now+1&&special.stamp.attempt==now+F::SpecialInterval);
        failed=false;
        try{W::StoreSpecialEventVerified(db,{{now+F::SpecialInterval,now+F::SpecialInterval},"invalid"});}catch(...){failed=true;}
        assert(failed&&W::ReadSpecialEvent(db,now+F::SpecialInterval).body==body);
        assert(W::ReadSpecialEvent(db,now+F::SpecialInterval).stamp.success==now+1);
        assert(W::ReadSpecialEvent(db,now-1).stamp.attempt==0);
        // Recover an invalid future clock in both the attempt and success paths.
        assert(F::Due(special.stamp,now-1,F::SpecialInterval,F::SpecialRetry));
        assert(F::ObserveAttempt(special.stamp,entered,now-1));
        W::MarkSpecialEventAttempt(db,special.stamp.attempt);
        assert(W::ReadSpecialEvent(db,now-1).stamp.attempt==now-1);
        W::StoreSpecialEventVerified(db,{{now,now-1},body});
        const auto recovered=W::ReadSpecialEvent(db,now);
        assert(recovered.stamp.success==now&&recovered.stamp.attempt==now-1&&recovered.body==body);
        auto validNewer=recovered.stamp;
        assert(!F::ObserveAttempt(validNewer,entered,now-2,now));
        W::MarkSpecialEventAttempt(db,now-2,now);
        W::StoreSpecialEventVerified(db,{{now-2,now-3},"== Active events ==\nOlder"},now);
        assert(W::ReadSpecialEvent(db,now).stamp.attempt==now-1&&W::ReadSpecialEvent(db,now).body==body);
        assert(F::SpecialCheckDue(now+60,now,now-1)&&!F::SpecialCheckDue(now+60,now,now));
        assert(F::SpecialCheckDue(now+3600,now,now,true));
        assert(F::SpecialFresh({now+1,now},now+1)&&F::SpecialNextCheck({now+1,now},now+1,true)==now+1+F::SpecialInterval);
        assert(F::SpecialNextCheck({0,now+3600},now,true)==now+F::SpecialLocalRetry);
        assert(!F::UnresolvedSpecialAttempt({0,now+3600},now)&&!F::UnresolvedSpecialAttempt({0,-1},now));
        assert(F::UnresolvedSpecialAttempt({now-20,now-10},now));
        assert(!F::UnresolvedSpecialAttempt({now,now-10},now)&&!F::UnresolvedSpecialAttempt({now,now},now));
        {
            namespace N=AlterEgo::AchievementNames;namespace E=AlterEgo::RefreshEngine;
            using Clock=std::chrono::steady_clock;
            const auto steady=Clock::time_point(std::chrono::seconds(1000));
            const auto reset=now-60;
            assert(N::GroupEligibility(false,0,reset,now,{},steady).due);
            const auto current=N::GroupEligibility(true,now-10,reset,now,{},steady);
            assert(!current.due&&current.reason==E::WaitReason::Current&&current.at==reset+86400);
            const auto future=N::GroupEligibility(true,reset+86400,reset,now,{},steady);
            assert(!future.due&&future.at==reset+2*86400);
            assert(N::GroupEligibility(true,reset-1,reset,now,{},steady).due);
            const auto deferred=N::GroupEligibility(true,reset-1,reset,now,steady-std::chrono::seconds(30),steady);
            assert(!deferred.due&&deferred.reason==E::WaitReason::Stagger&&deferred.at==now+271);
            assert(!N::GroupEligibility(false,0,reset,now,steady-std::chrono::minutes(5),steady).due);
            assert(N::GroupEligibility(false,0,reset,now,steady-std::chrono::minutes(5)-std::chrono::milliseconds(1),steady).due);
        }
        assert(F::SpecialNextCheck({0,0},now,false)==now+F::SpecialRetry);
        assert(F::SpecialNextCheck({0,now-1},now,true)==now-1+F::SpecialRetry);
    }
    {
        namespace W=AlterEgo::WikiEvents;
        Scratch scratch;
        AlterEgo::Cache::WikiCacheConnection db(scratch.path("wiki-events.db"),DB::Connection::OpenMode::Create);
        auto load=[&]{
            auto selected=W::SelectStored(db);
            if(selected.changed){DB::Transaction tx(db);W::Store(db,selected.snapshot);tx.Commit();}
            return selected.snapshot;
        };
        auto first=load();
        assert(first.embedded&&first.verified==W::EmbeddedVerifiedAt&&first.timers==W::Embedded().timers);
        auto restamp=[](W::Snapshot s,int64_t stamp){
            s.verified=stamp;s.observed=stamp;s.embedded=false;
            for(auto& [label,e]:s.evidence){(void)label;e.verified=stamp;e.embedded=false;}
            return s;
        };
        auto older=restamp(first,first.verified-1);
        assert(W::Select(first,older).embedded);
        auto newer=restamp(first,first.verified+1);
        newer.timers.at("Kaineng Blackout")[0]=1;
        W::Validate(newer.timers);
        {DB::Transaction tx(db);W::Store(db,newer);tx.Commit();}
        assert(!load().embedded&&load().timers==newer.timers);
        AlterEgo::PublicCatalog::Mark(db,W::AttemptDataset,newer.verified+10);
        auto cached=load();
        assert(cached.verified==newer.verified&&cached.attempt==newer.verified+10);
        assert(!W::Due(cached,newer.verified+7*86400LL-1,false));
        assert(W::Due(cached,newer.verified+7*86400LL,false));
        assert(W::Due(cached,newer.verified+10,true));
        auto broken=newer;broken.verified++;broken.timers.erase("Kaineng Blackout");
        bool failed=false;try{DB::Transaction tx(db);W::Store(db,broken);tx.Commit();}catch(...){failed=true;}
        assert(failed&&W::Read(db).timers==newer.timers&&W::Read(db).verified==newer.verified);
        failed=false;try{DB::Transaction tx(db);W::Store(db,older);tx.Commit();}catch(...){failed=true;}
        assert(failed&&W::Read(db).timers==newer.timers);
        W::EventProjection partial;partial.complete=false;partial.revision=123;
        W::EventObservation fire;fire.group="core-wb";fire.name="Fire Elemental";fire.segment="7";
        fire.kind="daily_cycle";fire.starts={17,137};fire.chatlink="[&BEcAAAA=]";fire.location=71;
        partial.phases.emplace("Fire Elemental",fire);
        auto merged=W::Merge(newer,partial,newer.verified+1);
        assert(!merged.complete&&merged.verified==newer.verified&&merged.observed==newer.verified+1);
        assert(merged.evidence.at("Fire Elemental").verified==merged.observed&&
               merged.evidence.at("Kaineng Blackout").verified==newer.verified);
        assert(merged.evidence.at("Fire Elemental").revision==123);
        namespace R=AlterEgo::RefreshEngine;namespace A=AlterEgo::WikiAcquisition;
        using O=AlterEgo::ApiActivity::ScopeOutcome;
        const R::ReferenceScope eventScope{R::ReferenceSource::Wiki,R::ReferenceDataset::EventSchedules,R::ScopeKind::Dataset,{}};
        const auto attempt=newer.verified+11;
        bool paused=false;unsigned recorded=0;
        auto stop=[&]{return paused;};
        auto record=[&]{++recorded;AlterEgo::PublicCatalog::MarkAttempt(db,W::AttemptDataset,attempt);};
        Skinventory::HttpResponse localRejection,entered;entered.MarkTransportEntry();entered.status_code=429;
        {
            auto claim=R::ClaimScope(eventScope);assert(claim);
            A::LegacyAttempt outcome(claim,stop,record);outcome.Observe(localRejection);
        }
        assert(recorded==0&&load().attempt==newer.verified+10);
        {
            auto claim=R::ClaimScope(eventScope);assert(claim);
            A::LegacyAttempt outcome(claim,stop,record);outcome.Observe(entered);
            paused=true;
        }
        paused=false;assert(recorded==0&&load().attempt==newer.verified+10);
        {
            auto claim=R::ClaimScope(eventScope,false,AlterEgo::PublicCatalog::Retry);assert(claim);
            A::LegacyAttempt outcome(claim,stop,record);
            entered.AccumulateCompletedAttempt(outcome.Attempted());localRejection.AccumulateCompletedAttempt(outcome.Attempted());
            entered.CancelledResult().AccumulateCompletedAttempt(outcome.Attempted());
        }
        assert(recorded==1&&!R::ClaimScope(eventScope));
        {
            AlterEgo::Cache::WikiCacheConnection reopened(scratch.path("wiki-events.db"),DB::Connection::OpenMode::Existing);
            const auto durable=W::SelectStored(reopened).snapshot;
            assert(durable.verified==newer.verified&&durable.attempt==attempt&&durable.timers==newer.timers);
            assert(!W::Due(durable,attempt,false)&&W::Due(durable,attempt,true));
        }
        {
            auto claim=R::ClaimScope(eventScope,true,AlterEgo::PublicCatalog::Retry);assert(claim);
            A::LegacyAttempt outcome(claim,stop,record);outcome.Observe(localRejection);
        }
        assert(recorded==1&&!R::ClaimScope(eventScope));
        {
            auto claim=R::ClaimScope(eventScope,true,AlterEgo::PublicCatalog::Retry);assert(claim);
            A::LegacyAttempt outcome(claim,stop,record);
            Skinventory::HttpResponse partialResponse{200,"qualified partial",true};
            outcome.Observe(partialResponse);
            merged.attempt=attempt+1;
            {DB::Transaction tx(db);W::Store(db,merged);AlterEgo::PublicCatalog::MarkAttempt(db,W::AttemptDataset,merged.attempt);tx.Commit();}
            outcome.Complete(O::Partial,true);
        }
        assert(recorded==1&&!R::ClaimScope(eventScope));
        {
            AlterEgo::Cache::WikiCacheConnection reopened(scratch.path("wiki-events.db"),DB::Connection::OpenMode::Existing);
            const auto durable=W::SelectStored(reopened).snapshot;
            assert(durable.attempt==attempt+1&&durable.verified==newer.verified&&!durable.complete);
            assert(durable.timers.at("Fire Elemental")==fire.starts);
            assert(durable.evidence.at("Kaineng Blackout").verified==newer.verified);
        }
        R::ResetMetadata();
        // Drive production event fallback, finalization and actual launch
        // rejection against the durable event attempt store.
        {
            using HD=Skinventory::HttpDisposition;
            using HR=Skinventory::HttpResponse;
            using Result=W::RefreshResult;
            const auto previousStatus=W::Status();
            assert(!W::busy);
            W::SetStatus("Prior event status");
            Scratch eventScratch("wiki-event-neutral");
            AlterEgo::Cache::WikiCacheConnection eventDb(eventScratch.path("wiki.db"),DB::Connection::OpenMode::Create);
            {DB::Transaction tx(eventDb);W::Store(eventDb,merged);AlterEgo::PublicCatalog::MarkAttempt(eventDb,W::AttemptDataset,merged.attempt);tx.Commit();}
            const auto loadEvent=[&]{return W::SelectStored(eventDb).snapshot;};
            const auto original=loadEvent().attempt;
            const auto nextAttempt=original+1;
            auto recoveryStamp=nextAttempt+1;
            unsigned writes=0;
            auto recordFailure=[&]{++writes;AlterEgo::PublicCatalog::MarkAttempt(eventDb,W::AttemptDataset,nextAttempt);};
            const auto neverStop=[]{return false;};
            const auto runInline=[](auto job,auto){job();return true;};
            const auto run=[&](const std::vector<HR>& replies,int expectedCalls,Result expected){
                auto claim=R::ClaimScope(eventScope,true,AlterEgo::PublicCatalog::Retry);assert(claim);
                int calls=0;
                Result result=Result::Neutral;
                assert(W::LaunchRefresh(claim,runInline,[&]{
                    result=W::RunRefreshAttempt(claim,neverStop,recordFailure,[&](bool& attempted){
                        const auto projection=W::FetchWith(attempted,[&](const char* url){
                            assert(calls<static_cast<int>(replies.size()));
                            assert((std::string(url).find("action=raw")!=std::string::npos)==(calls==1));
                            return replies.at(calls++);
                        },neverStop);
                        assert(!projection.discovered.empty());
                        // The existing merge/store path must retain prior
                        // unsupported phases on successful partial recovery.
                        auto recovered=W::Merge(loadEvent(),projection,recoveryStamp);
                        recovered.attempt=recoveryStamp++;
                        {DB::Transaction tx(eventDb);W::Store(eventDb,recovered);W::StoreDiscovery(eventDb,projection,recovered.attempt);AlterEgo::PublicCatalog::MarkAttempt(eventDb,W::AttemptDataset,recovered.attempt);tx.Commit();}
                        return recovered.complete;
                    });
                    return result;
                }));
                assert(calls==expectedCalls&&result==expected&&!W::busy&&!claim->Active());
            };
            const HR deferred{0,{},false,HD::Deferred};
            const HR cancelled{0,{},true,HD::Cancelled};
            const HR setup{0,{},false,HD::SetupFailure};
            const HR deadline{0,{},false,HD::SetupFailure,true};
            run({deferred},1,Result::Neutral);
            run({cancelled},1,Result::Neutral);
            assert(writes==0&&loadEvent().attempt==original&&W::Status()=="Prior event status"&&!R::InspectScope(eventScope).retrySeconds);
            run({setup,deadline},2,Result::Failed);
            assert(writes==0&&loadEvent().attempt==original&&!R::InspectScope(eventScope).retrySeconds);
            const auto failedStatus=W::Status();
            const auto rejectLaunch=[&]{
                // The real worker registry rejects while stopped, even if
                // a claim and busy admission were already acquired.
                const auto priorAttempt=loadEvent().attempt;
                const auto priorRetry=R::InspectScope(eventScope).outcome;
                const auto priorWrites=writes;
                AlterEgo::Background::WorkerGroup rejected;
                auto claim=R::ClaimScope(eventScope,true);assert(claim);
                bool enteredJob=false;
                assert(!W::LaunchRefresh(claim,[&](auto job,auto failure){return rejected.Launch(job,failure);},[&]{
                    enteredJob=true;return Result::Failed;
                }));
                assert(!enteredJob&&!W::busy&&!claim->Active()&&W::Status()==failedStatus);
                assert(writes==priorWrites&&loadEvent().attempt==priorAttempt&&R::InspectScope(eventScope).outcome==priorRetry);
            };
            rejectLaunch();
            run({HR{503,{},true,HD::Attempted},deferred},2,Result::Failed);
            assert(writes==1&&loadEvent().attempt==nextAttempt&&R::InspectScope(eventScope).retrySeconds>0);
            rejectLaunch();
            assert(R::InspectScope(eventScope).retrySeconds>0);
            run({deferred},1,Result::Neutral);
            assert(writes==1&&loadEvent().attempt==nextAttempt&&W::Status()==failedStatus&&R::InspectScope(eventScope).retrySeconds>0);
            const auto raw=R"AE({"events":{"fixture-group":{"segments":{"7":{"name":"Fixture discovery"}},"sequences":{"partial":[],"pattern":[{"r":7,"d":120}]}}}})AE";
            run({HR{200,"invalid wrapped JSON",true,HD::Attempted},HR{200,raw,true,HD::Attempted}},2,Result::Partial);
            assert(writes==1&&loadEvent().attempt==nextAttempt+1&&W::Status()=="Partial event coverage; prior phases retained");
            const auto retained=loadEvent();
            assert(retained.timers==merged.timers&&retained.verified==merged.verified);
            assert(retained.evidence.at("Fire Elemental").verified==merged.evidence.at("Fire Elemental").verified);
            // Build complete raw source evidence with each registered phase
            // appearing exactly once in a valid 24-hour group sequence.
            W::Json full;full["events"]=W::Json::object();
            for(const auto& phase:W::PhaseIdentities){
                auto& group=full["events"][phase.group];
                if(group.is_null()){
                    group["segments"]=W::Json::object();
                    group["sequences"]["partial"]=W::Json::array();
                    group["sequences"]["pattern"]=W::Json::array();
                }
                auto& sequence=group["sequences"]["partial"];
                const auto id=std::to_string(sequence.size()+1);
                group["segments"][id]={{"name",phase.name}};
                sequence.push_back({{"r",id},{"d",1}});
            }
            for(auto& group:full["events"]){
                auto& sequence=group["sequences"]["partial"];
                sequence.back()["d"]=1441-static_cast<int>(sequence.size());
            }
            run({HR{503,{},true,HD::Attempted},HR{200,full.dump(),true,HD::Attempted}},2,Result::Complete);
            assert(writes==1&&loadEvent().attempt==nextAttempt+2&&loadEvent().verified==nextAttempt+2&&loadEvent().complete);
            assert(!R::InspectScope(eventScope).retrySeconds&&W::Status()=="Event timers up to date");
            R::ResetMetadata();W::SetStatus(previousStatus);
        }
        auto restored=load();
        assert(restored.timers.at("Fire Elemental")==fire.starts&&!restored.complete&&
               restored.evidence.at("Fire Elemental").chatlink==fire.chatlink);
        assert(restored.evidence.at("Kaineng Blackout").verified==newer.verified);
        assert(W::Merge(restored,partial,merged.observed-1).timers==restored.timers);
        // Source may omit a previously reported destination. Do not restamp the old link.
        partial.phases.at("Fire Elemental").chatlink.reset();partial.phases.at("Fire Elemental").location.reset();
        auto missing=W::Merge(restored,partial,merged.observed+1);
        assert(missing.evidence.at("Fire Elemental").chatlink==fire.chatlink&&missing.timers.at("Fire Elemental")==fire.starts);
        assert(missing.evidence.at("Fire Elemental").destinationVerified==restored.evidence.at("Fire Elemental").destinationVerified);
        {DB::Transaction tx(db);W::Store(db,missing);tx.Commit();}
        assert(W::Read(db).evidence.at("Fire Elemental").destinationVerified==restored.evidence.at("Fire Elemental").destinationVerified);
        // The same canonical destination selection is used by the native
        // build adapter: unsupported schedules must not block valid links.
        W::EventProjection destinationOnly;destinationOnly.complete=false;destinationOnly.revision=124;
        auto link=fire;link.starts.clear();link.kind.clear();link.segment="destination-only";
        link.chatlink="[&BEgAAAA=]";link.location=W::DecodeLocation(*link.chatlink);
        destinationOnly.discovered.push_back(link);
        auto changedDestination=W::Merge(missing,destinationOnly,missing.observed+1);
        const auto& priorFire=missing.evidence.at("Fire Elemental");
        const auto& updatedFire=changedDestination.evidence.at("Fire Elemental");
        assert(changedDestination.timers==missing.timers&&changedDestination.verified==missing.verified);
        assert(updatedFire.verified==priorFire.verified&&updatedFire.revision==priorFire.revision);
        assert(updatedFire.segment==priorFire.segment&&updatedFire.kind==priorFire.kind);
        assert(updatedFire.chatlink==link.chatlink&&updatedFire.destinationVerified==missing.observed+1);
        assert(updatedFire.destinationSegment==link.segment&&updatedFire.destinationRevision==124);
        auto ambiguous=destinationOnly;ambiguous.ambiguousLabels.push_back("Fire Elemental");
        auto rejectedDestination=W::Merge(changedDestination,ambiguous,changedDestination.observed+1);
        assert(rejectedDestination.evidence.at("Fire Elemental").destinationVerified==updatedFire.destinationVerified);
        {DB::Transaction tx(db);W::Store(db,changedDestination);tx.Commit();}
        assert(W::Read(db).evidence.at("Fire Elemental").destinationVerified==updatedFire.destinationVerified);
        // Keep the following discovery fixture on the current durable snapshot.
        missing=std::move(changedDestination);
        W::EventProjection discovery;
        auto unknown=fire;unknown.group="unknown-group";unknown.name="Unclassified phase";unknown.category="Test region";
        discovery.discovered.push_back(unknown);
        {DB::Transaction tx(db);W::StoreDiscovery(db,discovery,missing.observed);tx.Commit();}
        assert(db.Scalar("SELECT count(*) FROM wiki_event_discovery WHERE source_name='Unclassified phase'")==1);
        assert(db.Scalar("SELECT count(*) FROM wiki_event_discovery_start")==2);
        discovery.discovered.front().starts.clear();discovery.discovered.front().chatlink.reset();discovery.discovered.front().location.reset();
        {DB::Transaction tx(db);W::StoreDiscovery(db,discovery,missing.observed+1);tx.Commit();}
        assert(db.Scalar("SELECT schedule_at FROM wiki_event_discovery")==missing.observed);
        assert(db.Scalar("SELECT destination_at FROM wiki_event_discovery")==missing.observed);
        assert(W::Read(db).timers.count("Unclassified phase")==0);
        // A timer-only observation has no independently qualified phase facts.
        db.Exec("DELETE FROM wiki_event_destination_evidence; DELETE FROM wiki_event_phase_evidence; DELETE FROM wiki_event_observation;");
        auto legacy=W::Read(db);
        assert(legacy.legacy&&legacy.verified==missing.verified&&!legacy.evidence.at("Fire Elemental").chatlink);
        assert(load().timers==legacy.timers);
        assert(!W::Read(db).legacy);
        db.Exec("DROP TABLE wiki_event_observation;");
        bool rejected=false;
        try{AlterEgo::Cache::WikiCacheConnection incompatible(scratch.path("wiki-events.db"),DB::Connection::OpenMode::Existing);}
        catch(const DB::Error&){rejected=true;}
        assert(rejected&&db.Scalar("SELECT count(*) FROM sqlite_schema WHERE name='wiki_event_observation'")==0);
    }
    {
    using namespace AlterEgo::PublicCatalog;
    assert(Due(0,0,100,false));
    assert(!Due(100,100,101,false));
    assert(!Due(0,100,101,false));
    assert(Due(100,100,101,true));
    assert(Due(100,100,100+Week,false));
    assert(!Due(100,100,100+Week,false,Month));
    assert(Due(100,100,100+Month,false,Month));
    assert(Due(100,100,101,true,Month));
    assert((PlanItems({1,2,3},{1,2},{1},true,false)==std::set<uint32_t>{3}));
    assert((PlanItems({1,2,3},{1,2},{1},true,true)==std::set<uint32_t>{1,3}));
    assert((PlanItems({1,2},{1,2},{1},false,true)==std::set<uint32_t>{1}));
    const auto vaultDefs=ParseObjectives(Json::parse(R"([{"id":20,"title":"Perform 3 Combo Skills in Combat","track":"PvE","acclaim":10}])"));
    assert(vaultDefs.at(20).acclaim==10);
    assert(Kind(Json::parse(R"({"type":"UpgradeComponent","details":{"type":"Default","infusion_upgrade_flags":["Infusion"]}})"))=="Infusion");
    assert(Kind(Json::parse(R"({"type":"UpgradeComponent","details":{"type":"Default","infusion_upgrade_flags":["Enrichment"]}})"))=="Enrichment");
    assert(Kind(Json::parse(R"({"type":"Relic"})"))=="Relic");
    bool badBatch=false;
    try{ValidateBatch(Json::parse(R"([{"id":1,"name":"Test","type":"Relic"}])"),{1,2});}catch(...){badBatch=true;}
    assert(badBatch);
    assert(MissingCatalogRetrySeconds(0,100)==0);
    assert(MissingCatalogRetrySeconds(100,101)==Retry-1);
    assert(MissingCatalogRetrySeconds(100,100+Retry)==0);
    assert(MissingCatalogRetrySeconds(100,99)==Retry);
    Snapshot missingMap;missingMap.upgradeAttempt=100;
    missingMap.freshness["public_item_discovery"]={50,200};
    assert(ItemMapAttempt(missingMap)==200);
    }

    Scratch temp;
    {
        namespace N=AlterEgo::NativeInventory;
        namespace B=AlterEgo::Background;
        namespace R=AlterEgo::RefreshEngine;
        TestSupport::ScratchDirectory fixture("ae-currency");
        const auto root=fixture.dir/"data";
        std::filesystem::create_directories(root);
        const auto path=AlterEgo::Storage::Paths(root.string()).PublicCache();
        std::filesystem::create_directories(path.parent_path());
        {AlterEgo::Cache::PublicCacheConnection db(path.string(),AlterEgo::Database::Connection::OpenMode::Create);}
        assert(B::Workers().Open());R::ResetMetadata();
        std::atomic<int> requests{0},completed{0};std::atomic<bool> entered{false},release{false};
        auto send=[&](const std::string& path){
            assert(path=="/v2/currencies?ids=all");++requests;entered=true;
            TestSupport::WaitUntil([&]{return release.load();});
            return Skinventory::HttpResponse{200,R"([{"id":1,"name":"Coin","order":1,"icon":"coin"},{"id":74,"name":"","description":"","order":114,"icon":"https://render.guildwars2.com/file/1856A01E331452E4C14E4C9CF4F818E3FAEF9B79/3124964.png"}])",true};
        };
        std::thread first([&]{N::RefreshCurrencyDefinitionsWith(root.string(),{1},send);++completed;});
        TestSupport::WaitUntil([&]{return entered.load();});
        std::thread second([&]{N::RefreshCurrencyDefinitionsWith(root.string(),{74},send);++completed;});
        release=true;first.join();second.join();
        assert(requests==1&&completed==2&&!N::MissingCurrencyDefinitions(root.string(),{1,74}));
        assert(N::MissingCurrencyDefinitions(root.string(),{3}));
        N::RefreshCurrencyDefinitionsWith(root.string(),{74},send);assert(requests==1);
        const auto before=AlterEgo::Cache::ReferenceSnapshotTime();
        N::StoreCurrencies(root.string(),N::Json::parse(R"([{"id":74,"name":"Named","order":114,"icon":"named"}])"),before);
        N::StoreCurrencies(root.string(),N::Json::parse(R"([{"id":74,"name":"","order":114,"icon":"actual"}])"),before+2);
        N::StoreCurrencies(root.string(),N::Json::parse(R"([{"id":74,"name":"Stale","order":114,"icon":"stale"}])"),before+1);
        { AlterEgo::Cache::PublicCacheConnection db(AlterEgo::Storage::Paths(root.string()).PublicCache().u8string(),DB::Connection::OpenMode::Existing);
          assert(db.Scalar("SELECT count(*) FROM native_currencies WHERE id=74 AND name='' AND icon='actual' AND sort_order=114")==1); }
        assert(!N::MissingCurrencyDefinitions(root.string(),{74}));
        R::ResetMetadata();B::Workers().RequestStop();B::Workers().JoinAll();
        std::filesystem::remove_all(root);
    }
    {
        namespace P=AlterEgo::PublicCatalog;
        AlterEgo::Cache::PublicCacheConnection db(temp.path("public-catalog.db"),DB::Connection::OpenMode::Create);
        const auto rows=P::Json::parse(R"([
            {"id":1,"name":"Rune","type":"UpgradeComponent","rarity":"Exotic","details":{"type":"Rune","bonuses":["+25 Power"]}},
            {"id":2,"name":"Sigil","type":"UpgradeComponent","rarity":"Exotic","details":{"type":"Sigil","infix_upgrade":{"buff":{"description":"+5% Damage"}}}},
            {"id":3,"name":"Relic","type":"Relic","rarity":"Exotic","description":"Effect"},
            {"id":4,"name":"Infusion","type":"UpgradeComponent","details":{"type":"Default","infusion_upgrade_flags":["Infusion"]}},
            {"id":5,"name":"Enrichment","type":"UpgradeComponent","details":{"type":"Default","infusion_upgrade_flags":["Enrichment"]}}
        ])");
        {
            DB::Transaction tx(db);
            P::StoreUpgrades(db,{1,2,3,4,5,6},rows,100);
            P::StoreObjectives(db,{{20,{"Combo","PvE",10}}},100);
            tx.Commit();
        }
        const auto pets=P::ParsePets(P::Json::parse(R"([{"id":4,"name":"Pet","icon":"url","description":"Pet description","skills":[{"id":100},{"id":101}]}])"));
        const auto legends=P::ParseLegends(P::Json::parse(R"([{"id":"Legend8","code":8,"swap":500,"heal":600,"elite":900,"utilities":[800,700,701]}])"),
            P::Json::parse(R"([{"id":500,"name":"Legendary Entity Stance","icon":"url"}])"));
        {DB::Transaction tx(db);P::StorePets(db,pets,100);P::StoreLegends(db,legends,100);tx.Commit();}
        {
            DB::Transaction tx(db);
            P::StoreItemCatalogFailure(db,"public_item_discovery",{200,P::ItemFailureStage::Batch,42});
            P::StoreItemCatalogFailure(db,"public_item_discovery",{100,P::ItemFailureStage::Index,{}});
            P::StoreItemCatalogFailure(db,"public_upgrades",{300,P::ItemFailureStage::CatalogWrite,{}});
            P::ClearItemCatalogFailure(db,"public_item_discovery",199);
            tx.Commit();
        }
        auto failedCatalog=P::Read(db);
        assert(failedCatalog.itemFailures.size()==2&&failedCatalog.itemFailures.at("public_item_discovery").firstId==42);
        assert(P::DescribeItemCatalogFailure(failedCatalog.itemFailures.at("public_item_discovery")).find("ID 42")!=std::string::npos);
        assert(failedCatalog.upgrades==100&&failedCatalog.index.size()==6);
        {
            using H=Skinventory::HttpResponse;using D=Skinventory::HttpDisposition;
            DB::Transaction tx(db);
            P::MarkAttempt(db,"a1_discovery_attempt",110);
            P::DatasetAttemptEvidence discovery,upgrades;
            for(const auto& response:{H{},H{0,{},false,D::Deferred},H{0,{},true,D::Cancelled}})discovery.Observe(response,120);
            assert(!discovery.Observed()&&discovery.NeutralExit()&&!discovery.Record(db,"a1_discovery_attempt"));
            assert(P::Fresh(db,"a1_discovery_attempt")==110);
            const auto membership=P::ItemScopes(1,{1,2},{1},true,true);
            assert(!membership.discovery&&membership.upgrade);
            const auto newItem=P::ItemScopes(3,{1,2},{1},true,true);
            assert(newItem.discovery&&!newItem.upgrade);
            P::ItemScopeCompletion d(true),u(true);
            d.Observe(3,false,false);u.Observe(1,true,true);
            assert(!d.complete&&!d.failed&&u.complete);
            upgrades.Observe(H{503,{},true,D::Attempted},130);
            upgrades.Observe(H{0,{},false,D::Deferred},140);
            assert(upgrades.Record(db,"a1_upgrades_attempt")&&P::Fresh(db,"a1_upgrades_attempt")==130);
            P::CatalogReadiness(db,"public_pets",140,false,discovery.RetainCoverage());
            assert(P::Fresh(db,"public_pets")==100);
            // Each mixed observation must be newer than the previous recovery.
            // Roll back this fixture so the following row-store case starts at 100.
            for(bool reverse:{false,true}){
                const int64_t failureStamp=reverse?170:150;
                const int64_t recoveryStamp=failureStamp+10;
                P::DatasetAttemptEvidence mixed;
                if(reverse)mixed.Deferred();
                mixed.Observe(H{503,{},true,D::Attempted},failureStamp);
                if(!reverse)mixed.Deferred();
                assert(mixed.Failed()&&!mixed.RetainCoverage());
                P::CatalogReadiness(db,"public_pets",failureStamp,false,mixed.RetainCoverage());
                assert(P::Fresh(db,"public_pets")==0);
                std::string status="earlier failure";
                P::ApplyDatasetOutcome(status,mixed.Outcome(false));
                assert(status=="Refresh failed; cached data retained");
                P::ApplyDatasetOutcome(status,discovery.Outcome(false));
                assert(status=="Refresh failed; cached data retained");
                P::DatasetAttemptEvidence recovered;recovered.Observe(H{200,{},true},recoveryStamp);
                P::CatalogReadiness(db,"public_pets",recoveryStamp,true);
                P::ApplyDatasetOutcome(status,recovered.Outcome(true));
                assert(P::Fresh(db,"public_pets")==recoveryStamp&&status=="Up to date");
                // An older genuine failure cannot invalidate newer coverage.
                P::CatalogReadiness(db,"public_pets",failureStamp,false,mixed.RetainCoverage());
                assert(P::Fresh(db,"public_pets")==recoveryStamp);
            }
        }
        // Production row store, attempt recorder and owner finalization in
        // the same fixture. Roll back to preserve the original pet baseline.
        {
            using H=Skinventory::HttpResponse;
            DB::Transaction tx(db);
            std::set<std::string> busy{"public_pets"};std::map<std::string,std::string> status{{"public_pets","earlier failure"}};
            auto prior=pets;
            P::Pet other{5,"Second","url"};
            prior.push_back(other);P::StorePets(db,prior,110);
            const auto changed=P::ParsePets(P::Json::parse(R"([{"id":4,"name":"Changed","icon":"url"}])"));
            P::DatasetAttemptEvidence closing;closing.Observe(H{200,{},true},120);closing.Deferred();
            P::StorePets(db,changed,120,false,120000000,AlterEgo::Cache::ObservationWriteOrigin::Live,closing.RetainCoverage());
            assert(closing.Record(db,"public_pets_attempt"));
            P::ReleaseDatasetState(busy,status,"public_pets",closing.Outcome(false));
            assert(busy.empty()&&status.at("public_pets")=="earlier failure"&&P::Fresh(db,"public_pets")==110);
            assert(db.Scalar("SELECT request_at FROM reference_record_watermarks WHERE dataset='public_pets' AND id=4")==120000000);
            assert(db.Scalar("SELECT request_at FROM reference_record_watermarks WHERE dataset='public_pets' AND id=5")==110000000);
            P::DatasetAttemptEvidence mixed;const std::set<uint32_t> expected{4,5};
            const auto incomplete=P::NormalizePets(P::Json::parse(R"([{"id":4,"name":"Newer","icon":"url"},{"id":5,"name":123}])"),&expected);
            assert(!incomplete.complete&&incomplete.rows.size()==1);mixed.Observe(H{200,{},true},130);mixed.Unqualified();mixed.Deferred();
            P::StorePets(db,P::ParsePets(incomplete.rows),130,false,130000000,AlterEgo::Cache::ObservationWriteOrigin::Live,mixed.RetainCoverage());
            mixed.Record(db,"public_pets_attempt");busy.insert("public_pets");P::ReleaseDatasetState(busy,status,"public_pets",mixed.Outcome(false));
            assert(P::Fresh(db,"public_pets")==0&&P::Fresh(db,"public_pets_attempt")==130&&P::Read(db).pets.size()==2);
            assert(db.Scalar("SELECT request_at FROM reference_record_watermarks WHERE dataset='public_pets' AND id=5")==110000000);
            AlterEgo::Background::WorkerGroup rejected;busy.insert("public_pets");
            assert(!rejected.Launch([]{assert(false);},[&]{P::ReleaseDatasetState(busy,status,"public_pets",P::DatasetOutcome::Neutral);}));
            assert(busy.empty()&&status.at("public_pets")=="Refresh failed; cached data retained"&&P::Fresh(db,"public_pets_attempt")==130);
            P::DatasetAttemptEvidence local;local.Deferred();local.LocalFailure();busy.insert("public_pets");
            assert(local.Outcome(false)==P::DatasetOutcome::LocalFailure);
            P::ReleaseDatasetState(busy,status,"public_pets",local.Outcome(false));
            assert(busy.empty()&&P::Fresh(db,"public_pets")==0);
            P::DatasetAttemptEvidence complete;complete.Observe(H{200,{},true},140);
            P::StorePets(db,prior,140);complete.Record(db,"public_pets_attempt");busy.insert("public_pets");
            P::ReleaseDatasetState(busy,status,"public_pets",complete.Outcome(true));
            assert(P::Fresh(db,"public_pets")==140&&P::Fresh(db,"public_pets_attempt")==140&&status.at("public_pets")=="Up to date"&&busy.empty());
        }
        {DB::Transaction tx(db);P::ClearItemCatalogFailure(db,"public_item_discovery",200);tx.Commit();}
        assert(P::Read(db).itemFailures.count("public_item_discovery")==0&&P::Read(db).itemFailures.count("public_upgrades")==1);
        {
            namespace R=AlterEgo::Cache::PublicRetry;
            DB::Transaction tx(db);
            R::StoreOutcome(db,"skills",{100,101},{100},200);
            R::StoreOutcome(db,"skills",{101},{},199);
            R::StoreOutcome(db,"items",{123},{},201);
            auto failedIds=R::Read(db);
            assert(failedIds.size()==2&&failedIds[0].dataset=="items"&&failedIds[1].id==101&&failedIds[1].stamp==200);
            R::StoreOutcome(db,"skills",{101},{101},199);
            assert(R::Read(db).size()==2);
            R::StoreOutcome(db,"skills",{101},{101},201);
            assert(R::Read(db).size()==1);
            assert(R::Remaining(1000000,2000000,86400)==86399&&R::Remaining(2000000,1000000,86400)==86400);
            assert(R::Remaining(1000000,86401000000LL,86400)==0);
            tx.Commit();
            AlterEgo::RefreshEngine::ResetMetadata();
            AlterEgo::RefreshEngine::RestoreMetadataFailure("items",123,60);
            assert(AlterEgo::RefreshEngine::ClaimIds("items",{123},false)->ids.empty());
            assert(AlterEgo::RefreshEngine::ClaimIds("items",{123},true)->ids.size()==1);
            AlterEgo::RefreshEngine::ResetMetadata();
        }
        auto saved=P::Read(db);
        assert(saved.pets.size()==1&&saved.pets[0].id==4&&saved.pets[0].icon=="url");
        assert(saved.legends.size()==1&&saved.legends[0].swap==500&&saved.legends[0].icon=="url");
        assert(saved.pets[0].description==std::optional<std::string>("Pet description"));
        assert(P::AssociatedSkills(saved.pets[0])==std::vector<uint32_t>({100,101}));
        assert(P::AssociatedSkills(saved.legends[0])==std::vector<uint32_t>({600,800,700,701,900}));
        const auto refs=P::CompanionSkills(saved.legends[0]);
        assert(refs.size()==6&&refs[0].id==500&&refs[0].role==P::CompanionSkillRole::Invocation);
        assert(refs[1].role==P::CompanionSkillRole::Heal&&refs[2].role==P::CompanionSkillRole::Utility&&refs.back().role==P::CompanionSkillRole::Elite);
        const auto petRefs=P::CompanionSkills(saved.pets[0]);
        assert(petRefs.size()==2&&petRefs[0].role==P::CompanionSkillRole::Pet);
        assert(P::FindPet(saved.pets,4)&&P::FindLegend(saved.legends,8));
        auto absent=P::ParsePets(P::Json::parse(R"([{"id":5,"name":"Unknown"}])"));
        auto empty=P::ParsePets(P::Json::parse(R"([{"id":6,"name":"Empty","skills":[]}])"));
        assert(!absent[0].skills.has_value()&&empty[0].skills.has_value()&&empty[0].skills->empty());
        bool malformed=false;
        try{(void)P::ParsePets(P::Json::parse(R"([{"id":4,"name":"Pet","skills":[{"id":-1}]}])"));}catch(...){malformed=true;}
        assert(malformed&&P::AssociatedSkills(P::Read(db).pets[0])==std::vector<uint32_t>({100,101}));
        assert(P::LegendCode(saved.legends,"Legend8")==8);
        assert(P::LegendCode(saved.legends,"Legend9")==0);
        assert(P::CanonicalLegendCode(13)==1&&P::CanonicalLegendCode(19)==7&&P::CanonicalLegendCode(8)==8);
        const auto skillStamp=100LL*1000000;
        assert(!P::LegendSkillNeedsRefresh(skillStamp,true,100+P::Week-1,false));
        assert(P::LegendSkillNeedsRefresh(skillStamp,true,100+P::Week,false));
        assert(P::LegendSkillNeedsRefresh(skillStamp,true,101,true));
        assert(P::LegendSkillNeedsRefresh(skillStamp,false,101,false));
        assert(P::LegendSkillNeedsRefresh(0,true,101,false));
        assert(!P::ReferenceNeedsRefresh(0,true,101,false,false));
        assert(P::ReferenceNeedsRefresh(0,false,101,false,false));
        assert(P::ReferenceNeedsRefresh(skillStamp,true,100+P::Week,false,true));
        assert(!P::ReferenceNeedsRefresh(skillStamp,true,100+P::Week,false,false));
        assert(P::ReferenceNeedsRefresh(skillStamp,true,101,true,false));
        assert(!P::LegendSkillCovered(skillStamp,skillStamp,true));
        assert(!P::LegendSkillCovered(skillStamp,skillStamp+1,false));
        assert(P::LegendSkillUsable(skillStamp,skillStamp,true,false));
        assert(P::LegendSkillUsable(skillStamp,skillStamp+1,true,true));
        assert(!P::LegendSkillUsable(skillStamp,skillStamp,true,true));
        assert(!P::LegendSkillUsable(0,0,false,true));
        auto partialLegends=P::NormalizeLegends(P::Json::parse(R"([{"id":"Legend8","code":8,"swap":500},{"id":"Legend9","code":9,"swap":501}])"),P::Json::parse(R"([{"id":500,"name":"Invocation"}])"));
        assert(!partialLegends.complete&&partialLegends.rows.size()==1&&partialLegends.rows[0]["id"]=="Legend8");
        const auto legendSource=P::Json::parse(R"([{"id":"Legend8","code":8,"swap":500},{"id":"Legend9","code":9,"swap":501}])");
        assert(P::NormalizeLegendSources(legendSource).complete);
        auto invalidLegend=legendSource;invalidLegend[1]["utilities"]=P::Json::array({-1});
        assert(!P::NormalizeLegendSources(invalidLegend).complete);
        {
            namespace R=AlterEgo::RefreshEngine;
            R::ResetMetadata();auto claim=R::ClaimIds("skills",{501,502},true);
            const auto before=R::IdFailureObservation("skills",501);
            claim->MarkAttempted(claim->ids.begin(),claim->ids.begin()+1);
            claim->MarkFailureEvidence(501);claim.reset();
            assert(R::IdFailureObservation("skills",501)>before&&R::InspectId("skills",501).retrySeconds>0);
            assert(R::IdFailureObservation("skills",502)==R::MetadataRegistry::Clock::time_point{}&&R::InspectId("skills",502).retrySeconds==0);
            R::ResetMetadata();
        }
        assert(P::LegendSkillCovered(skillStamp,skillStamp+1,true));
        bool missingSwap=false;
        try{(void)P::ParseLegends(P::Json::parse(R"([{"id":"Legend8","code":8,"swap":500}])"),P::Json::array());}
        catch(...){missingSwap=true;}
        assert(missingSwap&&P::Read(db).legends[0].swap==500);
        assert(!P::DatasetDue(saved,"public_pets",101,false));
        assert(saved.upgrades==100&&saved.vault==100&&saved.index.size()==6&&saved.entries.size()==5);
        assert(saved.objectives.at(20).title=="Combo");
        for(const char* name:{"public_pets","public_legends","public_stats","public_dyes"}){
            auto policy=saved;policy.freshness[name]={100,0};
            const auto age=std::string(name)=="public_dyes"?P::Month:P::Week;
            assert(!P::DatasetDue(policy,name,100+age-1,false));
            assert(P::DatasetDue(policy,name,100+age,false));
            policy.freshness[name].second=100+age;
            assert(!P::DatasetDue(policy,name,100+age,false));
            assert(P::DatasetDue(policy,name,100+age,true));
            assert(P::DatasetDue(policy,name,100+age+P::Retry,false));
        }
        {
            DB::Transaction tx(db);
            P::StoreIncrementalItems(db,{1,2,3,4,5,6,7},
                P::Json::parse(R"([{"id":7,"name":"New ordinary item","type":"CraftingMaterial"}])"),true,false,200);
            tx.Commit();
        }
        auto discovered=P::Read(db);
        assert(discovered.index.size()==7&&discovered.upgrades==100);
        assert(discovered.freshness.at("public_item_discovery").first==200);
        assert(db.Scalar("SELECT count(*) FROM reference_items WHERE id=7 AND complete=1")==1);
        {
            DB::Transaction tx(db);
            P::StoreIncrementalItems(db,{1,2,3,4,5,6,7},rows,false,true,300);
            tx.Commit();
        }
        assert(P::Read(db).upgrades==300&&P::Read(db).freshness.at("public_item_discovery").first==200);
        assert(db.Scalar("SELECT count(*) FROM reference_items WHERE complete=1")==6);
        bool failed=false;
        try{
            DB::Transaction tx(db);
            auto partial=rows;partial.erase(0);
            P::StoreUpgrades(db,{1,2,3,4,5,6},partial,200);
            tx.Commit();
        }catch(...){failed=true;}
        assert(failed&&P::Read(db).upgrades==300&&P::Read(db).entries.size()==5);
        failed=false;
        try{DB::Transaction tx(db);P::StoreObjectives(db,{},200);tx.Commit();}catch(...){failed=true;}
        assert(failed&&P::Read(db).objectives.size()==1);
        // Partial companion/objective observations preserve previous good records.
        {DB::Transaction tx(db);P::StorePets(db,absent,201,false);P::StoreObjectives(db,{{21,{"Other","PvE",5}}},201,false);tx.Commit();}
        auto partialCatalog=P::Read(db);
        assert(partialCatalog.pets.size()==2&&P::FindPet(partialCatalog.pets,4)&&P::FindPet(partialCatalog.pets,5));
        assert(partialCatalog.objectives.size()==2&&partialCatalog.objectives.count(20)&&partialCatalog.vault==0);
        // Separate database exercises initial and incremental membership without changing other fixture counts.
        {
            AlterEgo::Cache::PublicCacheConnection emptyNames(temp.path("public-catalog-unnamed.db"),DB::Connection::OpenMode::Create);
            auto withUnnamed=rows;withUnnamed.push_back(P::Json{{"id",63366},{"name",""},{"type","UpgradeComponent"},{"details",{{"type","Rune"}}}});
            const std::set<uint32_t> index={1,2,3,4,5,6,63366};
            {DB::Transaction tx(emptyNames);P::StoreUpgrades(emptyNames,index,withUnnamed,100);tx.Commit();}
            auto snapshot=P::Read(emptyNames);assert(snapshot.entries.size()==5&&snapshot.upgradeIds.count(63366)&&snapshot.index==index);
            auto renamed=withUnnamed;renamed.back()["name"]="Named rune";
            {DB::Transaction tx(emptyNames);P::StoreIncrementalItems(emptyNames,index,renamed,false,true,200);tx.Commit();}
            assert(P::Read(emptyNames).entries.size()==6);
            P::Json accepted=P::Json::array();
            {DB::Transaction tx(emptyNames);P::StoreIncrementalItems(emptyNames,index,withUnnamed,false,true,300,nullptr,&accepted);tx.Commit();}
            assert(P::Read(emptyNames).entries.size()==5&&P::Read(emptyNames).upgradeIds.count(63366));
            bool retained=false;for(const auto& row:accepted)if(row.at("id")==63366){assert(row.at("name")=="");retained=true;}assert(retained);
        }
    }
    {
        namespace R=AlterEgo::ExternalResource;
        assert(R::ArtworkUrl("https://wiki.guildwars2.com/images/a/icon.png"));
        assert(R::ArtworkUrl("https://render.guildwars2.com/file/ABC/1.png"));
        assert(!R::ArtworkUrl("https://wiki.guildwars2.com.evil.test/images/a.png"));
        assert(!R::ArtworkUrl("https://wiki.guildwars2.com@evil.test/images/a.png"));
        assert(!R::SafeRedirect("https://wiki.guildwars2.com/api.php","http://wiki.guildwars2.com/api.php"));
        assert(R::SafeRedirect("https://wiki.guildwars2.com/api.php","https://wiki.guildwars2.com/wiki/Page"));
        assert(!R::SafeCacheKey("../escape")&&R::SafeCacheKey("Astral Acclaim"));
        std::string png("\x89PNG\r\n\x1a\n",8);png.resize(33,0);
        png[11]=13;png.replace(12,4,"IHDR");png[19]=32;png[23]=32;
        assert(R::ImageHeader(png));png[16]=1;assert(!R::ImageHeader(png));
        assert(!R::ImageHeader("not an image"));
        assert(!AlterEgo::Untrusted::DisplayText(std::string("visible")+char(0)+"hidden"));
        assert(AlterEgo::Untrusted::DisplayText("one\ntwo",true));
        DB::Connection db(temp.path("sql-security.db"),DB::Connection::OpenMode::Create);
        bool rejected=false;
        try{auto q=db.Prepare("SELECT 1; SELECT 2");}catch(const DB::Error&){rejected=true;}
        assert(rejected);rejected=false;
        try{auto q=db.Prepare("SELECT ?");q.Step();}catch(const DB::Error&){rejected=true;}
        assert(rejected);
        auto q=db.Prepare("SELECT ?");q.BindNull(1);assert(q.Step()&&q.IsNull(0));
    }
    constexpr int id = 0x41454c42;
    {
        DB::Connection db(temp.path("library.db"), DB::Connection::OpenMode::Create);
        DB::Migrate(db, id, 1, Upgrade);
        assert(db.Scalar("PRAGMA user_version") == 1);
        {
            DB::Transaction tx(db);
            auto insert = db.Prepare("INSERT INTO parent VALUES(?,?)");
            insert.Bind(1, std::int64_t(1));
            insert.Bind(2, std::string("literal ' ;") + std::string(1, '\0'));
            insert.Execute();
            tx.Commit();
        }
        {
            DB::Transaction tx(db);
            db.Exec("INSERT INTO parent VALUES(2,'rollback')");
        }
        assert(db.Scalar("SELECT count(*) FROM parent") == 1);
        bool rejected = false;
        try { db.Exec("INSERT INTO child VALUES(1,99)"); }
        catch (const DB::Error&) { rejected = true; }
        assert(rejected);
        db.Exec("INSERT INTO child VALUES(1,1)");
        try {
            DB::Migrate(db, id, 2, [](DB::Connection& c, int) {
                c.Exec("CREATE TABLE incomplete(id INTEGER)");
                throw std::runtime_error("interrupted");
            });
            assert(false);
        } catch (const std::runtime_error&) {}
        assert(db.Scalar("PRAGMA user_version") == 1);
        assert(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE name='incomplete'") == 0);
        DB::Migrate(db, id, 2, Upgrade);
        DB::Connection backup(temp.path("backup.db"), DB::Connection::OpenMode::Create);
        db.BackupTo(backup);
        assert(backup.Scalar("PRAGMA user_version") == 2);
        assert(backup.Scalar("SELECT count(*) FROM child") == 1);
    }
    {
        DB::Connection db(temp.path("library.db"), DB::Connection::OpenMode::Existing);
        DB::Migrate(db, id, 2, Upgrade);
        auto read = db.Prepare("SELECT name FROM parent WHERE id=1");
        assert(read.Step());
        assert(read.Text(0) == std::string("literal ' ;") + std::string(1, '\0'));
        assert(!read.Step());
        db.Verify();
    }
    {
        DB::Connection db(temp.path("foreign.db"), DB::Connection::OpenMode::Create);
        db.Exec("CREATE TABLE unrelated(id INTEGER)");
        bool rejected = false;
        try { DB::Migrate(db, id, 1, Upgrade); }
        catch (const DB::Error&) { rejected = true; }
        assert(rejected);
        assert(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE name='unrelated'") == 1);
    }
    {
        // The private owner accepts only the exact known predecessor for
        // migration, never foreign, malformed, or future schemas.
        namespace Cache=AlterEgo::Cache;
        namespace Storage=AlterEgo::Storage;
        for(const auto& v:std::vector<std::pair<int,int>>{{0x41454348,34},
            {Storage::Rev1::PublicApplicationId,1},{Storage::Rev1::AccountCacheApplicationId,1},
            {Storage::Rev1::AccountCacheApplicationId,3},{Storage::Rev1::AccountCacheApplicationId,4},{0,0}}){
            const auto root=(temp.dir/("private-reject-"+std::to_string(v.first)+"-"+std::to_string(v.second))).u8string();
            const auto path=Storage::Paths(root).AccountCache();
            std::filesystem::create_directories(path.parent_path());
            {
                DB::Connection db(path.u8string(),DB::Connection::OpenMode::Create);
                db.Exec("CREATE TABLE retained(value TEXT);INSERT INTO retained VALUES('retain')");
                db.Exec(("PRAGMA application_id="+std::to_string(v.first)).c_str());
                db.Exec(("PRAGMA user_version="+std::to_string(v.second)).c_str());
            }
            const auto original=Storage::ReadMigrationBytes(path);
            bool rejected=false;
            try{Cache::AccountCacheConnection db(path.u8string(),DB::Connection::OpenMode::Create);}
            catch(const DB::Error&){rejected=true;}
            assert(rejected&&Storage::ReadMigrationBytes(path)==original);
        }
        const auto orphan=Storage::Paths((temp.dir/"private-orphan").u8string()).AccountCache();
        std::filesystem::create_directories(orphan.parent_path());
        Storage::WriteMigrationBytes(orphan.u8string()+"-wal","retain");
        bool rejected=false;
        try{Cache::AccountCacheConnection db(orphan.u8string(),DB::Connection::OpenMode::Create);}
        catch(const DB::Error&){rejected=true;}
        assert(rejected&&!std::filesystem::exists(orphan));
        assert(Storage::ReadMigrationBytes(orphan.u8string()+"-wal")=="retain");
    }
    {
        namespace Cache=AlterEgo::Cache;
        namespace Storage=AlterEgo::Storage;
        const auto root=(temp.dir/"private-wallet-migration").u8string();
        const auto path=Storage::Paths(root).AccountCache();
        std::filesystem::create_directories(path.parent_path());
        {
            DB::Connection db(path.u8string(),DB::Connection::OpenMode::Create);
            DB::Migrate(db,Storage::Rev1::AccountCacheApplicationId,1,Cache::CreateAccountCacheSchema);
            db.Exec("INSERT INTO native_inventory_scopes VALUES('A','Wallet','','Failed',101,100);"
                    "INSERT INTO native_wallet VALUES('A',1,0),('A',2,7);"
                    "INSERT INTO character_snapshot VALUES(1,99);");
        }
        {
            Cache::AccountCacheConnection db(path.u8string(),DB::Connection::OpenMode::Existing);
            assert(db.Scalar("PRAGMA user_version")==Storage::Rev1::AccountCacheSchemaVersion);
            assert(db.Scalar("SELECT count(*) FROM native_wallet")==2);
            assert(db.Scalar("SELECT count(*) FROM native_wallet_provenance WHERE source='api-legacy' AND observed_us=100999999")==2);
            assert(db.Scalar("SELECT count(*) FROM native_wallet_api_fallback")==0);
            assert(db.Scalar("SELECT observed_us FROM native_wallet_api_observations WHERE account='A'")==100999999);
            assert(db.Scalar("SELECT success FROM native_inventory_scopes WHERE account='A'")==100);
            assert(db.Scalar("SELECT last_updated FROM character_snapshot")==99);
            db.Verify();
        }
        {
            Cache::AccountCacheConnection db(path.u8string(),DB::Connection::OpenMode::Existing);
            assert(db.Scalar("SELECT count(*) FROM native_wallet_provenance")==2);
            // A persistent unexpected schema object is not a supported layout.
            db.Exec("CREATE TRIGGER unexpected_wallet_trigger BEFORE INSERT ON native_wallet BEGIN SELECT RAISE(ABORT,'unexpected'); END");
            bool rejected=false;
            try{Cache::AccountCacheConnection incompatible(path.u8string(),DB::Connection::OpenMode::Existing);}
            catch(const DB::Error&){rejected=true;}
            assert(rejected);
            db.Exec("DROP TRIGGER unexpected_wallet_trigger");
            assert(db.Scalar("SELECT count(*) FROM native_wallet")==2);
            db.Verify();
        }
    }
    {
        namespace C=AlterEgo::Cache;
        namespace S=AlterEgo::Storage;
        namespace N=AlterEgo::NativeInventory;
        const auto root=(temp.dir/"private-wallet-v15-migration").u8string();
        const auto path=S::Paths(root).AccountCache();
        std::filesystem::create_directories(path.parent_path());
        {
            DB::Connection db(path.u8string(),DB::Connection::OpenMode::Create);
            DB::Migrate(db,S::Rev1::AccountCacheApplicationId,15,C::UpgradeAccountCacheSchema);
            db.Exec("INSERT INTO native_inventory_scopes VALUES('A','Wallet','','Ready',100,100);"
                    "INSERT INTO native_wallet VALUES('A',1,0),('A',2,7);"
                    "INSERT INTO native_wallet_api_observations(account,observed_us) VALUES('A',100000001);"
                    "INSERT INTO native_wallet_provenance VALUES('A',1,'live',101000001),('A',2,'api',100000001);");
        }
        const auto read=[&]{
            C::AccountCacheConnection db(path.u8string(),DB::Connection::OpenMode::Existing);
            auto p=N::ReadPrivateProjection(db);db.Verify();return p.wallet;
        };
        auto balances=read();
        assert(balances.size()==2&&balances[0].source==N::WalletEvidence::Live&&!balances[0].apiFallback);
        assert(balances[1].source==N::WalletEvidence::Api&&balances[1].value==7);
        assert(N::RecordLiveWallet(root,"A",101000002,{{1,5},{2,0}}));
        balances=read();
        assert(!balances[0].apiFallback&&balances[1].apiFallback&&balances[1].apiFallback->value==7);
        const std::vector<N::CurrencyBalance> api{{1,12},{2,0}};
        N::RecordWallet(root,{"A","Wallet","","Ready",101,101},&api,101000000);
        balances=read();
        assert(balances[0].value==5&&balances[0].apiFallback&&balances[0].apiFallback->value==12);
        assert(balances[1].value==0&&balances[1].apiFallback&&balances[1].apiFallback->value==0);
    }
    {
        namespace Cache = AlterEgo::Cache;
        const auto root = temp.dir.u8string();
        assert(!Cache::ReadAchievements(root, "Account.1234"));
        assert(!std::filesystem::exists(AlterEgo::NativeLibrary::Paths(root).AccountCache()));
        Cache::AchievementSnapshot first;
        first.fetchedAt = 100;
        for (uint32_t id = 1; id <= 5000; ++id) {
            Cache::AchievementProgress p;
            p.id = id; p.current = 2; p.max = 3; p.completed_bits = {0, 2};
            first.entries.emplace(id, p);
        }
        assert(Cache::WriteAchievements(root, "Account.1234", first));
        {
            const auto path=AlterEgo::Storage::Paths(root).AccountCache();
            Cache::AccountCacheConnection db(path.u8string(),DB::Connection::OpenMode::Existing);
            assert(db.Scalar("PRAGMA application_id")==AlterEgo::Storage::Rev1::AccountCacheApplicationId);
            assert(db.Scalar("PRAGMA user_version")==AlterEgo::Storage::Rev1::AccountCacheSchemaVersion&&db.Scalar("PRAGMA synchronous")==1);
            assert(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE name IN ('reference_items','commerce_latest_prices','accounts','public_vault_season')")==0);
            auto mode=db.Prepare("PRAGMA journal_mode");assert(mode.Step()&&mode.Text(0)=="wal");
        }
        auto other = first;
        other.entries.clear();
        assert(Cache::WriteAchievements(root, "Account_1234", other));
        auto read = Cache::ReadAchievements(root, "Account.1234");
        assert(read && read->entries.size() == 5000 && read->fetchedAt == 100);
        assert(read->entries.at(1).completed_bits == std::set<uint32_t>({0,2}));
        assert(Cache::ReadAchievements(root, "Account_1234")->entries.empty());
        assert(!Cache::ReadAchievements(root, "Unknown.0000"));
        const auto verified=Cache::AchievementSnapshotKind::Verified;
        assert(!Cache::ReadAchievements(root,"Account.1234",verified)); // no projection promotion
        auto raw=first;raw.fetchedAt=102;raw.entries.at(1).current=1;
        assert(Cache::WriteAchievements(root,"Account.1234",raw,verified));
        assert(Cache::ReadAchievements(root,"Account.1234",verified)->entries.at(1).current==1);
        assert(Cache::ReadAchievements(root,"Account.1234")->entries.at(1).current==2);
        assert(!Cache::ReadAchievements(root,"Account_1234",verified));
        {
            Cache::AchievementSnapshot projection;projection.fetchedAt=200;projection.observedUs=199000001;
            Cache::AchievementProgress row;row.id=1;row.current=0;row.repeated=3;row.sourceFields=Cache::AchievementProgress::Current|Cache::AchievementProgress::Repeated;
            projection.entries.emplace(1,row);
            assert(Cache::WriteAchievements(root,"Rollover",projection));
            auto saved=Cache::ReadAchievements(root,"Rollover");
            assert(saved&&saved->observedUs==projection.observedUs&&saved->entries.at(1).current==0&&saved->entries.at(1).sourceFields==row.sourceFields);
            assert(!Cache::PreferVerifiedAchievement(projection,saved->fetchedAt,saved->observedUs,true));
            auto newer=projection;newer.observedUs++;
            assert(Cache::WriteAchievements(root,"Rollover",newer,verified));
            auto verifiedRead=Cache::ReadAchievements(root,"Rollover",verified);
            assert(verifiedRead&&Cache::PreferVerifiedAchievement(*verifiedRead,saved->fetchedAt,saved->observedUs,true));
            const auto observed=Cache::AchievementFacts(&*verifiedRead,1);
            assert(observed.present&&observed.current==0&&observed.repeated==3&&observed.done==false&&!observed.maximum);
            const auto sparse=Cache::AchievementFacts(&*verifiedRead,2);
            assert(!sparse.present&&sparse.current==0&&sparse.repeated==0&&sparse.done==false&&!sparse.maximum);
            const auto unavailable=Cache::AchievementFacts(nullptr,1);
            assert(!unavailable.done&&!unavailable.current&&!unavailable.repeated);
            assert(Cache::PreferVerifiedAchievement(*verifiedRead,saved->fetchedAt,0,true));
            assert(Cache::WriteAchievements(root,"Rollover",newer));
            assert(!Cache::WriteAchievements(root,"Rollover",projection));
        }
        assert(!Cache::WriteAchievements(root,"Account.1234",first,verified));
        raw.fetchedAt=103;raw.entries.at(1).id=2;
        bool badRaw=false;
        try{Cache::WriteAchievements(root,"Account.1234",raw,verified);}catch(...){badRaw=true;}
        assert(badRaw&&Cache::ReadAchievements(root,"Account.1234",verified)->fetchedAt==102);
        assert(!Cache::ReadVaultSeason(root));
        assert(Cache::WriteVaultSeason(root,{100,1000}));
        assert(!Cache::WriteVaultSeason(root,{101,101}));
        assert(!Cache::WriteVaultSeason(root,{99,2000}));
        auto season=Cache::ReadVaultSeason(root);
        assert(season&&season->verifiedAt==100&&season->end==1000);
        assert(Cache::WriteVaultSeason(root,{1001,2000}));
        assert(Cache::ReadVaultSeason(root)->end==2000);
        first.fetchedAt = 99;
        assert(!Cache::WriteAchievements(root, "Account.1234", first));
        first.fetchedAt = 101;
        first.entries.at(1).id = 2;
        bool rejected = false;
        try { Cache::WriteAchievements(root, "Account.1234", first); }
        catch (const std::runtime_error&) { rejected = true; }
        assert(rejected);
        read = Cache::ReadAchievements(root, "Account.1234");
        assert(read && read->fetchedAt == 100 && read->entries.size() == 5000);
        std::filesystem::remove_all(AlterEgo::NativeLibrary::Paths(root).PublicCache().parent_path());
        assert(!Cache::ReadAchievements(root, "Account.1234"));
        assert(!Cache::ReadAchievements(root,"Account.1234",verified));
        assert(!Cache::ReadVaultSeason(root));
        assert(std::filesystem::exists(temp.path("library.db")));
    }
    {
        namespace Storage = AlterEgo::Storage;
        const auto root = temp.dir.u8string();
        const Storage::Paths paths(root);
        const auto experimental=paths.base/"character_activity.json";
        Storage::WriteMigrationBytes(experimental,"{}");
        const auto canonical=Storage::CanonicalFile(root,"character_activity.json");
        assert(canonical==(paths.ConfigDirectory()/"character_activity.json").u8string());
        assert(!std::filesystem::exists(std::filesystem::u8path(canonical))&&Storage::ReadMigrationBytes(experimental)=="{}");
        const auto legacy = paths.base/"login_times.json";
        const std::string original = R"({"Hero":123})";
        Storage::WriteMigrationBytes(legacy,original);
        const auto moved = Storage::OriginalLoginHistoryPath(root);
        assert(moved == (paths.LibraryDirectory()/"login_times.json").u8string());
        assert(Storage::ReadMigrationBytes(std::filesystem::u8path(moved)) == original);
        assert(!std::filesystem::exists(legacy));
        Storage::WriteMigrationBytes(std::filesystem::u8path(moved),R"({"Hero":456})");
        Storage::WriteMigrationBytes(legacy,original);
        assert(Storage::OriginalLoginHistoryPath(root) == moved);
        assert(Storage::ReadMigrationBytes(std::filesystem::u8path(moved)) == R"({"Hero":456})");
        assert(Storage::ReadMigrationBytes(legacy) == original);
        bool archived=false;
        for (const auto& entry:std::filesystem::directory_iterator(paths.Migration()))
            if (std::filesystem::exists(entry.path()/"login_times.json"))
                archived |= Storage::ReadMigrationBytes(entry.path()/"login_times.json")==original;
        assert(archived);
        const auto pinned=Storage::CanonicalFile(root,"ach_tracked.json");
        assert(pinned==(paths.LibraryDirectory()/"ach_tracked.json").u8string());
        Storage::WriteMigrationBytes(std::filesystem::u8path(pinned),R"({"pinned":[7]})");
        std::filesystem::remove_all(paths.CacheDirectory());
        assert(Storage::ReadMigrationBytes(std::filesystem::u8path(pinned))==R"({"pinned":[7]})");
    }
    {
        namespace Cache = AlterEgo::Cache;
        using D=Cache::AchievementDataset;
        using J=Cache::Json;
        const auto root=temp.dir.u8string();
        J defs={{"1",{{"id",1},{"name","Collection"},{"description","d"},{"requirement","r"},
            {"icon_url","url"},{"type","Default"},{"max_count",2},{"total_ap",3},
            {"flags",J::array({"Permanent","Hidden"})},{"prerequisites",J::array({4,5})},
            {"bits",J::array({{{"type","Item"},{"item_id",42},{"text","first"}},{{"type","Text"},{"item_id",0},{"text","second"}}})}}}};
        assert(Cache::WriteCatalog(root,D::Definitions,defs));
        assert(Cache::ReadCatalog(root,D::Definitions)==defs);
        J malformed=defs;malformed["1"]["id"]=2;
        assert(!Cache::WriteCatalog(root,D::Definitions,malformed));
        assert(Cache::ReadCatalog(root,D::Definitions)==defs);
        const J raw={{"id",1},{"name","Collection"},{"description","d"},{"requirement","r"},{"type","Default"},
            {"flags",J::array()},{"tiers",J::array({{{"count",1},{"points",1}},{{"count",2},{"points",2}}})},
            {"rewards",J::array({{{"type","Mastery"},{"id",5},{"region","Tyria"}},{{"type","Item"},{"id",42},{"count",2}}})},
            {"point_cap",0},{"locked_text",""},
            {"bits",J::array({J::object(),{{"type","Text"},{"text",""}},{{"type",nullptr},{"id",nullptr}},{{"type","Item"},{"id",42}}})}};
        const auto parsed=AlterEgo::AchievementDefinitions::ParseApi(raw);
        assert(parsed.bits.size()==4&&parsed.bits[0].type.empty()&&parsed.bits[3].item_id==42);
        const auto expanded=AlterEgo::AchievementDefinitions::EncodeObservation(AlterEgo::AchievementDefinitions::ParseApi(raw),raw);
        J observations={{"1",expanded}};
        assert(Cache::WriteCatalog(root,D::Definitions,observations));
        assert(Cache::ReadCatalog(root,D::Definitions)==observations);
        assert(expanded.at("bits").at(0)==J::object()&&expanded.at("bits").at(2).at("item_id").is_null());
        auto badBit=observations;badBit["1"]["bits"][0]["type"]=17;
        assert(!Cache::WriteCatalog(root,D::Definitions,badBit));
        assert(Cache::ReadCatalog(root,D::Definitions)==observations);
        auto absent=raw;absent.erase("bits");
        auto absentRow=AlterEgo::AchievementDefinitions::EncodeObservation(AlterEgo::AchievementDefinitions::ParseApi(absent),absent);
        assert(!absentRow.contains("bits"));
        for(const auto& value:{J(nullptr),J::array()}){
            auto variant=raw;variant["bits"]=value;
            auto row=AlterEgo::AchievementDefinitions::EncodeObservation(AlterEgo::AchievementDefinitions::ParseApi(variant),variant);
            J snapshot={{"1",row}};
            assert(Cache::WriteCatalog(root,D::Definitions,snapshot)&&Cache::ReadCatalog(root,D::Definitions)==snapshot);
        }
        assert(Cache::WriteCatalog(root,D::Definitions,J{{"1",absentRow}}));
        assert(!Cache::ReadCatalog(root,D::Definitions)->at("1").contains("bits"));
        assert(Cache::WriteCatalog(root,D::Definitions,observations));
        auto noType=raw;noType.erase("type");
        const auto untyped=AlterEgo::AchievementDefinitions::ParseApi(noType);
        assert(untyped.type.empty()&&untyped.id==1&&untyped.max_count==2&&untyped.total_ap==3);
        const J untypedRows={{"1",AlterEgo::AchievementDefinitions::EncodeObservation(untyped,noType)}};
        assert(Cache::WriteCatalog(root,D::Definitions,untypedRows));
        assert(Cache::ReadCatalog(root,D::Definitions)==untypedRows&&untypedRows.at("1").at("type")=="");
        auto blankType=raw;blankType["type"]="";
        assert(AlterEgo::AchievementDefinitions::ParseApi(blankType).type.empty());
        for(const auto& bad:{J(nullptr),J(17),J::array()}){
            auto malformedType=raw;malformedType["type"]=bad;bool rejected=false;
            try{(void)AlterEgo::AchievementDefinitions::ParseApi(malformedType);}catch(...){rejected=true;}
            assert(rejected);
        }
        assert(Cache::WriteCatalog(root,D::Definitions,observations));
        // Live repeatable achievements can explicitly report point_cap=-1.
        namespace AD=AlterEgo::AchievementDefinitions;
        static_assert(AlterEgo::PublicSource::ResponseStatus(200,false));
        static_assert(AlterEgo::PublicSource::ResponseStatus(206,true));
        static_assert(!AlterEgo::PublicSource::ResponseStatus(206,false));
        static_assert(!AlterEgo::PublicSource::ResponseStatus(429,true));
        assert(AlterEgo::PublicSource::ResponseStatusForRequest(206,"/v2/achievements?ids=1,2"));
        assert(AlterEgo::PublicSource::ResponseStatusForRequest(206,"/v2/items?lang=en&ids=all"));
        assert(!AlterEgo::PublicSource::ResponseStatusForRequest(206,"/v2/achievements?lang=en"));
        auto unlimited=raw;unlimited["id"]=2;unlimited["point_cap"]=-1;
        auto invalidCap=raw;invalidCap["id"]=3;invalidCap["point_cap"]=-2;
        std::map<uint32_t,AD::Ptr> qualified;
        const auto batch=AD::NormalizeApiBatch({1,2,3},J::array({raw,unlimited,invalidCap}),&qualified);
        assert(!batch.complete&&batch.rows.size()==2&&qualified.size()==2&&!qualified.count(3));
        J partial=J::object();
        for(const auto& row:batch.rows)partial[std::to_string(row.at("id").get<uint32_t>())]=row;
        assert(partial.at("2").at("point_cap")==-1);
        assert(Cache::WriteCatalog(root,D::Definitions,partial)&&Cache::ReadCatalog(root,D::Definitions)==partial);
        for(const auto& bad:{J(-2),J(nullptr),J("-1"),J(2147483648ULL)}){
            auto malformed=unlimited;malformed["point_cap"]=bad;
            assert(AD::NormalizeApiBatch({2},J::array({malformed})).rows.empty());
        }
        assert(AD::NormalizeApiBatch({1,2},J::array({raw,unlimited})).complete);
        {
            namespace R=AlterEgo::RefreshEngine;namespace B=AlterEgo::Background;
            namespace N=AlterEgo::AchievementNames;
            using H=Skinventory::HttpResponse;using HD=Skinventory::HttpDisposition;
            TestSupport::ScratchDirectory fixture("ae-achievement-outcomes");
            const auto ownerRoot=fixture.dir.u8string();
            B::Workers().Open();R::ResetMetadata();
            unsigned published=0,sends=0;
            AD::Configure(ownerRoot,{},[&](const AD::Ptr&){++published;});
            const std::vector<uint32_t> ids{101};
            const auto acquire=[&](const H& response,N::RetrievalEvidence& evidence){
                return AD::AcquirePlanned(ids,AD::MakePlan(ids,true,false),true,[&](const std::string&){++sends;return response;},&evidence);
            };
            N::RetrievalEvidence failure;
            assert(acquire(H{503,{},true,HD::Attempted},failure).empty()&&failure.failed);
            const auto prior=R::IdRetryDeadline(Cache::AchievementDefinitionWatermark,101);
            const auto observedNow=std::time(nullptr);
            const auto failedScope=AD::Inspect({101,999,101},observedNow);
            assert(failedScope.count==2&&failedScope.failed==1&&failedScope.confirmed==0&&failedScope.retryDeadline>observedNow);
            assert(AD::Inspect({999},observedNow).failed==0);
            std::string error="prior";int64_t retryAt=100;
            for(const auto& neutral:{H{},H{0,{},false,HD::Deferred},H{0,{},false,HD::Cancelled},H{0,{},true,HD::Cancelled}}){
                N::RetrievalEvidence evidence;assert(acquire(neutral,evidence).empty()&&!evidence.failed);
                assert(R::IdRetryDeadline(Cache::AchievementDefinitionWatermark,101)==prior);
                assert(AD::Inspect(ids,std::time(nullptr)).failed==1);
                N::ApplyNameIndexOutcome(error,retryAt,"",true,200);assert(error=="prior"&&retryAt==100);
            }
            auto recovered=raw;recovered["id"]=101;
            N::RetrievalEvidence recovery;
            assert(acquire(H{200,J::array({recovered}).dump(),true,HD::Attempted},recovery).size()==1&&!recovery.failed&&published==1);
            assert(R::InspectId(Cache::AchievementDefinitionWatermark,101).retrySeconds==0);
            const auto recoveredScope=AD::Inspect(ids,std::time(nullptr));
            assert(recoveredScope.failed==0&&recoveredScope.current==1&&recoveredScope.retryDeadline==0);
            N::ApplyNameIndexOutcome(error,retryAt,"",false,200);assert(error.empty()&&retryAt==0);
            const auto count=sends;
            assert(AD::AcquirePlanned(ids,AD::MakePlan(ids,false,false),false,[&](const std::string&){++sends;return H{};}).size()==1&&sends==count);
            auto other=raw;other["id"]=102;
            std::vector<uint32_t> mixed{102,103};
            N::RetrievalEvidence incomplete;
            assert(AD::AcquirePlanned(mixed,AD::MakePlan(mixed,true,false),true,[&](const std::string&){return H{206,J::array({other}).dump(),true,HD::Attempted};},&incomplete).empty()&&incomplete.failed&&published==2);
            assert(R::InspectId(Cache::AchievementDefinitionWatermark,102).retrySeconds==0&&R::InspectId(Cache::AchievementDefinitionWatermark,103).retrySeconds>0);
            const auto mixedScope=AD::Inspect(mixed,std::time(nullptr));
            assert(mixedScope.confirmed==1&&mixedScope.failed==1&&mixedScope.missing);
            AD::Configure(ownerRoot,{},{});
            R::ResetMetadata();B::Workers().RequestStop();B::Workers().JoinAll();
        }
        assert(Cache::WriteCatalog(root,D::Definitions,observations));
        auto inconsistent=observations;inconsistent["1"]["total_ap"]=4;
        assert(!Cache::WriteCatalog(root,D::Definitions,inconsistent));
        assert(Cache::ReadCatalog(root,D::Definitions)==observations);
        J groups={{"fetch_time",100},{"groups",J::array({{{"id","g"},{"name","Group"},
            {"description","d"},{"order",0},{"categories",J::array({2,1})}}})},
            {"categories",{{"1",{{"id",1},{"name","Category"},{"description","d"},
                {"order",1},{"icon_url","url"},{"achievements",J::array({9,8,7})}}}}}};
        assert(Cache::WriteCatalog(root,D::Groups,groups));
        assert(Cache::ReadCatalog(root,D::Groups)==groups);
        auto partialGroups=groups;partialGroups["fetch_time"]=101;partialGroups["groups"]=J::array();
        J committed;
        AlterEgo::AchievementNames::RetrievalEvidence neutralGroup;
        assert(Cache::WriteCatalog(root,D::Groups,partialGroups,0,false,&committed,neutralGroup.RetainCoverage(true,false)));
        assert(committed.at("fetch_time")==100&&Cache::ReadCatalog(root,D::Groups)==groups);
        AlterEgo::AchievementNames::RetrievalEvidence failedGroup;failedGroup.failed=true;
        assert(Cache::WriteCatalog(root,D::Groups,partialGroups,0,false,&committed,failedGroup.RetainCoverage(true,false)));
        assert(committed.at("fetch_time")==0&&committed.at("groups")==groups.at("groups")&&committed.at("categories")==groups.at("categories"));
        auto recovery=groups;recovery["fetch_time"]=102;
        assert(Cache::WriteCatalog(root,D::Groups,recovery));
        namespace N=AlterEgo::AchievementNames;
        const auto invalidMembership=N::NormalizeGroupCatalog(J::array({"g"}),J::array({{{"id","g"},{"name","New Group"},{"categories",J::array({1,2})}}}),
            J::array({1}),J::array({{{"id",1},{"name","New Category"},{"achievements",J::array({9})}}}),false);
        assert(invalidMembership.groupsQualified&&invalidMembership.categoriesQualified&&invalidMembership.membershipInvalid&&!invalidMembership.complete);
        N::RetrievalEvidence membership;membership.failed=invalidMembership.membershipInvalid;
        auto mixedGroup=invalidMembership.projection;mixedGroup["fetch_time"]=103;
        assert(Cache::WriteCatalog(root,D::Groups,mixedGroup,0,false,&committed,membership.RetainCoverage(true,false)));
        assert(committed.at("fetch_time")==0&&committed.at("groups")[0].at("name")=="New Group"&&committed.at("categories").contains("1"));
        recovery["fetch_time"]=104;assert(Cache::WriteCatalog(root,D::Groups,recovery)&&Cache::ReadCatalog(root,D::Groups)==recovery);
        groups["fetch_time"]=99;assert(!Cache::WriteCatalog(root,D::Groups,groups));
        J names={{"1","Name"},{"2","Other"}};
        AlterEgo::Storage::WriteMigrationBytes(AlterEgo::Storage::Paths(root).base/"ach_name_index.json",names.dump());
        assert(!Cache::ReadCatalog(root,D::Names));
        assert(AlterEgo::Storage::ReadMigrationBytes(AlterEgo::Storage::Paths(root).base/"ach_name_index.json")==names.dump());
        assert(Cache::ReadNameIndexVerification(root)==0);
        assert(Cache::WriteCatalog(root,D::Names,names,100));
        assert(Cache::ReadCatalog(root,D::Names)==names);
        assert(Cache::ReadNameIndexVerification(root)==100);
        auto more=names;more["3"]="New";
        assert(Cache::WriteCatalog(root,D::Names,more));
        assert(Cache::ReadNameIndexVerification(root)==100);
        auto invalid=more;invalid["1"]=nullptr;
        assert(!Cache::WriteCatalog(root,D::Names,invalid,200));
        assert(Cache::ReadCatalog(root,D::Names)==more);
        assert(Cache::ReadNameIndexVerification(root)==100);
        auto blankNames=more;blankNames["1"]="";
        assert(Cache::WriteCatalog(root,D::Names,blankNames,200));
        assert(Cache::ReadCatalog(root,D::Names)==blankNames);
        assert(Cache::ReadNameIndexVerification(root)==200);
        // Retired reference tables are absent from direct Rev 1 creation.
        DB::Connection db(AlterEgo::Storage::Paths(root).PublicCache().u8string(),DB::Connection::OpenMode::Existing);
        assert(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE name IN ('hero_challenges','character_hero_points','achievement_waypoints')")==0);
    }
    {
        // Former mixed schemas, foreign owners, newer schemas and blank
        // files are rejected byte-for-byte, not upgraded or overwritten.
        namespace Cache=AlterEgo::Cache;
        namespace Storage=AlterEgo::Storage;
        for(const auto& v:std::vector<std::pair<int,int>>{{0x41454348,13},{0x41454348,34},
            {Storage::Rev1::RetiredPublicApplicationId,1},{Storage::Rev1::WikiApplicationId,1},
            {Storage::Rev1::PublicApplicationId,1},{Storage::Rev1::AccountCacheApplicationId,1},{Storage::Rev1::PublicApplicationId,2},{0,0}}){
            const auto root=(temp.dir/("public-reject-"+std::to_string(v.first)+"-"+std::to_string(v.second))).u8string();
            const auto path=Storage::Paths(root).PublicCache();
            std::filesystem::create_directories(path.parent_path());
            {DB::Connection db(path.u8string(),DB::Connection::OpenMode::Create);
             db.Exec("CREATE TABLE retained(value TEXT);INSERT INTO retained VALUES('retain')");
             db.Exec(("PRAGMA application_id="+std::to_string(v.first)).c_str());
             db.Exec(("PRAGMA user_version="+std::to_string(v.second)).c_str());}
            const auto bytes=Storage::ReadMigrationBytes(path);
            bool rejected=false;
            try{Cache::PublicCacheConnection db(path.u8string(),DB::Connection::OpenMode::Create);}
            catch(const DB::Error&){rejected=true;}
            assert(rejected&&Storage::ReadMigrationBytes(path)==bytes);
            rejected=false;
            try{Storage::MaintenanceDetail::InvalidateDatabase(path,Storage::CacheOperation::PublicCatalog);}
            catch(const DB::Error&){rejected=true;}
            assert(rejected&&Storage::ReadMigrationBytes(path)==bytes);
        }
        const auto root=(temp.dir/"public-clean-v1").u8string();
        const Storage::Paths paths(root);
        std::filesystem::create_directories(paths.CacheDirectory());
        assert(Cache::WriteCatalog(root,Cache::AchievementDataset::Names,Cache::Json{{"1","Retain"}},100));
        Cache::PublicCacheConnection db(paths.PublicCache().u8string(),DB::Connection::OpenMode::Existing);
        assert(db.Scalar("PRAGMA application_id")==Storage::Rev1::PublicApplicationId);
        assert(db.Scalar("PRAGMA user_version")==1&&db.Scalar("PRAGMA synchronous")==1);
        assert(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE type='table'")==68);
        assert(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE name GLOB 'wiki_*'")==0);
        assert(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE type='table' AND name GLOB 'geography_*'")==5);
        assert(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE name IN ('character_rows','native_inventory_slots','achievement_progress','commerce_latest_prices','accounts')")==0);
        namespace A=AlterEgo::AdditionalCatalog;
        const auto index=A::Json::array({1,2});
        const auto rows=A::Json::parse(R"([{"id":1,"name":"Glider","order":0,"unlock_items":[],"default_dyes":[null,0,42]},{"id":2,"name":"","description":null}])");
        {DB::Transaction tx(db);assert(A::Store(db,"gliders",index,rows,100));tx.Commit();}
        A::Verify(db,"gliders",index,100);
        auto stored=A::Read(db,"gliders");
        assert(A::Decode("gliders",stored.definitions[0])==rows[0]&&A::Decode("gliders",stored.definitions[1])==rows[1]);
        {DB::Transaction tx(db);assert(!A::Store(db,"gliders",index,rows,99));tx.Commit();}
        bool bad=false;
        {DB::Transaction tx(db);auto partial=rows;partial.erase(1);assert(A::Store(db,"gliders",index,partial,101));tx.Commit();}
        auto partial=A::Read(db,"gliders");assert(partial.stamp==0&&partial.definitions.size()==2&&partial.recordStamps.at("1")==101&&partial.recordStamps.at("2")==100);
        {DB::Transaction tx(db);assert(A::Store(db,"gliders",index,rows,102));tx.Commit();}
        A::Verify(db,"gliders",index,102);
        // A neutral closing index preserves the earlier complete observation
        // while still committing individually qualified rows at their own age.
        {
            namespace P=AlterEgo::PublicCatalog;
            P::DatasetAttemptEvidence evidence;
            unsigned calls=0;
            const auto neutral=A::Acquire("gliders",[&](const std::string&){
                if(++calls==3){evidence.Observe({0,{},false,Skinventory::HttpDisposition::Deferred},103);throw std::runtime_error("deferred");}
                evidence.Observe({200,{},true},103);return calls==1?index:rows;
            },[]{return int64_t(103);},[]{});
            assert(!neutral.complete&&neutral.rows==rows&&evidence.NeutralExit());
            DB::Transaction tx(db);
            assert(A::Store(db,"gliders",neutral.index,neutral.rows,neutral.stamp,neutral.complete,nullptr,false,evidence.RetainCoverage()));
            assert(A::Stamp(db,"gliders")==102&&A::Read(db,"gliders").recordStamps.at("1")==103);
            P::DatasetAttemptEvidence mixed;unsigned mixedCalls=0;
            auto incomplete=A::Acquire("gliders",[&](const std::string&){
                if(++mixedCalls==3){mixed.Deferred();throw std::runtime_error("deferred");}
                mixed.Observe({200,{},true},104);
                return mixedCalls==1?index:A::Json::array({rows[0]});
            },[]{return int64_t(104);},[]{});
            if(incomplete.sourceIncomplete)mixed.Unqualified();
            assert(!incomplete.complete&&!mixed.RetainCoverage());
            assert(A::Store(db,"gliders",incomplete.index,incomplete.rows,incomplete.stamp,incomplete.complete,nullptr,false,mixed.RetainCoverage()));
            auto retained=A::Read(db,"gliders");
            assert(retained.stamp==0&&retained.recordStamps.at("1")==104&&retained.recordStamps.at("2")==103);
            // Roll back to keep the existing fixture's later expectations.
        }
        bad=false;try{auto malformed=rows;malformed[0]["private_account"]="not allowed";(void)A::ProjectCatalog("gliders",index,malformed);}catch(...){bad=true;}assert(bad);
        {DB::Transaction tx(db);db.Exec("DELETE FROM public_additional_values WHERE dataset='gliders' AND id='1' AND field='default_dyes' AND ordinal=1");bad=false;try{A::Verify(db,"gliders",index,102);}catch(...){bad=true;}assert(bad);}
        A::Verify(db,"gliders",index,102);
        // Modern mount GUIDs are optional source strings, not new identities.
        const auto mountTypes=A::Json::parse(R"([{"id":"raptor","name":"Raptor","guid":"source-guid","skins":[3,4]},{"id":"skimmer","name":"","guid":null},{"id":"springer","name":"Springer"}])");
        const auto mountSkins=A::Json::parse(R"([{"id":3,"name":"Modern","mount_guid":"source-guid"},{"id":4,"name":"Legacy","mount":"raptor"},{"id":5,"name":"","mount":"raptor","mount_guid":""},{"id":6,"name":"Null","mount_guid":null}])");
        for(const auto& [dataset,definitions]:std::map<std::string,A::Json>{{"mount_types",mountTypes},{"mount_skins",mountSkins}}){
            auto ids=A::Json::array();for(const auto& def:definitions)ids.push_back(def.at("id"));
            const auto& spec=A::Spec(dataset);
            const auto base=std::string("/v2/")+spec.endpoint+"?lang=en";
            const auto version=std::string("&v=2025-08-29T01:00:00.000Z");
            assert(spec.version==version);
            int calls=0;
            const auto acquired=A::Acquire(dataset,[&](const std::string& path)->A::Json{
                if(++calls==2){assert(path==base+"&ids=all"+version);return definitions;}
                assert(path==base+version);return ids;
            },[]{return int64_t(101);},[]{});
            assert(calls==3&&acquired.rows==definitions);
            {DB::Transaction tx(db);assert(A::Store(db,dataset,acquired.index,acquired.rows,acquired.stamp));tx.Commit();}
            A::Verify(db,dataset,ids,101);
            const auto stored=A::Read(db,dataset);
            assert(stored.definitions.size()==definitions.size());
            for(const auto& def:stored.definitions){
                auto decoded=A::Decode(dataset,def);
                auto original=std::find_if(definitions.begin(),definitions.end(),[&](const auto& row){return row.at("id")==decoded.at("id");});
                assert(original!=definitions.end()&&decoded==*original);
            }
        }
        // Repeated source IDs and identical records are benign; conflicts
        // do not erase previous good records or refresh their observation.
        const auto duplicated=A::Json::array({3,3,4});
        auto duplicateRows=A::Json::array({mountSkins[0],mountSkins[0],mountSkins[1]});
        assert(A::Normalize("mount_skins",duplicated,duplicateRows).complete);
        duplicateRows[1]["name"]="conflict";
        const auto conflict=A::Normalize("mount_skins",duplicated,duplicateRows);
        assert(!conflict.complete&&conflict.rows.size()==1&&conflict.rows[0]["id"]==4);
        {DB::Transaction tx(db);assert(A::Store(db,"mount_skins",duplicated,duplicateRows,102));tx.Commit();}
        auto preserved=A::Read(db,"mount_skins");
        assert(preserved.stamp==0&&preserved.definitions.size()==4&&preserved.recordStamps.at("3")==101&&preserved.recordStamps.at("4")==102);
        // Different wire shapes for similarly named unlock fields are dataset-specific.
        const auto single=A::Json::array({7});
        const std::map<std::string,A::Json> extras{
            {"outfits",A::Json::parse(R"([{"id":7,"name":"","icon":"icon","unlock_items":[]}])")},
            {"titles",A::Json::parse(R"([{"id":7,"name":"Title","achievement":null,"achievements":[11,12]}])")},
            {"novelties",A::Json::parse(R"([{"id":7,"name":"Novelty","slot":"Toy","unlock_item":[13]}])")},
            {"jadebots",A::Json::parse(R"([{"id":7,"name":"Bot","description":null,"unlock_item":14}])")},
            {"skiffs",A::Json::parse(R"([{"id":7,"name":"","dye_slots":[null,{"color_id":0,"material":null}]}])")},
            {"finishers",A::Json::parse(R"([{"id":7,"name":"Finisher","order":0,"unlock_details":"","unlock_items":[]}])")},
            {"mailcarriers",A::Json::parse(R"([{"id":7,"name":"Carrier","flags":["Permanent","",null],"unlock_items":[13]}])")}
        };
        for(const auto& [dataset,definitions]:extras){
            {DB::Transaction tx(db);assert(A::Store(db,dataset,single,definitions,101));tx.Commit();}
            A::Verify(db,dataset,single,101);
            assert(A::Decode(dataset,A::Read(db,dataset).definitions.at(0))==definitions.at(0));
        }
        for(const auto* dataset:{"novelties","jadebots"}){
            auto wrong=extras.at(dataset);
            wrong[0]["unlock_item"]=std::string(dataset)=="novelties"?A::Json(13):A::Json::array({14});
            {DB::Transaction tx(db);assert(A::Store(db,dataset,single,wrong,102));tx.Commit();}
            assert(A::Read(db,dataset).stamp==0&&A::Read(db,dataset).recordStamps.at("7")==101);
        }
        const auto emoteIndex=A::Json::array({"dance","wave"});
        const auto emotes=A::Json::parse(R"([{"id":"dance","commands":["/dance","/d"],"unlock_items":[13]},{"id":"wave","commands":[]}])");
        {DB::Transaction tx(db);assert(A::Store(db,"emotes",emoteIndex,emotes,103));tx.Commit();}
        A::Verify(db,"emotes",emoteIndex,103);
        assert(A::Decode("emotes",A::Read(db,"emotes").definitions.at(0))==emotes.at(0));
        for(const auto& wrong:{A::Json(7),A::Json(""),A::Json(std::string(129,'x'))}){
            auto malformed=emotes;malformed[0]["id"]=wrong;
            bad=false;try{(void)A::Project("emotes",malformed[0]);}catch(...){bad=true;}assert(bad);
        }
        auto malformed=emotes;malformed[0]["commands"]=A::Json::array({1});
        {DB::Transaction tx(db);assert(A::Store(db,"emotes",emoteIndex,malformed,104));tx.Commit();}
        assert(A::Read(db,"emotes").stamp==0&&A::Read(db,"emotes").recordStamps.at("dance")==103&&A::Read(db,"emotes").recordStamps.at("wave")==104);
        // ID-only records are complete observations, not missing-name failures.
        const std::map<std::string,A::Json> sparse{
            {"home_nodes",A::Json::parse(R"([{"id":"node-a"},{"id":"node-b"}])")},
            {"home_cats",A::Json::parse(R"([{"id":20,"hint":""},{"id":21,"hint":null}])")},
            {"homestead_glyphs",A::Json::parse(R"([{"id":"glyph-a","item_id":18,"slot":"logging"}])")},
            {"dailycrafting",A::Json::parse(R"([{"id":"recipe-cooldown"}])")}
        };
        for(const auto& [dataset,definitions]:sparse){
            auto ids=A::Json::array();for(const auto& def:definitions)ids.push_back(def.at("id"));
            {DB::Transaction tx(db);assert(A::Store(db,dataset,ids,definitions,105));tx.Commit();}
            A::Verify(db,dataset,ids,105);
            const auto roundtrip=A::Read(db,dataset);
            for(size_t i=0;i<roundtrip.definitions.size();++i)assert(A::Decode(dataset,roundtrip.definitions[i])==definitions.at(i));
        }
        assert(db.Scalar("SELECT count(*) FROM public_additional_values WHERE dataset IN ('home_nodes','dailycrafting')")==0);
        auto invented=sparse.at("dailycrafting");invented[0]["name"]="fake";
        bad=false;try{(void)A::Project("dailycrafting",invented[0]);}catch(...){bad=true;}assert(bad);
        const std::map<std::string,A::Json> rich{
            {"homestead_decorations",A::Json::parse(R"([{"id":22,"name":"Decoration","max_count":0,"categories":[5,2]}])")},
            {"materials",A::Json::parse(R"([{"id":23,"name":"","order":0,"items":[15,16]}])")},
            {"masteries",A::Json::parse(R"([{"id":24,"name":"Mastery","region":"Tyria","levels":[{"name":"","point_cost":0,"description":null},{"name":"Second","exp_cost":1000,"instruction":""}]}])")},
            {"recipes",A::Json::parse(R"([{"id":25,"type":"Component","output_item_id":42,"output_item_count":1,"output_upgrade_id":0,"disciplines":["Chef","Scribe"],"flags":[],"ingredients":[{"type":"Item","id":42,"count":2},{"type":"Currency","id":42,"count":3},{"type":"GuildUpgrade","id":42,"count":4}],"guild_ingredients":[{"upgrade_id":5,"count":2}]}])")}
        };
        for(const auto& [dataset,definitions]:rich){
            const auto ids=A::Json::array({definitions.at(0).at("id")});
            {DB::Transaction tx(db);assert(A::Store(db,dataset,ids,definitions,106));tx.Commit();}
            A::Verify(db,dataset,ids,106);
            assert(A::Decode(dataset,A::Read(db,dataset).definitions.at(0))==definitions.at(0));
            {DB::Transaction tx(db);assert(!A::Store(db,dataset,ids,definitions,105));tx.Commit();}
        }
        // Transport-injected acquisition checks exact coverage, fixed paths,
        // qualification, independent cadence and retry, and cancellation.
        std::set<std::string> covered;
        for(const auto& spec:A::AcquisitionSpecs){
            assert(A::Supported(spec.dataset)&&covered.insert(spec.dataset).second);
            assert(!A::DemandAllowed(spec,true,true,true)); // unqualified even manually
            auto qualified=spec;qualified.liveQualified=true;
            assert(A::DemandAllowed(qualified,true,false,true));
            assert(!A::DemandAllowed(qualified,false,true,true));
            assert(!A::DemandAllowed(qualified,true,false,false));
            assert(A::DemandAllowed(qualified,true,true,false));
            assert(A::Eligibility(spec,100,0,101,false).due==false);
            assert(A::Eligibility(spec,0,100,101,false).due==false);
            assert(A::Eligibility(spec,0,100,101,true).due);
            assert(A::Eligibility(spec,100,0,100+spec.interval+45,false).due);
        }
        assert(covered.size()==A::Datasets.size());
        const auto recipeIndex=A::Json::array({25});
        const auto recipePath=std::string("/v2/recipes?lang=en");
        const auto version=std::string("&v=2022-03-09T02:00:00.000Z");
        int calls=0;auto fetch=[&](const std::string& path)->A::Json{
            ++calls;
            if(calls==2){assert(path==recipePath+"&ids=25"+version);return rich.at("recipes");}
            assert(path==recipePath+version);return recipeIndex;
        };
        const auto fetched=A::Acquire("recipes",fetch,[]{return int64_t(108);},[]{});
        assert(calls==3&&fetched.stamp==108&&fetched.rows==rich.at("recipes"));
        {DB::Transaction tx(db);assert(A::Store(db,"recipes",fetched.index,fetched.rows,fetched.stamp));tx.Commit();}
        calls=0;auto moved=A::Acquire("recipes",[&](const std::string& path){
            auto data=fetch(path);return calls==3?A::Json::array({26}):data;
        },[]{return int64_t(109);},[]{});assert(!moved.complete&&moved.rows.size()==1);
        calls=0;auto missing=A::Acquire("recipes",[&](const std::string& path){
            auto data=fetch(path);if(calls==2)data[0]["id"]=26;return data;
        },[]{return int64_t(109);},[]{});assert(!missing.complete&&missing.rows.empty()&&calls==3);
        calls=0;bad=false;try{(void)A::Acquire("recipes",fetch,[]{return int64_t(109);},[&]{if(calls==1)throw std::runtime_error("cancelled");});}catch(...){bad=true;}assert(bad&&calls==1);
        A::Verify(db,"recipes",recipeIndex,108);
        assert(A::DatasetFromOwner(A::OwnerKey("recipes"))=="recipes");
        const auto publicState=AlterEgo::PublicCatalog::Read(db);
        assert(publicState.freshness.count(A::OwnerKey("recipes"))==1);
        // Continue malformed replacement tests against the newer observation.
        const auto recipeIds=A::Json::array({25});
        auto wrongRecipe=rich.at("recipes");wrongRecipe[0]["ingredients"][1].erase("type");
        {DB::Transaction tx(db);assert(A::Store(db,"recipes",recipeIds,wrongRecipe,109));tx.Commit();}
        assert(A::Read(db,"recipes").stamp==0&&A::Read(db,"recipes").recordStamps.at("25")==108);
        {DB::Transaction tx(db);assert(A::Store(db,"recipes",recipeIds,rich.at("recipes"),110));tx.Commit();}
        {DB::Transaction tx(db);db.Exec("DELETE FROM public_additional_values WHERE dataset='recipes' AND field='ingredients.type' AND ordinal=1");bad=false;try{A::Verify(db,"recipes",recipeIds,110);}catch(...){bad=true;}assert(bad);}
        A::Verify(db,"recipes",recipeIds,110);
        {DB::Transaction tx(db);db.Exec("DELETE FROM public_additional_snapshots");tx.Commit();}
        assert(A::Read(db,"gliders").stamp==0&&db.Scalar("SELECT count(*) FROM public_additional_values")==0);
        auto mode=db.Prepare("PRAGMA journal_mode");assert(mode.Step()&&mode.Text(0)=="wal");
    }
    {
        namespace Cache=AlterEgo::Cache;
        using J=Cache::SkinJson;
        using P=Cache::SkinProjection;
        const auto root=temp.dir.u8string();
        const auto absent=temp.dir/"missing.json";
        J catalog=J::array({{{"id",42},{"name","Skin"},{"type","Armor"},{"subtype","Helm"},
            {"weight_class","Heavy"},{"rarity","Rare"},{"icon","icon"},
            {"flags",J::array({"HideIfLocked"})},{"restrictions",J::array({"Human"})}}});
        J fashion=J::array({{{"id",42},{"name","Skin"},{"type","Armor"},{"rarity","Rare"},
            {"dye_slot_count",2},{"dye_slot_materials",J::array({"metal","cloth"})}}});
        assert(Cache::WriteSkins(root,P::Catalog,catalog));
        assert(Cache::WriteSkins(root,P::Fashion,fashion));
        assert(Cache::WriteSkins(root,P::Catalog,catalog));
        auto read=Cache::ReadSkins(root,P::Catalog);
        assert(read && read->at(0).at("subtype")=="Helm");
        assert(read->at(0).at("flags")==catalog.at(0).at("flags"));
        read=Cache::ReadSkins(root,P::Fashion);
        assert(read && read->at(0).at("dye_slot_count")==2);
        assert(read->at(0).at("dye_slot_materials")==fashion.at(0).at("dye_slot_materials"));
        assert(read->at(0).at("weight_class")=="Heavy");
        // A delayed catalog fills its own fields but cannot regress newer common/dye data.
        const auto orderedRoot=(temp.dir/"skin-order-regression").u8string();
        auto older=catalog,newer=fashion,committed=J::array();
        older[0]["name"]="Older";newer[0]["name"]="Newer";newer[0]["icon"]="new-icon";
        Cache::SkinRequestStamps oldStamp{{42,100}},newStamp{{42,200}};
        assert(Cache::WriteSkins(orderedRoot,P::Fashion,newer,&newStamp,&committed));
        assert(Cache::WriteSkins(orderedRoot,P::Catalog,older,&oldStamp,&committed));
        assert(committed.at(0).at("name")=="Newer"&&committed.at(0).at("icon")=="new-icon");
        assert(committed.at(0).at("subtype")=="Helm"&&committed.at(0).at("flags")==older[0]["flags"]);
        assert(committed.at(0).at("dye_slot_count")==2&&committed.at(0).at("fashion")==true&&committed.at(0).at("catalog")==true);
        auto replay=older;replay[0]["flags"]=J::array();replay[0]["icon"]="replay";
        assert(Cache::WriteSkins(orderedRoot,P::Catalog,replay,&oldStamp,&committed));
        assert(committed.at(0).at("flags")==older[0]["flags"]&&committed.at(0).at("icon")=="new-icon");
        auto staleDye=newer;staleDye[0]["dye_slot_count"]=1;staleDye[0]["dye_slot_materials"]=J::array({"leather"});
        assert(Cache::WriteSkins(orderedRoot,P::Fashion,staleDye,&oldStamp,&committed));
        assert(committed.at(0).at("dye_slot_count")==2);
        auto newest=older;newest[0]["name"]="Latest";newest[0]["flags"]=J::array();
        Cache::SkinRequestStamps latest{{42,300}};
        assert(Cache::WriteSkins(orderedRoot,P::Catalog,newest,&latest,&committed));
        assert(committed.at(0).at("name")=="Latest"&&committed.at(0).at("flags").empty()&&committed.at(0).at("dye_slot_count")==2);
        auto invalid=newest;invalid.push_back(newest[0]);
        assert(!Cache::WriteSkins(orderedRoot,P::Catalog,invalid,&latest,&committed));
        assert(Cache::ReadSkins(orderedRoot,P::Fashion)->at(0).at("name")=="Latest");
        auto blankSkin=newest;blankSkin[0]["name"]="";Cache::SkinRequestStamps blankStamp{{42,400}};
        assert(Cache::WriteSkins(orderedRoot,P::Fashion,blankSkin,&blankStamp,&committed));
        assert(committed.at(0).at("name")=="");
        assert(Cache::WriteSkins(orderedRoot,P::Catalog,newest,&latest,&committed));
        assert(committed.at(0).at("name")=="");
        // Live public API returns unnamed but otherwise valid identities (e.g. 5353).
        const auto coldRoot=(temp.dir/"skin-cold-unnamed").u8string();
        const auto coldLegacy=AlterEgo::Storage::Paths(coldRoot).base/"skin_cache.json";
        std::filesystem::create_directories(coldLegacy.parent_path());
        AlterEgo::Storage::WriteMigrationBytes(coldLegacy,catalog.dump());
        assert(!Cache::ReadSkins(coldRoot,P::Catalog)&&!Cache::ReadSkins(coldRoot,P::Fashion));
        assert(!std::filesystem::exists(AlterEgo::Storage::Paths(coldRoot).PublicCache()));
        assert(AlterEgo::Storage::ReadMigrationBytes(coldLegacy)==catalog.dump());
        const J unnamed={{"id",5353},{"name",""},{"type","Weapon"},{"rarity","Basic"},
            {"flags",J::array()},{"restrictions",J::array()},{"details",{{"type","Shortbow"},{"damage_type","Physical"}}}};
        const J unnamedArmor={{"id",681},{"name",""},{"type","Armor"},{"rarity","Basic"},
            {"details",{{"type","Shoulders"},{"weight_class","Medium"},{"dye_slots",{{"default",J::array({J{{"color_id",15},{"material","metal"}},J{{"color_id",438},{"material","metal"}},nullptr,nullptr})}}}}}};
        auto armorRaw=unnamedArmor;armorRaw["description"]="";
        armorRaw["details"]["dye_slots"]["overrides"]={{"AsuraMale",J::array({nullptr,J{{"color_id",0},{"material","cloth"}}})},{"HumanFemale",J::array()}};
        auto weapon=Cache::SkinObservation(unnamed),armor=Cache::SkinObservation(armorRaw);
        assert(weapon.at("name")==""&&weapon.at("subtype")=="Shortbow");
        assert(armor.at("name")==""&&armor.at("dye_slot_count")==2);
        Cache::SkinRequestStamps coldStamps{{42,100},{5353,100},{681,100}};
        assert(Cache::WriteSkins(coldRoot,P::Catalog,J::array({catalog.at(0),weapon,armor}),&coldStamps,&committed));
        auto cold=Cache::ReadSkins(coldRoot,P::Catalog);assert(cold&&cold->size()==3);
        bool foundUnnamed=false;for(const auto& row:*cold)if(row.at("id")==5353){foundUnnamed=true;assert(row.at("name")==""&&row.at("subtype")=="Shortbow");}
        assert(foundUnnamed);
        {
            DB::Connection db(AlterEgo::Storage::Paths(coldRoot).PublicCache().u8string(),DB::Connection::OpenMode::Existing);
            auto extras=Cache::ReadSkinExtras(db,681);
            assert(extras.at("description")==""&&extras.at("default_dyes")==armor.at("default_dyes")&&extras.at("dye_overrides")==armor.at("dye_overrides"));
            assert(Cache::ReadSkinExtras(db,5353).at("damage_type")=="Physical");
            const auto geometry=Cache::ReadSkinGeometries(db,681,[]{}).at(681);
            assert(geometry.For("Human","Male")==AlterEgo::DyeChannels::Layout({1,1,0,0}));
            assert(geometry.For("Asura","Male")==AlterEgo::DyeChannels::Layout({0,1,-1,-1}));
            assert(geometry.For("Human","Female")==AlterEgo::DyeChannels::UnknownLayout);
            assert(geometry.For("","")==AlterEgo::DyeChannels::UnknownLayout);
            assert(AlterEgo::DyeChannels::ParseGeometry(AlterEgo::DyeChannels::GeometryJson(geometry))==geometry);
            auto narrow=armor;narrow.erase("default_dyes");narrow.erase("dye_overrides");narrow["description"]="new";
            Cache::SkinRequestStamps newerStamp{{681,300}},olderStamp{{681,200}};
            assert(Cache::WriteSkins(coldRoot,P::Fashion,J::array({narrow}),&newerStamp));
            auto stale=armor;stale["description"]="old";
            assert(Cache::WriteSkins(coldRoot,P::Catalog,J::array({stale}),&olderStamp));
            extras=Cache::ReadSkinExtras(db,681);
            assert(extras.at("description")=="new"&&extras.at("dye_overrides")==armor.at("dye_overrides"));
            auto invalidExtra=armor;invalidExtra["default_dyes"]=J::array({J{{"color_id",-1}}});
            Cache::SkinRequestStamps latestExtra{{681,400}};
            assert(!Cache::WriteSkins(coldRoot,P::Fashion,J::array({invalidExtra}),&latestExtra));
            assert(Cache::ReadSkinExtras(db,681)==extras);
            db.Verify();
        }
        for(const auto* field:{"name","id","type"}){auto bad=unnamed;bad.erase(field);bool rejected=false;try{(void)Cache::SkinObservation(bad);}catch(...){rejected=true;}assert(rejected);}
        auto bad=unnamed;bad["name"]=nullptr;bool rejected=false;try{(void)Cache::SkinObservation(bad);}catch(...){rejected=true;}assert(rejected);
        Cache::OwnershipSnapshot owned;owned.fetchedAt=100;owned.ids={42,43};
        assert(Cache::WriteOwnership(root,"Account.1234",owned));
        Cache::OwnershipSnapshot empty;empty.fetchedAt=101;
        assert(Cache::WriteOwnership(root,"Account_1234",empty));
        assert(Cache::ReadOwnership(root,"Account.1234")->ids==owned.ids);
        assert(Cache::ReadOwnership(root,"Account_1234")->ids.empty());
        owned.fetchedAt=99;owned.ids.clear();
        assert(!Cache::WriteOwnership(root,"Account.1234",owned));
        assert(Cache::ReadOwnership(root,"Account.1234")->ids.size()==2);
    }
    {
        namespace Cache=AlterEgo::Cache;
        using J=Cache::Json;
        namespace M=AlterEgo::Market;
        const auto root=(temp.dir/"market-regression").u8string();
        const auto absent=temp.dir/"absent.json";
        J mapping={{"version",2},{"skins",{{"1",J::array({11,12})},{"2",J::array({11})}}},
            {"names",{{"11","Item"},{"12","Alternate"}}},{"vendors",{{"3",4200}}}};
        assert(Cache::WriteCommerceMapping(root,mapping));
        assert(Cache::ReadCommerceMapping(root)==mapping);
        {
            namespace P=AlterEgo::PublicCatalog;
            Cache::PublicCacheConnection db(AlterEgo::Storage::Paths(root).PublicCache().u8string(),DB::Connection::OpenMode::Existing);
            DB::Transaction tx(db);P::StoreItemCatalogFailure(db,"public_item_discovery",{101,P::ItemFailureStage::MappingWrite,{}});
            tx.Commit();
        }
        assert(Cache::ReadCommerceMapping(root)==mapping);
        const auto pathsMarket=AlterEgo::Storage::Paths(root);
        M::Store store;M::Prices latest;
        assert(store.Open(root,latest)&&latest.empty()&&!std::filesystem::exists(pathsMarket.MarketCache()));
        Skinventory::PriceInfo p;p.item_id=11;p.fetched_at_unix=101;p.tradeable=true;p.sell_price=75;p.sell_quantity=2;
        auto q=p;q.item_id=12;q.sell_price=40;q.fetched_at_unix=102;
        assert(store.Write({{11,p}}));
        assert(store.Close()&&store.Open(root,latest));
        assert(!Skinventory::SelectSkinPrice({11,12},latest)); // never claim a partial winner
        assert(store.Write({{12,q}}));
        auto malformed=p;malformed.buy_price=-1;
        assert(!store.Write({{11,malformed},{12,q}}));
        auto older=p;older.fetched_at_unix=100;older.sell_price=1;
        assert(store.Write({{11,older}}));
        Skinventory::PriceInfo nontrade;nontrade.item_id=13;nontrade.fetched_at_unix=103;
        auto noListing=p;noListing.item_id=14;noListing.fetched_at_unix=104;noListing.sell_quantity=0;noListing.buy_price=25;
        assert(store.Write({{13,nontrade},{14,noListing}}));
        {
            // The production price batch helper uses the real market owner
            // and shared claim, including a deliberately rejected write.
            namespace R=AlterEgo::RefreshEngine;namespace B=AlterEgo::Background;
            using namespace Skinventory;using D=HttpDisposition;
            R::ResetMetadata();const std::string dataset="commerce_item_prices";
            PriceRefreshProgress progress;M::Prices projection{{11,p},{12,q}};
            auto failed=R::ClaimIds(dataset,{11},true);progress.Begin(1,true);
            auto invalid=p;invalid.buy_price=-1;M::Prices invalidRows{{11,invalid}};
            const HttpResponse reply{200,{},true,D::Attempted};
            auto failure=ApplyPriceBatch({11},{11},reply,invalidRows,store.Write(invalidRows),projection,progress);
            assert(progress.failedIds.count(11)==1&&progress.failedIds.count(12)==0);
            failure.Release(*failed,reply);failed.reset();progress.Finish(false,true);
            const auto prior=R::IdRetryDeadline(dataset,11);
            const auto exact=R::InspectIds(dataset,{12,11,999});
            assert(!exact[0].pending&&!exact[0].retrySeconds&&exact[1].retrySeconds>0&&!exact[2].retrySeconds);
            assert(progress.retainedFailure&&projection.at(11).buy_price==p.buy_price&&R::InspectId(dataset,11).retrySeconds>0);
            auto deferred=R::ClaimIds(dataset,{11,12},true);progress.Begin(2,true);
            const HttpResponse paused{0,{},true,D::Cancelled};
            auto neutral=ApplyPriceBatch({11,12},{11},paused,{},true,projection,progress);
            assert(progress.failedIds.count(11)==1);
            neutral.Release(*deferred,paused);deferred.reset();progress.Finish(false,true);
            assert(progress.retainedFailure&&neutral.cacheSatisfied==std::vector<uint32_t>{12}&&R::IdRetryDeadline(dataset,11)==prior);
            auto skipped=R::ClaimIds(dataset,{11},true);progress.Begin(1,true);
            B::WorkerGroup rejectedWorker;
            assert(!rejectedWorker.Launch([skipped]{assert(false);},[&]{progress.Finish(false,true);}));
            skipped.reset();assert(progress.retainedFailure&&!R::InspectId(dataset,11).pending);
            auto recovered=R::ClaimIds(dataset,{11},true);progress.Begin(1,true);
            M::Prices recoveredRows{{11,p}};
            auto success=ApplyPriceBatch({11},{11},reply,recoveredRows,store.Write(recoveredRows),projection,progress);
            assert(progress.failedIds.empty());
            success.Release(*recovered,reply);recovered.reset();progress.Finish(false,true);
            assert(!progress.retainedFailure&&R::InspectId(dataset,11).retrySeconds==0);
            R::ResetMetadata();
        }
        assert(store.Close()&&store.Open(root,latest));
        assert(latest.at(11).sell_price==75&&latest.at(12).sell_price==40);
        auto choice=Skinventory::SelectSkinPrice({11,12},latest);
        assert(choice&&choice->item_id==12&&choice->fetched_at_unix==101);
        assert(!Skinventory::SelectSkinPrice({11,999},latest));
        auto unavailable=Skinventory::SelectSkinPrice({13},latest);
        assert(unavailable&&!unavailable->tradeable&&unavailable->fetched_at_unix==103);
        assert(Skinventory::SelectSkinPrice({13,14},latest)->item_id==14);
        assert(Skinventory::SelectSkinPrice({11,14},latest)->item_id==11);
        assert(Skinventory::SelectSkinPrice({},latest)->fetched_at_unix==0);
        auto changed=mapping;changed["skins"]["1"]=J::array({12,11,999});
        assert(Cache::WriteCommerceMapping(root,changed));
        assert(!Skinventory::SelectSkinPrice({12,11,999},latest));
        changed["skins"]["1"]=J::array({12});
        assert(Cache::WriteCommerceMapping(root,changed));
        assert(Skinventory::SelectSkinPrice({12},latest)->item_id==12);
        assert(store.Close());
        {
            M::Repository repo(pathsMarket.MarketCache().u8string(),M::Mode::Existing);
            assert(repo.Synchronization()==1&&repo.Read().size()==4);
            assert(repo.Checkpoint());
        }
        {
            DB::Connection db(pathsMarket.MarketCache().u8string(),DB::Connection::OpenMode::ReadOnly);
            assert(db.Scalar("PRAGMA application_id")==AlterEgo::Storage::Rev1::MarketApplicationId);
            assert(db.Scalar("PRAGMA user_version")==1);
            assert(db.Scalar("SELECT count(*) FROM commerce_latest_prices")==4);
            assert(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE type='table'")==1);
            auto mode=db.Prepare("PRAGMA journal_mode");assert(mode.Step()&&mode.Text(0)=="wal");
        }
        {
            DB::Connection db(pathsMarket.PublicCache().u8string(),DB::Connection::OpenMode::Existing);
            assert(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE name IN ('commerce_latest_prices','commerce_item_prices','commerce_skin_price_choices')")==0);
        }
        auto inspection=AlterEgo::Storage::InspectStorage(root);
        assert(inspection.market.healthy&&inspection.market.schema==1);
        std::string error;
        assert(AlterEgo::Storage::ScheduleMaintenance(root,AlterEgo::Storage::CacheOperation::PublicCatalog,error));
        assert(AlterEgo::Storage::RunStartupMaintenance(root).success);
        {Cache::PublicCacheConnection db(pathsMarket.PublicCache().u8string(),DB::Connection::OpenMode::Existing);
         assert(AlterEgo::PublicCatalog::Read(db).itemFailures.empty());}
        assert(store.Open(root,latest)&&latest.size()==4&&store.Close());
        assert(Cache::WriteCommerceMapping(root,mapping));
        assert(AlterEgo::Storage::ScheduleMaintenance(root,AlterEgo::Storage::CacheOperation::Market,error));
        assert(AlterEgo::Storage::RunStartupMaintenance(root).success);
        assert(!std::filesystem::exists(pathsMarket.MarketCache()));
        assert(Cache::ReadCommerceMapping(root)==mapping);
        assert(store.Open(root,latest)&&latest.empty()&&store.Close());
        // No reinterpretation of foreign or orphaned files.
        for(const auto& idVersion:std::vector<std::pair<int,int>>{{0x41454348,34},{0x4145314d,2},{0,0}}){
            const auto badRoot=root+"-"+std::to_string(idVersion.first)+"-"+std::to_string(idVersion.second);
            const auto bad=AlterEgo::Storage::Paths(badRoot).MarketCache();
            std::filesystem::create_directories(bad.parent_path());
            {DB::Connection db(bad.u8string(),DB::Connection::OpenMode::Create);
             db.Exec("CREATE TABLE marker(value TEXT);INSERT INTO marker VALUES('retain')");
             db.Exec(("PRAGMA application_id="+std::to_string(idVersion.first)).c_str());
             db.Exec(("PRAGMA user_version="+std::to_string(idVersion.second)).c_str());}
            const auto before=AlterEgo::Storage::ReadMigrationBytes(bad);
            assert(!store.Open(badRoot,latest)&&!store.Write({{11,p}}));
            assert(AlterEgo::Storage::ReadMigrationBytes(bad)==before);
        }
        const auto orphanRoot=root+"-orphan";
        const auto orphan=AlterEgo::Storage::Paths(orphanRoot).MarketCache();
        std::filesystem::create_directories(orphan.parent_path());
        AlterEgo::Storage::WriteMigrationBytes(orphan.u8string()+"-wal","retain");
        assert(!store.Open(orphanRoot,latest)&&!std::filesystem::exists(orphan));
        assert(AlterEgo::Storage::ReadMigrationBytes(orphan.u8string()+"-wal")=="retain");
    }
    {
        namespace Cache=AlterEgo::Cache;
        using J=Cache::ReferenceJson;
        using D=Cache::ReferenceDataset;
        const auto root=temp.dir.u8string();
        J skills=J::array({{{"id",10},{"name","Skill"},{"icon","icon"},{"description","d"},
            {"type","Utility"},{"specialization",12},{"professions",J::array({"Engineer","Guardian"})},
            {"facts",J::array({{{"type","Damage"},{"hit_count",2}},{{"type","Buff"},{"status","Might"}}})}}});
        assert(Cache::WriteReference(root,D::Skills,skills,100));
        assert(Cache::ReadReference(root,D::Skills)==skills);
        auto stale=skills;stale[0]["name"]="Stale";
        assert(!Cache::WriteReference(root,D::Skills,stale,99));
        const auto ordered=(temp.dir/"reference-order-regression").u8string();
        J accepted=J::array();auto newer=skills;newer[0]["name"]="New skill";
        assert(Cache::WriteReferenceObservations(ordered,D::Skills,newer,200,accepted)&&accepted==newer);
        auto older=skills;auto disjoint=skills[0];disjoint["id"]=11;older.push_back(disjoint);
        assert(Cache::WriteReferenceObservations(ordered,D::Skills,older,100,accepted)&&accepted.size()==1&&accepted[0]["id"]==11);
        auto replay=newer;replay[0]["name"]="Replay";
        assert(Cache::WriteReferenceObservations(ordered,D::Skills,replay,200,accepted)&&accepted.empty());
        auto stamped=Cache::ReadReference(ordered,D::Skills,true);
        assert(stamped&&stamped->at(0)["verified_at"]==200&&stamped->at(1)["verified_at"]==100);
        auto legacyStamped=Cache::ReadReference(root,D::Skills,true);
        assert(legacyStamped&&legacyStamped->at(0)["verified_at"]==0);
        auto stored=Cache::ReadReference(ordered,D::Skills);
        assert(stored&&stored->size()==2&&stored->at(0)["name"]=="New skill"&&stored->at(1)["id"]==11);
        auto broken=newer;broken[0]["professions"]=J::array({1});
        assert(!Cache::WriteReferenceObservations(ordered,D::Skills,broken,300,accepted));
        assert(Cache::ReadReference(ordered,D::Skills)==stored);
        assert(Cache::WriteReferenceObservations(ordered,D::Skills,newer,300,accepted)&&accepted.size()==1);
        auto blank=newer;blank[0]["name"]="";
        assert(Cache::WriteReferenceObservations(ordered,D::Skills,blank,301,accepted)&&accepted==blank);
        assert(Cache::WriteReferenceObservations(ordered,D::Skills,newer,300,accepted)&&accepted.empty());
        assert(Cache::ReadReference(ordered,D::Skills)->at(0)["name"]=="");

        assert(Cache::ReadReference(root,D::Skills)==skills);
        auto malformed=skills;malformed.push_back(skills.at(0));
        assert(!Cache::WriteReference(root,D::Skills,malformed,101));
        assert(Cache::ReadReference(root,D::Skills)==skills);
        auto flags=skills;flags[0]["no_underwater"]=true;
        flags[0]["cost"]=0;flags[0]["slot"]="Utility";flags[0]["categories"]=J::array({"Legend"});
        flags[0]["flip_skill"]=44;flags[0]["flags"]=J::array({"NoUnderwater"});
        flags[0]["traited_facts"]=J::array({J{{"type","Recharge"},{"requires_trait",9},{"overrides",0},{"value",5}}});
        assert(Cache::WriteReference(root,D::Skills,flags,102));
        assert(Cache::ReadReference(root,D::Skills)==flags);
        flags[0]["no_underwater"]=false;
        assert(Cache::WriteReference(root,D::Skills,flags,103));
        assert(Cache::ReadReference(root,D::Skills)==flags);
        auto invalid=flags;invalid[0]["no_underwater"]="unknown";
        assert(!Cache::WriteReference(root,D::Skills,invalid,104));
        assert(Cache::ReadReference(root,D::Skills)==flags);
        auto badExtra=flags;badExtra[0]["cost"]=-1;
        assert(!Cache::WriteReference(root,D::Skills,badExtra,105));
        assert(Cache::ReadReference(root,D::Skills)==flags);
        J specs=J::array({{{"id",2},{"name","Spec"},{"icon","i"},{"background","b"},{"profession","Engineer"},
            {"profession_icon","p"},{"profession_icon_big","P"},{"elite",true},
            {"minor_traits",J::array({9,8,7})},{"major_traits",J::array({6,5,4})}}});
        assert(Cache::WriteReference(root,D::Specializations,specs,100));
        assert(Cache::ReadReference(root,D::Specializations)==specs);
        for(const auto& source:{J(42),J(0),J(nullptr)}){
            auto raw=specs.at(0);raw["weapon_trait"]=source;
            auto row=AlterEgo::ReferenceObservation(D::Specializations,raw);
            assert(row.at("weapon_trait")==source);
            J observed=J::array({row});
            assert(Cache::WriteReference(root,D::Specializations,observed,101));
            assert(Cache::ReadReference(root,D::Specializations)==observed);
        }
        auto invalidSpec=specs;invalidSpec[0]["weapon_trait"]=-1;
        assert(!Cache::WriteReference(root,D::Specializations,invalidSpec,102));
        assert(Cache::ReadReference(root,D::Specializations)->at(0).at("weapon_trait").is_null());
        assert(Cache::WriteReference(root,D::Specializations,specs,103));
        assert(!Cache::ReadReference(root,D::Specializations)->at(0).contains("weapon_trait"));
        J traits=J::array({{{"id",9},{"name","Trait"},{"icon","i"},{"description","d"},
            {"tier",1},{"order",2},{"slot","Major"}}});
        assert(Cache::WriteReference(root,D::Traits,traits,100));
        assert(Cache::ReadReference(root,D::Traits)==traits);
        traits[0]["specialization"]=2;traits[0]["skills"]=J::array({J{{"id",10},{"name","Triggered"},{"facts",J::array()}}});
        assert(Cache::WriteReference(root,D::Traits,traits,101));
        assert(Cache::ReadReference(root,D::Traits)==traits);
        J stats=J::array({{{"id",1},{"name","Stat"},{"attributes",J::array({"Power","Precision"})}}});
        auto paths=AlterEgo::Storage::Paths(root);
        const auto legacy=paths.base/"itemstat_cache.json";
        AlterEgo::Storage::WriteMigrationBytes(legacy,stats.dump());
        assert(!Cache::ReadReference(root,D::ItemStats));
        assert(AlterEgo::Storage::ReadMigrationBytes(legacy)==stats.dump());
        assert(!std::filesystem::exists(paths.CacheDirectory()/"itemstat_cache.json"));
        assert(Cache::WriteReference(root,D::ItemStats,stats,100));
        AlterEgo::Storage::WriteMigrationBytes(legacy,"[]");
        assert(Cache::ReadReference(root,D::ItemStats)==stats);
        auto richer=stats;
        richer[0]["formulas"]=J::array({J{{"attribute","Power"},{"multiplier",0.35},{"value",0}},J{{"attribute","Precision"},{"multiplier",0.25},{"value",3}}});
        assert(Cache::WriteReference(root,D::ItemStats,richer,101));
        assert(Cache::ReadReference(root,D::ItemStats)==richer);
        auto badFormula=richer;badFormula[0]["formulas"][0]["multiplier"]="bad";
        assert(!Cache::WriteReference(root,D::ItemStats,badFormula,102));
        assert(Cache::ReadReference(root,D::ItemStats)==richer);
        badFormula=richer;badFormula[0]["formulas"][0]["attribute"]="Vitality";
        assert(!Cache::WriteReference(root,D::ItemStats,badFormula,103));
        assert(Cache::ReadReference(root,D::ItemStats)==richer);
        const auto partialStat=AlterEgo::ReferenceExtras::StatObservation(J{{"id",5},{"name","Partial"},{"attributes",J::array({
            J{{"attribute","Power"},{"multiplier",0.25}},J{{"attribute","Precision"},{"value",nullptr}}})}});
        assert(partialStat.contains("source_formulas")&&!partialStat.contains("formulas"));
        assert(partialStat.at("source_formulas").at(0).at("multiplier")==0.25);
        assert(!partialStat.at("source_formulas").at(0).contains("value"));
        assert(partialStat.at("source_formulas").at(1).at("value").is_null());
        assert(Cache::WriteReference(root,D::ItemStats,J::array({partialStat}),104));
        assert(Cache::ReadReference(root,D::ItemStats)==J::array({partialStat}));
        assert(AlterEgo::ReferenceExtras::ProjectStatFormulas(partialStat).is_null());
        assert(Cache::WriteReference(root,D::ItemStats,richer,105));
        J dyes=J::array({{{"id",0},{"name","Dye"},{"base",J::array({1,2,3})},
            {"cloth",J::array({4,5,6})},{"leather",J::array({7,8,9})},{"metal",J::array({10,11,12})}}});
        assert(Cache::WriteReference(root,D::Dyes,dyes,100));
        assert(Cache::ReadReference(root,D::Dyes)==dyes);
        auto badDye=dyes;badDye[0]["cloth"][1]=256;
        assert(!Cache::WriteReference(root,D::Dyes,badDye,101));
        assert(Cache::ReadReference(root,D::Dyes)==dyes);
        auto observed=AlterEgo::DyeObservation(J{{"id",0},{"name","Dye"},{"base_rgb",{1,2,3}},{"item",42},
            {"categories",J::array()},{"cloth",{{"rgb",{4,5,6}},{"brightness",-10},{"contrast",1.25}}},
            {"fur",{{"rgb",{7,8,9}},{"hue",0}}}});
        J expanded=J::array({observed});
        assert(Cache::WriteReference(root,D::Dyes,expanded,102));
        assert(Cache::ReadReference(root,D::Dyes)==expanded);
        auto badDyeExtra=expanded;badDyeExtra[0]["material_properties"]["cloth"]["contrast"]="bad";
        assert(!Cache::WriteReference(root,D::Dyes,badDyeExtra,103));
        assert(Cache::ReadReference(root,D::Dyes)==expanded);
        DB::Connection db(paths.PublicCache().u8string(),DB::Connection::OpenMode::Existing);
        assert(db.Scalar("PRAGMA user_version")==Cache::kPublicSchemaVersion);
        assert(db.Scalar("SELECT count(*) FROM reference_skills_professions")==2);
    }
    {
        namespace Cache=AlterEgo::Cache;
        using J=Cache::ReferenceJson;
        using D=Cache::ItemDataset;
        const auto root=temp.dir.u8string();
        const auto paths=AlterEgo::Storage::Paths(root);
        J details=J::array({{{"id",11},{"name","Verified item"},{"icon","i"},{"rarity","Rare"},
            {"type","Armor"},{"default_skin",42},{"details",{{"type","Helm"},{"infix_upgrade",{{"id",1}}}}}}});
        assert(Cache::WriteItems(root,D::Details,details,100));
        assert(Cache::ReadItems(root,D::Details)==details);
        J aliases={{"Old item spelling",11},{"Other item",12}};
        AlterEgo::Storage::WriteMigrationBytes(paths.base/"item_name_cache.json",aliases.dump());
        auto names=Cache::ReadItems(root,D::Aliases);
        assert(names&&!names->contains("Old item spelling")&&names->at("Verified item")==11);
        assert(AlterEgo::Storage::ReadMigrationBytes(paths.base/"item_name_cache.json")==aliases.dump());
        assert(!std::filesystem::exists(paths.CacheDirectory()/"item_name_cache.json"));
        assert(Cache::WriteItems(root,D::Aliases,aliases,100));
        names=Cache::ReadItems(root,D::Aliases);
        assert(names&&names->at("Old item spelling")==11&&names->at("Verified item")==11);
        J map={{"version",2},{"skins",{{"42",J::array({11,12})}}},
            {"names",{{"11","Narrow stale name"},{"12","Commerce item"}}},{"vendors",J::object()}};
        assert(Cache::WriteCommerceMapping(root,map));
        auto commerce=Cache::ReadCommerceMapping(root);
        assert(commerce&&commerce->at("names").at("11")=="Verified item");
        assert(commerce->at("names").at("12")=="Commerce item");
        // Request-qualified partial names accept blank observations and do
        // not regress from old batches or carried unqualified mappings.
        J canonicalNames;
        auto blankMap=map;blankMap["names"]["12"]="";
        Cache::ItemRequestStamps newestName{{12,300}};
        assert(Cache::WriteCommerceMapping(root,blankMap,&newestName,&canonicalNames));
        assert(canonicalNames.at("12")==""&&canonicalNames.at("11")=="Verified item");
        Cache::ItemRequestStamps oldName{{12,299}};
        assert(Cache::WriteCommerceMapping(root,map,&oldName,&canonicalNames));
        assert(canonicalNames.at("12")=="");
        assert(Cache::WriteCommerceMapping(root,map,nullptr,&canonicalNames)&&canonicalNames.at("12")=="");
        assert(Cache::ReadCommerceMapping(root)->at("names").at("12")=="");
        {
            Cache::PublicCacheConnection db(paths.PublicCache().u8string(),DB::Connection::OpenMode::Existing);
            auto q=db.Prepare("SELECT partial_name_us,verified_at,complete FROM reference_items WHERE id=12");
            assert(q.Step()&&q.Integer(0)==300&&q.Integer(1)==0&&q.Integer(2)==0);
        }
        assert(Cache::ReadItems(root,D::Details)==details);
        auto bad=details;bad.push_back(details.at(0));
        assert(!Cache::WriteItems(root,D::Details,bad,101));
        assert(!Cache::WriteItems(root,D::Details,details,99));
        assert(Cache::ReadItems(root,D::Details)==details);
        assert(Cache::WriteItems(root,D::Aliases,J{{"Old item spelling",12}},101));
        assert(!Cache::WriteItems(root,D::Aliases,aliases,100));
        assert(Cache::ReadItems(root,D::Aliases)->at("Old item spelling")==12);
        // Name-only Commerce records must never look like fetched details.
        assert(Cache::ReadItems(root,D::Details)->size()==1);
        // Use a separate store for promotion so the shared diagnostics
        // fixture below still exercises one full and one partial item.
        const auto promotionRoot=(temp.dir/"commerce-name-promotion").u8string();
        assert(Cache::WriteItems(promotionRoot,D::Details,details,100));
        assert(Cache::WriteCommerceMapping(promotionRoot,map));
        assert(Cache::WriteCommerceMapping(promotionRoot,blankMap,&newestName,&canonicalNames));
        auto full=details;full[0]["id"]=12;full[0]["name"]="";
        assert(Cache::WriteItems(promotionRoot,D::Details,full,400));
        Cache::ItemRequestStamps newerPartial{{12,500}};
        assert(Cache::WriteCommerceMapping(promotionRoot,map,&newerPartial,&canonicalNames));
        assert(canonicalNames.at("12")==""&&Cache::ReadItems(promotionRoot,D::Details)->size()==2);
        {
            Cache::PublicCacheConnection db(AlterEgo::Storage::Paths(promotionRoot).PublicCache().u8string(),DB::Connection::OpenMode::Existing);
            auto q=db.Prepare("SELECT partial_name_us,verified_at,complete FROM reference_items WHERE id=12");
            assert(q.Step()&&q.IsNull(0)&&q.Integer(1)==400&&q.Integer(2)==1);
        }
        const auto orderRoot=(temp.dir/"item-order-regression").u8string();
        // Delayed same-second responses cannot regress a newer record. Older
        // requests for disjoint IDs are still accepted.
        auto accepted=J::array();
        const auto later=Cache::ReferenceSnapshotTime();
        const auto newest=Cache::ReferenceSnapshotTime();
        assert(newest>later);
        auto row=[](uint32_t id,const char* name){return J{{"id",id},{"name",name},{"type","Armor"}};};
        assert(Cache::WriteItemObservations(orderRoot,J::array({row(99,"new")}),newest,accepted));
        assert(accepted.size()==1&&accepted[0]["verified_at"]==newest);
        assert(accepted.size()==1);
        assert(Cache::WriteItemObservations(orderRoot,J::array({row(99,"old"),row(100,"other")}),later,accepted));
        assert(accepted.size()==1&&accepted.at(0).at("id")==100);
        assert(Cache::WriteItemObservations(orderRoot,J::array({row(99,"equal")}),newest,accepted));
        assert(accepted.empty());
        auto ordered=Cache::ReadItems(orderRoot,D::Details);assert(ordered);
        auto stamped=Cache::ReadItems(orderRoot,D::Details,true);
        assert(stamped&&stamped->at(0)["verified_at"]==newest&&stamped->at(1)["verified_at"]==later);
        bool foundNew=false,foundOther=false;
        for(const auto& entry:*ordered){
            if(entry.at("id")==99){assert(entry.at("name")=="new");foundNew=true;}
            if(entry.at("id")==100){assert(entry.at("name")=="other");foundOther=true;}
        }
        assert(foundNew&&foundOther);
        assert(!Cache::WriteItemObservations(orderRoot,J::array({row(99,"invalid"),row(99,"duplicate")}),Cache::ReferenceSnapshotTime(),accepted));
        assert(Cache::ReadItems(orderRoot,D::Details)==ordered);
        auto rich=row(99,"new rich");
        rich["level"]=80;rich["vendor_value"]=0;rich["restrictions"]=J::array({"Human"});
        rich["flags"]=J::array({"AccountBindOnUse","SoulBindOnUse","NoSell"});
        rich["game_types"]=J::array({"Pve","Wvw"});
        const auto richStamp=Cache::ReferenceSnapshotTime();
        assert(Cache::WriteItemObservations(orderRoot,J::array({rich}),richStamp,accepted));
        assert(accepted.size()==1&&accepted[0]["vendor_value"]==0);
        auto durable=Cache::ReadItems(orderRoot,D::Details,true);
        assert(durable&&durable->at(0)["level"]==80&&durable->at(0)["vendor_value"]==0&&durable->at(0)["restrictions"]==J::array({"Human"}));
        assert(!durable->at(1).contains("level")&&!durable->at(1).contains("vendor_value"));
        assert(durable->at(0)["flags"]==rich["flags"]&&durable->at(0)["game_types"]==rich["game_types"]);
        assert(!durable->at(1).contains("flags")&&!durable->at(1).contains("game_types"));
        auto malformedModes=rich;malformedModes["game_types"]=J::array({1});
        assert(!Cache::WriteItemObservations(orderRoot,J::array({malformedModes}),Cache::ReferenceSnapshotTime(),accepted));
        assert(Cache::ReadItems(orderRoot,D::Details,true)==durable);
        auto rejected=rich;rejected["level"]=-1;
        assert(!Cache::WriteItemObservations(orderRoot,J::array({rejected}),Cache::ReferenceSnapshotTime(),accepted));
        rejected=rich;rejected["restrictions"]=J::array({1});
        assert(!Cache::WriteItemObservations(orderRoot,J::array({rejected}),Cache::ReferenceSnapshotTime(),accepted));
        assert(Cache::ReadItems(orderRoot,D::Details,true)==durable);
        rich["restrictions"]=J::array();rich["flags"]=J::array();rich["game_types"]=J::array();
        assert(Cache::WriteItemObservations(orderRoot,J::array({rich}),Cache::ReferenceSnapshotTime(),accepted));
        auto emptyLists=Cache::ReadItems(orderRoot,D::Details)->at(0);
        assert(emptyLists["restrictions"]==J::array()&&emptyLists["flags"]==J::array()&&emptyLists["game_types"]==J::array());
    }
    {
        // Direct schema preserves a complete item, timestamp and missing optional fields.
        namespace Cache=AlterEgo::Cache;
        const auto path=temp.dir/"item-extras-rev1.db";
        Cache::PublicCacheConnection db(path.u8string(),DB::Connection::OpenMode::Create);
        db.Exec("INSERT INTO reference_items(id,name,complete,verified_at) VALUES(77,'Prior',1,12345)");
        assert(db.Scalar("PRAGMA user_version")==Cache::kPublicSchemaVersion);
        assert(db.Scalar("SELECT count(*) FROM reference_items WHERE id=77 AND name='Prior' AND complete=1 AND verified_at=12345 AND optional_metadata IS NULL")==1);
        const auto rows=Cache::ReadItemRows(db,Cache::ItemDataset::Details,true);
        assert(rows.size()==1&&!rows[0].contains("level")&&!rows[0].contains("vendor_value")&&!rows[0].contains("restrictions"));
    }
    {
        namespace Cache=AlterEgo::Cache;
        const auto path=temp.dir/"stat-formulas-rev1.db";
        Cache::PublicCacheConnection db(path.u8string(),DB::Connection::OpenMode::Create);
        db.Exec("INSERT INTO reference_itemstats(id,name) VALUES(7,'Old stat'); INSERT INTO reference_itemstats_attributes(id,ordinal,value) VALUES(7,0,'Power')");
        auto rows=Cache::ReadReferenceRows(db,Cache::ReferenceDataset::ItemStats);
        assert(rows.size()==1&&rows[0]["attributes"]==Cache::ReferenceJson::array({"Power"})&&!rows[0].contains("formulas"));
    }
    {
        // Selective artwork maintenance must retain verified current public rows.
        namespace Cache=AlterEgo::Cache;
        namespace Storage=AlterEgo::Storage;
        const auto root=(temp.dir/"artwork-reset-isolation").u8string();
        const Storage::Paths paths(root);
        std::filesystem::create_directories(paths.CacheDirectory());
        const auto path=paths.PublicCache();
        {
            Cache::PublicCacheConnection db(path.u8string(),DB::Connection::OpenMode::Create);
            db.Exec("INSERT INTO reference_items(id,name,complete,verified_at) VALUES(78,'Retain',1,12345)");
        }
        std::string error;
        assert(Storage::ScheduleMaintenance(root,Storage::CacheOperation::Artwork,error));
        assert(Storage::RunStartupMaintenance(root).success);
        DB::Connection db(path.u8string(),DB::Connection::OpenMode::Existing);
        assert(db.Scalar("PRAGMA user_version")==Cache::kPublicSchemaVersion);
        assert(db.Scalar("SELECT count(*) FROM reference_items WHERE id=78 AND verified_at=12345")==1);
    }
    {
        namespace Storage=AlterEgo::Storage;
        const auto root=temp.dir.u8string();
        const Storage::Paths paths(root);
        const auto missingRoot=(temp.dir/"missing-root").u8string();
        auto missing=Storage::InspectStorage(missingRoot);
        assert(missing.publicCache.status=="Not created");
        assert(!std::filesystem::exists(missingRoot));
        std::filesystem::create_directories(paths.CacheDirectory()/"textures");
        Storage::WriteMigrationBytes(paths.CacheDirectory()/"textures"/"test.dat","1234");
        const auto result=Storage::InspectStorage(root);
        assert(result.publicCache.healthy&&result.publicCache.schema==AlterEgo::Cache::kPublicSchemaVersion&&result.artworkBytes==4);
        assert(!result.datasets.empty());
        auto items=std::find_if(result.datasets.begin(),result.datasets.end(),
            [](const auto& d){return d.label=="Items";});
        assert(items!=result.datasets.end()&&items->records==1);
        const auto foreign=temp.dir/"foreign.db";
        {
            DB::Connection db(foreign.u8string(),DB::Connection::OpenMode::Create);
            db.Exec("PRAGMA application_id=1234");
        }
        std::vector<Storage::DatasetDiagnostic> rows;
        auto rejected=Storage::InspectDatabase(foreign,AlterEgo::Cache::kPublicApplicationId,AlterEgo::Cache::kPublicSchemaVersion,true,rows);
        assert(!rejected.healthy&&rows.empty());
        DB::Connection readOnly(paths.PublicCache().u8string(),DB::Connection::OpenMode::ReadOnly);
        bool failed=false;
        try{readOnly.Exec("DELETE FROM reference_items");}catch(const DB::Error&){failed=true;}
        assert(failed);
    }
    {
        namespace Storage=AlterEgo::Storage;
        namespace Cache=AlterEgo::Cache;
        using J=Cache::CharacterRows::Json;
        const auto root=(temp.dir/"maintenance").u8string();
        const Storage::Paths paths(root);
        std::filesystem::create_directories(paths.LibraryDirectory());
        std::filesystem::create_directories(paths.ConfigDirectory());
        std::filesystem::create_directories(paths.CacheDirectory()/"wiki_images");
        Storage::WriteMigrationBytes(paths.Library() ,"durable");
        Storage::WriteMigrationBytes(paths.LibraryDirectory()/"ach_tracked.json","pins");
        Storage::WriteMigrationBytes(paths.ConfigDirectory()/"settings.json","settings");
        Storage::WriteMigrationBytes(paths.CacheDirectory()/"wiki_images"/"42.jpg","image");
        Storage::WriteMigrationBytes(paths.WikiImages()/"42.preview.json","preview");
        assert(Cache::WriteCharacters(root,J{{"last_updated",100},{"characters",J::array({{{"name","Hero"},{"account_name","A"}}})}}));
        Cache::AchievementSnapshot progress;progress.fetchedAt=100;
        assert(Cache::WriteAchievements(root,"A",progress));
        {
            Cache::AccountCacheConnection db(paths.AccountCache().u8string(),DB::Connection::OpenMode::Existing);
            db.Exec("INSERT INTO native_roster_state VALUES('A',100); INSERT INTO native_rosters VALUES('A','Hero');"
                "INSERT INTO native_inventory_scopes VALUES('A','Roster','','Ready',100,100),('A','Bags','Hero','Ready',100,100),('A','Bank','','Ready',100,100),('A','Wallet','','Ready',100,100);"
                "INSERT INTO native_wallet VALUES('A',1,100); INSERT INTO native_guild_access VALUES('A','guild');"
                "INSERT INTO native_guilds VALUES('guild','Guild','G','Ready',100,100); INSERT INTO native_guild_sections VALUES('guild','one',0,10,10);");
            db.Exec("INSERT INTO activity_scopes VALUES('A','Hero',1,1,'2021-02-03T04:05:06Z','Warrior','Human','Core',100,0,0,0),"
                "('A','Hero',1,1,'2021-02-03T04:05:06Z','Warrior','Human','Bags',100,0,0,0),"
                "('A','',0,0,'','','','Bank',100,0,0,0)");
        }
        using WikiKind=Cache::Wiki::Kind;
        const auto wikiLegacy=paths.CacheDirectory()/"wiki_images"/"legacy_metadata.json";
        const J wikiData={{"42",{{"acquisition","Dungeon"},{"vendor","Vendor"}}}};
        Storage::WriteMigrationBytes(wikiLegacy,wikiData.dump());
        assert(!Cache::Wiki::Read(root,WikiKind::Metadata));
        assert(AlterEgo::Storage::ReadMigrationBytes(wikiLegacy)==wikiData.dump());
        assert(Cache::Wiki::Write(root,WikiKind::Metadata,wikiData));
        Storage::WriteMigrationBytes(wikiLegacy,"{}");
        assert(Cache::Wiki::Read(root,WikiKind::Metadata)==wikiData);
        const J wikiFailures={{"skins",{{"42",100}}},{"currencies",{{"Karma",200}}}};
        assert(Cache::Wiki::Write(root,WikiKind::Failures,wikiFailures));
        // Rev 1 retains confirmed failures and rejects the obsolete flat
        // experimental input without changing the current rows.
        assert(!Cache::Wiki::Write(root,WikiKind::Failures,J{{"42",300}}));
        assert(Cache::Wiki::Read(root,WikiKind::Failures)==wikiFailures);
        const AlterEgo::WikiArtwork::Source preview{"File:Hero.jpg","https://wiki.guildwars2.com/images/a/ab/Hero.jpg","Hero","abc123",100,3};
        AlterEgo::ArtworkIndex::WithDb(paths.ArtworkCache(),[&](auto& db){
            assert(Cache::Wiki::ReadPreviewSources(db).empty());
            assert(Cache::Wiki::StorePreviewSource(db,42,preview));
            auto invalid=preview;invalid.revision="../bad";
            assert(!Cache::Wiki::StorePreviewSource(db,42,invalid));
            auto older=preview;older.verified=99;older.revision="old";
            assert(!Cache::Wiki::StorePreviewSource(db,42,older));
            auto rows=Cache::Wiki::ReadPreviewSources(db);
            assert(rows.size()==1&&rows.at(42).revision==preview.revision&&rows.at(42).verified==100);
            auto newer=preview;newer.verified=101;newer.revision="new";
            assert(Cache::Wiki::StorePreviewSource(db,42,newer));
        });
        AlterEgo::ArtworkIndex::WithDb(paths.ArtworkCache(),[](auto& db){
            const auto rows=Cache::Wiki::ReadPreviewSources(db);
            assert(rows.size()==1&&rows.at(42).revision=="new"&&rows.at(42).verified==101);
        });
        assert(!Cache::Wiki::Write(root,WikiKind::Metadata,J{{"bad",{{"vendor","Bad"}}}}));
        assert(Cache::Wiki::Read(root,WikiKind::Metadata)==wikiData);
        std::string error;
        assert(Storage::ScheduleMaintenance(root,Storage::CacheOperation::Characters,error));
        assert(!Storage::ScheduleMaintenance(root,Storage::CacheOperation::All,error));
        assert(Cache::ReadCharacters(root).has_value()); // not a live deletion
        auto result=Storage::RunStartupMaintenance(root);
        assert(result.attempted&&result.success&&!Storage::MaintenancePending(root));
        assert(!Cache::ReadCharacters(root).has_value());
        assert(Cache::ReadAchievements(root,"A").has_value());
        {
            Cache::AccountCacheConnection db(paths.AccountCache().u8string(),DB::Connection::OpenMode::Existing);
            assert(db.Scalar("SELECT count(*) FROM native_rosters")==0);
            assert(db.Scalar("SELECT count(*) FROM native_inventory_scopes WHERE scope='Bags'")==0);
            assert(db.Scalar("SELECT count(*) FROM native_inventory_scopes WHERE scope='Bank'")==1);
            assert(db.Scalar("SELECT count(*) FROM native_wallet")==1);
            assert(db.Scalar("SELECT count(*) FROM activity_scopes WHERE character<>''")==0);
            assert(db.Scalar("SELECT count(*) FROM activity_scopes WHERE scope='Bank'")==1);
            db.Exec("INSERT INTO activity_scopes VALUES('A','Hero',1,1,'2021-02-03T04:05:06Z','Warrior','Human','Core',101,0,0,0),"
                "('A','Hero',1,1,'2021-02-03T04:05:06Z','Warrior','Human','Bags',101,0,0,0)");
            db.Exec("INSERT INTO native_roster_state VALUES('A',101); INSERT INTO native_rosters VALUES('A','Hero');"
                "INSERT INTO native_inventory_scopes VALUES('A','Roster','','Ready',101,101),('A','Account profile','','Ready',101,101)");
        }
        assert(Storage::ScheduleMaintenance(root,Storage::CacheOperation::Inventory,error));
        assert(Storage::RunStartupMaintenance(root).success);
        {
            Cache::AccountCacheConnection db(paths.AccountCache().u8string(),DB::Connection::OpenMode::Existing);
            assert(db.Scalar("SELECT count(*) FROM native_inventory_scopes")==2);
            assert(db.Scalar("SELECT count(*) FROM native_inventory_scopes WHERE scope='Account profile'")==1);
            assert(db.Scalar("SELECT count(*) FROM native_rosters")==1);
            assert(db.Scalar("SELECT count(*) FROM native_wallet")==0);
            assert(db.Scalar("SELECT count(*) FROM native_wallet_api_fallback")==0);
            assert(db.Scalar("SELECT count(*) FROM native_guild_access")==0);
            assert(db.Scalar("SELECT count(*) FROM native_guild_sections")==0);
            assert(db.Scalar("SELECT count(*) FROM activity_scopes")==1);
            assert(db.Scalar("SELECT count(*) FROM activity_scopes WHERE scope='Core'")==1);
        }
        assert(Cache::ReadAchievements(root,"A").has_value());
        const auto inspected=Storage::InspectStorage(root);
        assert(inspected.accountCache.healthy);
        assert(std::any_of(inspected.datasets.begin(),inspected.datasets.end(),[](const auto& item){
            return item.label=="Activity verification scopes"&&item.records==1&&item.refreshedAt==101;
        }));
        assert(Storage::ScheduleMaintenance(root,Storage::CacheOperation::PublicCatalog,error));
        assert(Storage::RunStartupMaintenance(root).success);
        assert(Cache::ReadAchievements(root,"A").has_value());
        AlterEgo::ArtworkIndex::WithDb(paths.ArtworkCache(),[](auto& db){assert(Cache::Wiki::ReadPreviewSources(db).count(42)==1);});
        assert(Storage::ScheduleMaintenance(root,Storage::CacheOperation::AccountProgress,error));
        assert(Storage::RunStartupMaintenance(root).success);
        assert(!Cache::ReadAchievements(root,"A").has_value());
        {
            Cache::AccountCacheConnection db(paths.AccountCache().u8string(),DB::Connection::OpenMode::Existing);
            assert(db.Scalar("SELECT count(*) FROM native_inventory_scopes WHERE scope='Account profile'")==0);
            assert(db.Scalar("SELECT count(*) FROM native_inventory_scopes WHERE scope='Roster'")==1);
        }
        assert(Cache::Wiki::Read(root,WikiKind::Metadata)==wikiData);
        assert(Storage::ScheduleMaintenance(root,Storage::CacheOperation::Artwork,error));
        assert(Storage::RunStartupMaintenance(root).success);
        assert(!std::filesystem::exists(paths.CacheDirectory()/"wiki_images"/"42.jpg"));
        assert(!std::filesystem::exists(paths.WikiImages()/"42.preview.json"));
        AlterEgo::ArtworkIndex::WithDb(paths.ArtworkCache(),[](auto& db){assert(Cache::Wiki::ReadPreviewSources(db).empty());});
        assert(Cache::Wiki::Read(root,WikiKind::Metadata)==wikiData);
        assert(Cache::Wiki::Read(root,WikiKind::Failures)==
            (J{{"skins",J::object()},{"currencies",J::object()}}));
        // Replace the disposable DB with corrupt bytes: full recovery never
        // opens it or silently discards it.
        std::filesystem::remove(paths.PublicCache());
        Storage::WriteMigrationBytes(paths.PublicCache(),"damaged database");
        Storage::WriteMigrationBytes(paths.CacheDirectory()/"public_anet.db-wal","sidecar");
        assert(Storage::ScheduleMaintenance(root,Storage::CacheOperation::All,error));
        assert(Storage::RunStartupMaintenance(root).success);
        assert(!std::filesystem::exists(paths.CacheDirectory()));
        bool quarantined=false;
        for(const auto& entry:std::filesystem::directory_iterator(paths.CacheQuarantine())) {
            const auto candidate=entry.path()/"cache"/"public_anet.db";
            if(std::filesystem::exists(candidate)) {
                assert(Storage::ReadMigrationBytes(candidate)=="damaged database");
                assert(Storage::ReadMigrationBytes(candidate.parent_path()/"public_anet.db-wal")=="sidecar");
                quarantined=true;
            }
        }
        assert(quarantined);
        assert(Storage::ReadMigrationBytes(paths.Library())=="durable");
        assert(Storage::ReadMigrationBytes(paths.LibraryDirectory()/"ach_tracked.json")=="pins");
        assert(Storage::ReadMigrationBytes(paths.ConfigDirectory()/"settings.json")=="settings");
        assert(!Storage::RunStartupMaintenance(root).attempted);
    }
    {
        namespace C=AlterEgo::Cache;
        namespace I=AlterEgo::CharacterIdentity;
        namespace L=AlterEgo::NativeInventory::LiveStorage;
        namespace LS=C::LiveStorageStore;
        namespace S=AlterEgo::Storage;
        const auto root=(temp.dir/"private-live-storage").u8string();
        const S::Paths paths(root);
        std::filesystem::create_directories(paths.CacheDirectory());
        // Exercise populated revision 3 -> 4, not only new databases.
        {
            DB::Connection db(paths.AccountCache().u8string(),DB::Connection::OpenMode::Create);
            DB::Migrate(db,S::Rev1::AccountCacheApplicationId,3,C::UpgradeAccountCacheSchema);
            db.Exec("INSERT INTO cache_character_identity_state VALUES('A',1); INSERT INTO cache_character_bindings VALUES('A','Hero',1,'2021-02-03T04:05:06Z','Warrior','Human',1);"
                "INSERT INTO native_inventory_scopes VALUES('A','Bank','','Ready',100,100);"
                "INSERT INTO native_inventory_slots VALUES('A','Bank','','0',11,2,1,'',-1,-1);"
                "INSERT INTO native_inventory_slot_stamps VALUES('A','Bank','',100000001);");
        }
        C::AccountCacheConnection db(paths.AccountCache().u8string(),DB::Connection::OpenMode::Existing);
        assert(db.Scalar("PRAGMA user_version")==S::Rev1::AccountCacheSchemaVersion);
        assert(db.Scalar("SELECT quantity FROM native_inventory_slots")==2);
        const auto evidence=I::Normalize({"2021-02-03T04:05:06Z","Warrior","Human"});assert(evidence);
        const I::Address address{"A","Hero",{1,*evidence,1},1};
        const auto known=[](uint32_t n){return GWL_U32{GWL_VALUE_KNOWN,n};};
        const GWL_ItemRow occupied{GWL_ITEM_POSITION,0,0,GWL_SLOT_OCCUPIED,known(11),known(5),{}},
            empty{GWL_ITEM_POSITION,0,1,GWL_SLOT_EMPTY,{},{},{}};
        GWL_BoundItemRow bound{occupied,{}};
        bound.binding.account_bound=known(0);bound.binding.character_bound=known(1);
        bound.binding.owner_state=GWL_OWNER_KNOWN;std::memcpy(bound.binding.bound_character,"Other",5);
        const auto bank=L::QualifyBoundReply(L::Domain::Bank,"A","",GWL_PARTIAL,{bound,{empty,{}}},true);assert(bank);
        const auto bankFields=LS::Fields(L::Domain::Bank,address,*bank);assert(bankFields&&bankFields->size()==2);
        assert(LS::Capture(root,L::Domain::Bank,address,100000001,*bank,[]{return true;}).Complete(2));
        auto receipt=LS::Capture(root,L::Domain::Bank,address,100000002,*bank,[]{return true;});
        assert(receipt.Complete(2));
        auto rows=LS::Read(db,L::Domain::Bank,address);
        assert(rows.size()==2&&rows[0].field.quantity==5&&rows[1].field.item==0&&rows[1].field.quantity==0);
        assert(rows[0].Eligible(receipt.stamp)&&!rows[0].Eligible(0)&&!rows[0].Eligible(receipt.stamp+1));
        assert(db.Scalar("SELECT quantity FROM native_inventory_slots")==2);
        assert(db.Scalar("SELECT success FROM native_inventory_scopes")==100);
        // The ordinary publication retains its API stock exactly once.
        // Contradictions protect stock eligibility, not API activity status.
        auto projection=AlterEgo::NativeInventory::ReadPrivateProjection(db);
        assert(projection.states.size()==1&&projection.states[0].liveConflict&&projection.states[0].status=="Ready");
        assert(projection.states[0].liveConflictScoped&&projection.positionConflicts.count({"A","Bank","",11})==1);
        assert(projection.rows.size()==1&&projection.rows[0].slot.count==2);
        // A partial observation of another coordinate cannot invalidate
        // an independently qualified API row outside that observation.
        db.Exec("INSERT INTO native_inventory_slots VALUES('A','Bank','','2',44,3,1,'',-1,-1)");
        db.Exec("INSERT INTO native_inventory_slots VALUES('A','Bank','','@installed/0-0/0',777,1,1,'',-1,-1)");
        const auto scoped=AlterEgo::NativeInventory::ReadPrivateProjection(db);
        assert(scoped.states[0].liveConflictScoped&&scoped.positionConflicts.count({"A","Bank","",11})==1);
        assert(scoped.positionConflicts.count({"A","Bank","",44})==0&&scoped.rows.size()==3);
        assert(scoped.positionConflicts.count({"A","Bank","",777})==1);
        db.Exec("DELETE FROM native_inventory_slots WHERE account='A' AND scope='Bank' AND position='@installed/0-0/0'");
        db.Exec("DELETE FROM native_inventory_slots WHERE account='A' AND scope='Bank' AND position='2'");
        assert(projection.liveItems.size()==2);
        const auto& emptyEvidence=projection.liveItems[0];
        assert(emptyEvidence.slot.scope=="Bank"&&emptyEvidence.slot.position=="1"&&
            emptyEvidence.slot.id==0&&emptyEvidence.slot.count==0&&emptyEvidence.observedUs==100000002);
        const auto& occupiedEvidence=projection.liveItems[1];
        assert(occupiedEvidence.slot.id==11&&occupiedEvidence.slot.count==5&&occupiedEvidence.slot.position=="0");
        assert(occupiedEvidence.slot.binding==AlterEgo::NativeInventory::Binding::Character&&occupiedEvidence.slot.boundTo=="Other"&&occupiedEvidence.observedUs==100000002);
        assert(rows[0].field.binding&&rows[0].field.binding->accountBound==false&&rows[0].field.binding->owner=="Other");
        auto matching=occupied;matching.quantity=known(2);
        const auto agreement=L::Qualify(L::Domain::Bank,"A","",L::Extent{2,{},true},GWL_PARTIAL,{matching});assert(agreement);
        assert(LS::Capture(root,L::Domain::Bank,address,100000003,*agreement,[]{return true;}).Complete(1));
        assert(!LS::Read(db,L::Domain::Bank,address).front().field.binding);
        assert(db.Scalar("SELECT count(*) FROM private_live_storage_binding")==0);
        projection=AlterEgo::NativeInventory::ReadPrivateProjection(db);
        assert(!projection.states[0].liveConflict); // omitted API position is not a contradiction
        auto change=occupied;change.quantity=known(7);
        const auto partial=L::Qualify(L::Domain::Bank,"A","",L::Extent{2,{},true},GWL_PARTIAL,{change});assert(partial);
        receipt=LS::Capture(root,L::Domain::Bank,address,100000004,*partial,[]{return true;});
        assert(receipt.Complete(1));rows=LS::Read(db,L::Domain::Bank,address);
        assert(rows[0].field.quantity==7&&rows[0].Eligible(receipt.stamp)&&!rows[1].Eligible(receipt.stamp));
        receipt=LS::Capture(root,L::Domain::Bank,address,100000002,*bank,[]{return true;});
        assert(receipt.fields.empty()&&LS::Read(db,L::Domain::Bank,address)[0].field.quantity==7);
        int fences=0;
        assert(LS::Capture(root,L::Domain::Bank,address,100000005,*bank,[&]{return ++fences<3;}).fields.empty());
        assert(LS::Read(db,L::Domain::Bank,address)[0].observedUs==100000004);
        assert(AlterEgo::NativeInventory::ReadPrivateProjection(db).states[0].liveConflict);
        auto wrong=address;wrong.binding.revision++;
        assert(LS::Read(db,L::Domain::Bank,wrong).empty());
        assert(LS::Capture(root,L::Domain::Bank,wrong,100000004,*bank,[]{return true;}).fields.empty());
        db.Exec("UPDATE native_inventory_slot_stamps SET observed_us=100000004");
        rows=LS::Read(db,L::Domain::Bank,address);
        assert(rows[0].Eligible(100000004)&&rows[0].apiUs==100000004);
        projection=AlterEgo::NativeInventory::ReadPrivateProjection(db);
        assert(projection.states[0].liveConflict&&projection.liveItems.size()==2); // equal request start preserves the conflict
        assert(std::any_of(projection.liveItems.begin(),projection.liveItems.end(),[](const auto& row){
            return row.slot.id==11&&row.slot.count==7&&row.observedUs==100000004&&row.apiUs==100000004;
        }));
        const auto setBankStart=[&](int64_t stamp){
            auto q=db.Prepare("UPDATE native_inventory_slot_stamps SET observed_us=? WHERE scope='Bank'");
            q.Bind(1,stamp);q.Execute();
        };
        constexpr auto buffer=AlterEgo::RefreshEngine::PrecedenceUs;
        setBankStart(100000004+buffer-1);
        assert(AlterEgo::NativeInventory::ReadPrivateProjection(db).states[0].liveConflict);
        setBankStart(100000004+buffer);
        assert(!AlterEgo::NativeInventory::ReadPrivateProjection(db).states[0].liveConflict);
        setBankStart(100000004);
        const auto equalReceipt=LS::Capture(root,L::Domain::Bank,address,100000004,*bank,[]{return true;});
        assert(equalReceipt.fields.size()==1&&equalReceipt.fields.front().item==0); // independent empty coordinate
        assert(LS::Capture(root,L::Domain::Bank,address,100000004,*bank,[]{return true;}).fields.empty()); // same-source replay
        db.Exec("DELETE FROM native_inventory_slot_stamps");
        assert(LS::ApiWatermark(db,L::Domain::Bank,address)==100999999);
        // A complete extent removes obsolete coordinates without
        // manufacturing empty slots. Its durable protection survives receipt
        // expiration and a stale replay; newer comparable evidence resolves it.
        db.Exec("INSERT INTO native_inventory_slots VALUES('A','Bank','','2',11,2,1,'',-1,-1)");
        auto beyond=matching;beyond.position=2;
        const auto extended=L::Qualify(L::Domain::Bank,"A","",L::Extent{3,{},true},GWL_PARTIAL,{beyond});assert(extended);
        assert(LS::Capture(root,L::Domain::Bank,address,101000000,*extended,[]{return true;}).Complete(1));
        const auto whole=L::Qualify(L::Domain::Bank,"A","",L::Extent{2,{},true},GWL_OK,{matching,empty});assert(whole&&whole->completePositions);
        receipt=LS::Capture(root,L::Domain::Bank,address,101000001,*whole,[]{return true;});
        assert(receipt.Complete(2)&&receipt.completePositions);
        assert(LS::Read(db,L::Domain::Bank,address).size()==2);
        assert(db.Scalar("SELECT positions FROM private_live_storage_coverage WHERE scope='Bank'")==2);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_slots WHERE scope='Bank'")==2);
        assert(AlterEgo::NativeInventory::ReadPrivateProjection(db).states[0].liveConflict);
        assert(LS::Capture(root,L::Domain::Bank,address,101000000,*extended,[]{return true;}).fields.empty());
        assert(LS::Read(db,L::Domain::Bank,address).size()==2);
        assert(LS::Capture(root,L::Domain::Bank,address,101000002,*extended,[]{return true;}).Complete(1));
        // A newer omitted coordinate must not be pruned by an older
        // complete reply even when every submitted field wins its write.
        auto newer=LS::Capture(root,L::Domain::Bank,address,101000004,*extended,[]{return true;});
        assert(newer.Complete(1)&&!newer.completePositions);
        auto olderWhole=LS::Capture(root,L::Domain::Bank,address,101000003,*whole,[]{return true;});
        assert(olderWhole.Complete(2)&&!olderWhole.completePositions);
        assert(LS::Read(db,L::Domain::Bank,address).size()==3);
        assert(db.Scalar("SELECT observed_us FROM private_live_storage_coverage WHERE scope='Bank'")==101000001);
        assert(!AlterEgo::NativeInventory::ReadPrivateProjection(db).states[0].liveConflict);
        receipt=LS::Capture(root,L::Domain::Bank,address,101000005,*whole,[]{return true;});
        assert(receipt.Complete(2)&&receipt.completePositions);
        assert(AlterEgo::NativeInventory::ReadPrivateProjection(db).states[0].liveConflict);
        // Restore the API start, then test the exact extent boundary.
        db.Exec("INSERT INTO native_inventory_slot_stamps VALUES('A','Bank','',101000006) ON CONFLICT(account,scope,character) DO UPDATE SET observed_us=excluded.observed_us");
        assert(AlterEgo::NativeInventory::ReadPrivateProjection(db).states[0].liveConflict);
        setBankStart(101000005+buffer);
        assert(!AlterEgo::NativeInventory::ReadPrivateProjection(db).states[0].liveConflict);
        setBankStart(101000006); // independent fixture for the next observation
        // Occupied unknown quantities survive retention and do not erase a
        // comparable API count. A different item still contradicts occupancy.
        auto unknownQuantity=occupied;unknownQuantity.quantity={};
        auto unknownBank=L::Qualify(L::Domain::Bank,"A","",L::Extent{2,{},true},GWL_OK,{unknownQuantity,empty});
        assert(unknownBank&&unknownBank->completePositions);
        receipt=LS::Capture(root,L::Domain::Bank,address,101000007,*unknownBank,[]{return true;});
        assert(receipt.Complete(2)&&receipt.completePositions);
        assert(db.Scalar("SELECT observed_us FROM private_live_storage_coverage WHERE scope='Bank'")==101000007);
        projection=AlterEgo::NativeInventory::ReadPrivateProjection(db);
        // The newer complete extent contradicts the old out-of-extent API
        // occupant even though the matching in-extent quantity is unknown.
        assert(projection.states[0].liveConflict);
        AlterEgo::NativeInventory::LiveItemAdmission current;
        current.account="A";current.character="Hero";current.receipts={{"Bank",101000007}};
        current.completeRows={{"Bank",2}};
        assert(current.CompleteScope(projection.liveItems,"A","Bank",""));
        assert(!current.CompleteQuantities(projection.liveItems,"A","Bank",""));
        assert(std::any_of(projection.liveItems.begin(),projection.liveItems.end(),[](const auto& row){
            return row.slot.id==11&&row.slot.position=="0"&&!AlterEgo::NativeInventory::LiveQuantityKnown(row.slot);
        }));
        assert(db.Scalar("SELECT quantity FROM native_inventory_slots WHERE scope='Bank' AND position='0'")==2);
        unknownQuantity.item_id=known(12);
        unknownBank=L::Qualify(L::Domain::Bank,"A","",L::Extent{2,{},true},GWL_PARTIAL,{unknownQuantity,empty});
        assert(unknownBank&&LS::Capture(root,L::Domain::Bank,address,101000008,*unknownBank,[]{return true;}).Complete(2));
        assert(AlterEgo::NativeInventory::ReadPrivateProjection(db).states[0].liveConflict);
        setBankStart(101000009);
        assert(AlterEgo::NativeInventory::ReadPrivateProjection(db).states[0].liveConflict);
        setBankStart(101000008+buffer);
        assert(!AlterEgo::NativeInventory::ReadPrivateProjection(db).states[0].liveConflict);
        // Character-scoped and shared account observations remain independent.
        const GWL_ItemRow bagRow{GWL_BAG_POSITION,0,0,GWL_SLOT_OCCUPIED,known(99),known(1),known(1)};
        const auto bag=L::Qualify(L::Domain::Bags,"A","Hero",L::Extent{0,{1u},true},GWL_OK,{occupied,bagRow});assert(bag&&bag->completePositions);
        const auto shared=L::Qualify(L::Domain::Shared,"A","",L::Extent{2,{},true},GWL_PARTIAL,{empty});assert(shared);
        receipt=LS::Capture(root,L::Domain::Bags,address,101000000,*bag,[]{return true;});
        assert(receipt.Complete(2)&&receipt.completePositions);
        assert(db.Scalar("SELECT count(*) FROM private_live_storage_coverage")==2);
        assert(LS::Capture(root,L::Domain::Shared,address,101000000,*shared,[]{return true;}).Complete(1));
        assert(LS::Read(db,L::Domain::Bags,address).size()==2);
        assert(LS::Read(db,L::Domain::Shared,address).size()==1);
        projection=AlterEgo::NativeInventory::ReadPrivateProjection(db);
        assert(projection.liveItems.size()==5);
        const auto hasLive=[&](const auto& predicate){
            return std::any_of(projection.liveItems.begin(),projection.liveItems.end(),predicate);
        };
        assert(hasLive([](const auto& row){return row.slot.scope=="Shared inventory"&&row.slot.id==0&&
            row.slot.count==0&&row.slot.position=="1"&&row.slot.character.empty();}));
        assert(hasLive([](const auto& row){return row.slot.character=="Hero"&&row.slot.id==11;}));
        assert(hasLive([](const auto& row){return AlterEgo::NativeInventory::EquippedBagObservation(row.slot)&&
            row.slot.character=="Hero"&&row.slot.id==99;}));
        assert(hasLive([](const auto& row){return row.slot.scope=="Bank"&&row.slot.id==12&&row.apiUs>row.observedUs;}));
        assert(db.Scalar("SELECT count(*) FROM native_inventory_scopes")==1);
        // Parent replacement retires incomparable historical child
        // evidence, not the API snapshot or an inferred empty slot.
        auto replacement=bagRow;replacement.item_id=known(98);replacement.bag_capacity=known(2);
        auto nextItem=occupied;nextItem.position=1;nextItem.item_id=known(12);nextItem.quantity={};
        const auto newBag=L::Qualify(L::Domain::Bags,"A","Hero",L::Extent{0,{2u},true},
            GWL_PARTIAL,{nextItem,replacement});assert(newBag);
        assert(LS::Capture(root,L::Domain::Bags,address,101000002,*newBag,[]{return true;}).Complete(2));
        auto children=LS::Read(db,L::Domain::Bags,address);
        assert(children.size()==2&&children[0].field.position==1&&children[0].field.item==12&&
            children[0].field.quantity==0&&children[1].field.item==98);
        const auto lateChild=L::Qualify(L::Domain::Bags,"A","Hero",L::Extent{0,{1u},true},
            GWL_PARTIAL,{occupied});assert(lateChild);
        assert(LS::Capture(root,L::Domain::Bags,address,101000001,*lateChild,[]{return true;}).fields.empty());
        assert(LS::Read(db,L::Domain::Bags,address).size()==2);
        // A missing position is not an empty one: the same parent
        // observed without children preserves older child evidence.
        const auto sameBag=L::Qualify(L::Domain::Bags,"A","Hero",L::Extent{0,{2u},true},
            GWL_PARTIAL,{replacement});assert(sameBag);
        assert(LS::Capture(root,L::Domain::Bags,address,101000003,*sameBag,[]{return true;}).Complete(1));
        children=LS::Read(db,L::Domain::Bags,address);
        assert(children.size()==2&&children[0].observedUs==101000002);
        assert(LS::Capture(root,L::Domain::Bags,address,101000004,*lateChild,[]{return true;}).Complete(1));
        // Independently smaller capacity removes only coordinates
        // beyond the new extent; same-item in-range evidence survives.
        replacement.bag_capacity=known(1);
        const auto smaller=L::Qualify(L::Domain::Bags,"A","Hero",L::Extent{0,{1u},true},
            GWL_PARTIAL,{replacement});assert(smaller);
        assert(LS::Capture(root,L::Domain::Bags,address,101000005,*smaller,[]{return true;}).Complete(1));
        children=LS::Read(db,L::Domain::Bags,address);
        assert(children.size()==2&&children[0].field.position==0&&children[0].field.item==11);
        assert(LS::Capture(root,L::Domain::Bags,address,101000004,*newBag,[]{return true;}).fields.empty());
        const GWL_ItemRow emptyBag{GWL_BAG_POSITION,0,0,GWL_SLOT_EMPTY,{},{},{}};
        const auto removed=L::Qualify(L::Domain::Bags,"A","Hero",L::Extent{0,{0u},true},
            GWL_PARTIAL,{emptyBag});assert(removed);
        int bagFences=0;
        assert(LS::Capture(root,L::Domain::Bags,address,101000006,*removed,[&]{return ++bagFences<3;}).fields.empty());
        assert(LS::Read(db,L::Domain::Bags,address).size()==2);
        assert(LS::Capture(root,L::Domain::Bags,address,101000006,*removed,[]{return true;}).Complete(1));
        children=LS::Read(db,L::Domain::Bags,address);
        assert(children.size()==1&&children[0].field.kind==GWL_BAG_POSITION&&!children[0].field.item);
        assert(LS::Capture(root,L::Domain::Bags,address,101000005,*lateChild,[]{return true;}).fields.empty());
        S::MaintenanceDetail::InvalidateAccountDatabase(paths.AccountCache(),S::CacheOperation::Characters);
        assert(db.Scalar("SELECT count(*) FROM private_live_storage_values WHERE scope='Bags'")==0);
        assert(db.Scalar("SELECT count(*) FROM private_live_storage_coverage")==1);
        assert(db.Scalar("SELECT count(*) FROM private_live_storage_coverage WHERE scope='Bags'")==0);
        assert(db.Scalar("SELECT count(*) FROM private_live_storage_values")==3);
        S::MaintenanceDetail::InvalidateAccountDatabase(paths.AccountCache(),S::CacheOperation::Inventory);
        assert(db.Scalar("SELECT count(*) FROM private_live_storage_values")==0);
        assert(db.Scalar("SELECT count(*) FROM private_live_storage_coverage")==0);
        db.Verify();
    }
    {
        namespace C=AlterEgo::Cache;
        namespace I=AlterEgo::CharacterIdentity;
        namespace L=AlterEgo::NativeInventory::LiveStorage;
        namespace LS=C::LiveStorageStore;
        namespace S=AlterEgo::Storage;
        const auto root=(temp.dir/"private-live-quantity-conflicts").u8string();
        const S::Paths paths(root);
        std::filesystem::create_directories(paths.CacheDirectory());
        // Populate revision 9 before migrating; historical known counts
        // remain exactly as originally observed.
        {
            DB::Connection db(paths.AccountCache().u8string(),DB::Connection::OpenMode::Create);
            DB::Migrate(db,S::Rev1::AccountCacheApplicationId,9,C::UpgradeAccountCacheSchema);
            db.Exec("INSERT INTO cache_character_identity_state VALUES('A',1); INSERT INTO cache_character_bindings VALUES('A','Hero',1,'2021-02-03T04:05:06Z','Warrior','Human',1);"
                "INSERT INTO native_inventory_scopes VALUES('A','Bank','','Ready',100,100),('A','Shared inventory','','Ready',100,100),('A','Bags','Hero','Ready',100,100);"
                "INSERT INTO native_inventory_slots VALUES('A','Bank','','0',11,10,1,'',-1,-1),('A','Shared inventory','','0',11,10,1,'',-1,-1),('A','Bags','Hero','0/0',11,10,1,'',-1,-1);"
                "INSERT INTO native_inventory_slot_stamps VALUES('A','Bank','',100000001),('A','Shared inventory','',100000001),('A','Bags','Hero',100000001);"
                "INSERT INTO private_live_storage_values VALUES('A','Bank','',0,0,1,0,0,100000002,11,4,0);");
        }
        C::AccountCacheConnection db(paths.AccountCache().u8string(),DB::Connection::OpenMode::Existing);
        const auto evidence=I::Normalize({"2021-02-03T04:05:06Z","Warrior","Human"});assert(evidence);
        const I::Address address{"A","Hero",{1,*evidence,1},1};
        for(auto domain:{L::Domain::Bank,L::Domain::Shared,L::Domain::Bags}){
            const auto scope=std::string(L::Scope(domain)),character=domain==L::Domain::Bags?std::string("Hero"):std::string{};
            const auto position=character.empty()?"0":"0/0";
            const auto field=[](uint32_t id,uint32_t n){return LS::Field{GWL_ITEM_POSITION,0,0,id,n,0};};
            const auto save=[&](int64_t stamp,std::vector<LS::Field> fields,bool commit=true){
                DB::Transaction tx(db);LS::Receipt receipt;
                assert(LS::Store(db,domain,address,stamp,fields,&receipt));
                if(commit)tx.Commit();
                return receipt;
            };
            const auto conflict=[&](DB::Connection& conn){
                return LS::ReadConflicts(conn).count({address.account,scope,character})!=0;
            };
            const auto api=[&](int64_t stamp,int64_t n){
                auto q=db.Prepare("UPDATE native_inventory_slots SET quantity=? WHERE account='A' AND scope=? AND character=? AND position=?");
                q.Bind(1,n);q.Bind(2,scope);q.Bind(3,character);q.Bind(4,std::string(position));q.Execute();
                auto t=db.Prepare("UPDATE native_inventory_slot_stamps SET observed_us=? WHERE account='A' AND scope=? AND character=?");
                t.Bind(1,stamp);t.Bind(2,scope);t.Bind(3,character);t.Execute();
            };
            save(100000003,{field(11,4)});assert(conflict(db));
            save(100000004,{field(11,0)});assert(conflict(db));
            assert(LS::Read(db,domain,address)[0].field.quantity==0);
            {
                C::AccountCacheConnection reopened(paths.AccountCache().u8string(),DB::Connection::OpenMode::Existing);
                assert(conflict(reopened));
                auto p=AlterEgo::NativeInventory::ReadPrivateProjection(reopened);
                assert(std::any_of(p.liveItems.begin(),p.liveItems.end(),[&](const auto& row){
                    return row.slot.scope==scope&&row.slot.character==character&&row.slot.id==11&&row.slot.count==0;
                }));
            }
            assert(save(100000003,{field(11,10)}).fields.empty());
            assert(save(100000004,{field(11,10)}).fields.empty());assert(conflict(db));
            save(100000005,{field(11,10)},false);assert(conflict(db));
            save(100000005,{field(11,10)});assert(!conflict(db));
            save(100000006,{field(11,4)});save(100000008,{field(11,0)});assert(conflict(db));
            api(100000007,4);assert(!conflict(db)); // quantity watermark, not latest unknown
            api(100000009,10);assert(conflict(db));
            api(100000006+AlterEgo::RefreshEngine::PrecedenceUs,10);assert(!conflict(db));
            api(100000009,10);
            save(100000010,{field(11,4)});save(100000011,{field(11,0)});assert(conflict(db));
            api(100000012,10);assert(conflict(db));
            api(100000010+AlterEgo::RefreshEngine::PrecedenceUs,10);assert(!conflict(db));
            api(100000012,10);
            save(100000013,{field(0,0)});assert(conflict(db));
            save(100000014,{field(11,0)});assert(conflict(db)); // replacement not quantity agreement
            save(100000015,{field(11,10)});assert(!conflict(db));
            save(100000016,{field(12,6)});assert(conflict(db));
            save(100000017,{field(11,0)});assert(conflict(db)); // no cross-occupant donation
            save(100000018,{field(11,10)});assert(!conflict(db));
            save(100000019,{field(11,4)});
            auto elsewhere=field(11,9);elsewhere.position=1;
            save(100000020,{elsewhere});assert(conflict(db)); // omission, independent coordinate
            save(100000021,{field(11,0)});assert(conflict(db));
            auto wrong=address;++wrong.binding.revision;
            LS::Receipt rejected;assert(!LS::Store(db,domain,wrong,100000022,{field(11,10)},&rejected));
            assert(conflict(db));
            save(100000022,{field(11,10)});assert(!conflict(db));
            // A move carries occupancy on each coordinate independently.
            save(100000023,{field(0,0),elsewhere});assert(conflict(db));
            auto positions=LS::Read(db,domain,address);
            assert(positions.size()==2&&positions[0].field.item==0&&positions[1].field.item==11&&positions[1].field.quantity==9);
            elsewhere.item=0;elsewhere.quantity=0;
            save(100000024,{field(11,10),elsewhere});assert(!conflict(db));
        }
        // A parent retirement must also retire the protective child row.
        {
            const auto domain=L::Domain::Bags;
            const LS::Field parent{GWL_BAG_POSITION,0,0,99,0,2};
            const LS::Field child{GWL_ITEM_POSITION,0,0,11,4,0};
            const LS::Field unknown{GWL_ITEM_POSITION,0,0,11,0,0};
            const LS::Field otherBag{GWL_BAG_POSITION,0,1,98,0,2};
            const LS::Field otherChild{GWL_ITEM_POSITION,1,0,11,9,0};
            const auto save=[&](int64_t stamp,const std::vector<LS::Field>& fields){
                DB::Transaction tx(db);assert(LS::Store(db,domain,address,stamp,fields));tx.Commit();
            };
            save(100000025,{parent,child,otherBag,otherChild});
            save(100000026,{parent,unknown});
            assert(db.Scalar("SELECT count(*) FROM private_live_storage_quantity_evidence WHERE scope='Bags' AND container=0")==1);
            assert(db.Scalar("SELECT quantity FROM private_live_storage_values WHERE scope='Bags' AND kind=1 AND container=1 AND position=0")==9);
            auto replacement=parent;replacement.item=97;
            save(100000027,{replacement});
            assert(db.Scalar("SELECT count(*) FROM private_live_storage_quantity_evidence WHERE scope='Bags' AND container=0")==0);
            assert(db.Scalar("SELECT quantity FROM private_live_storage_values WHERE scope='Bags' AND kind=1 AND container=1 AND position=0")==9);

            // The API rows remain durable. Protective conflicts follow only
            // excluded bag geometry, not every position in a resized bag.
            db.Exec("INSERT INTO native_character_bags(account,character,position,item_id,capacity) VALUES('A','Hero',0,97,4),('A','Hero',1,98,4);"
                "INSERT INTO native_inventory_slots VALUES('A','Bags','Hero','0/3',104044,10,1,'',-1,-1),('A','Bags','Hero','0/1',104044,2,1,'',-1,-1),('A','Bags','Hero','1/1',104044,4,1,'',-1,-1),('A','Bags','Hero','@installed/0-0/0/3',777,10,1,'',-1,-1)");
            const auto check=[&](DB::Connection& connection,const std::set<std::string>& expected,bool socketConflict){
                const auto p=AlterEgo::NativeInventory::ReadPrivateProjection(connection);
                const auto it=p.positionConflictRows.find({"A","Bags","Hero",104044});
                assert((it==p.positionConflictRows.end()?std::set<std::string>{}:it->second)==expected);
                assert((p.positionConflicts.count({"A","Bags","Hero",777})!=0)==socketConflict);
                assert(connection.Scalar("SELECT count(*) FROM native_inventory_slots WHERE scope='Bags' AND item_id=104044")==3);
            };
            save(100000028,{replacement});check(db,{"0/3"},true);
            {
                C::AccountCacheConnection reopened(paths.AccountCache().u8string(),DB::Connection::OpenMode::Existing);
                check(reopened,{"0/3"},true);
            }
            replacement.capacity=0;save(100000029,{replacement});check(db,{},false);
            replacement.item=0;save(100000030,{replacement});check(db,{"0/1","0/3"},true);
            replacement.item=97;replacement.capacity=4;save(100000031,{replacement});check(db,{},false);
        }
        // Qualified zero survives persistence and reopening, does not borrow
        // older positive API quantities, and remains separate from unknown.
        for(auto domain:{L::Domain::Bank,L::Domain::Shared,L::Domain::Bags}){
            const std::string scope=L::Scope(domain);
            const auto character=domain==L::Domain::Bags?std::string("Hero"):std::string{};
            LS::Field zero{GWL_ITEM_POSITION,0,0,11,0,0};zero.quantityZero=true;
            const auto save=[&](int64_t stamp,LS::Field f){
                DB::Transaction tx(db);assert(LS::Store(db,domain,address,stamp,{f}));tx.Commit();
            };
            save(100000040,zero);
            {
                C::AccountCacheConnection reopened(paths.AccountCache().u8string(),DB::Connection::OpenMode::Existing);
                const auto rows=LS::Read(reopened,domain,address);
                const auto current=std::find_if(rows.begin(),rows.end(),[](const auto& row){return row.field.kind==GWL_ITEM_POSITION&&row.field.container==0&&row.field.position==0;});
                assert(current!=rows.end()&&current->field.quantityZero&&current->field.QuantityKnown());
                std::vector<AlterEgo::NativeInventory::LiveItemEvidence> evidenceRows;
                LS::AppendItemEvidence(reopened,evidenceRows);
                const auto observed=std::find_if(evidenceRows.begin(),evidenceRows.end(),[&](const auto& row){return row.slot.scope==scope&&row.slot.character==character&&row.slot.id==11&&row.observedUs==100000040;});
                assert(observed!=evidenceRows.end()&&AlterEgo::NativeInventory::LiveQuantityKnown(observed->slot)&&observed->slot.count==0);
                assert(LS::ReadConflicts(reopened).count({address.account,scope,character}));
            }
            auto unknown=zero;unknown.quantityZero=false;
            save(100000041,unknown);
            std::vector<AlterEgo::NativeInventory::LiveItemEvidence> evidenceRows;
            LS::AppendItemEvidence(db,evidenceRows);
            const auto observed=std::find_if(evidenceRows.begin(),evidenceRows.end(),[&](const auto& row){return row.slot.scope==scope&&row.slot.character==character&&row.slot.id==11&&row.observedUs==100000041;});
            assert(observed!=evidenceRows.end()&&!AlterEgo::NativeInventory::LiveQuantityKnown(observed->slot)&&observed->priorCount==0&&observed->priorCountUs==100000040);
            auto positive=zero;positive.quantityZero=false;positive.quantity=10;save(100000042,positive);
            auto empty=unknown;empty.item=0;save(100000043,empty);
        }
        db.Verify();
    }
    {
        namespace C=AlterEgo::Cache;
        namespace I=AlterEgo::CharacterIdentity;
        namespace LC=C::LiveConfigurationStore;
        namespace S=AlterEgo::Storage;
        const auto path=(temp.dir/"private-build-revision16.db").u8string();
        {
            DB::Connection db(path,DB::Connection::OpenMode::Create);
            DB::Migrate(db,S::Rev1::AccountCacheApplicationId,16,C::UpgradeAccountCacheSchema);
            db.Exec("INSERT INTO cache_character_identity_state VALUES('A',1);"
                "INSERT INTO cache_character_bindings VALUES('A','Hero',1,'2021-02-03T04:05:06Z','Warrior','Human',1);"
                "INSERT INTO private_live_configuration_values VALUES('A','Hero',1,1,3,2,0,0,100,4,0,0,0,0,90,0,100);"
                "INSERT INTO private_live_configuration_values VALUES('A','Hero',1,1,3,2,1,0,101,4,8,12,0,0,101,0,0);"
                "INSERT INTO private_live_configuration_values VALUES('A','Hero',1,1,3,2,2,0,102,0,0,0,0,0,0,0,0);");
        }
        C::AccountCacheConnection db(path,DB::Connection::OpenMode::Existing);
        assert(db.Scalar("PRAGMA user_version")==S::Rev1::AccountCacheSchemaVersion);
        assert(db.Scalar("SELECT count(*) FROM private_live_configuration_values WHERE kind=16")==1);
        const auto evidence=I::Normalize({"2021-02-03T04:05:06Z","Warrior","Human"});assert(evidence);
        const I::Address address{"A","Hero",{1,*evidence,1},1};
        auto history=LC::Read(db,address);
        assert(history.size()==3);
        const auto anon=std::find_if(history.begin(),history.end(),[](const auto& row){return LC::AnonymousSpecialization(row.field);});
        assert(anon!=history.end()&&anon->field.empty_traits==5&&anon->observedUs==100&&anon->traitUs[0]==90&&anon->traitUs[2]==100);
        assert(std::any_of(history.begin(),history.end(),[](const auto& row){return row.field.position==1&&row.field.values[0]==8&&row.observedUs==101;}));
        assert(std::any_of(history.begin(),history.end(),[](const auto& row){return row.field.position==2&&row.field.count==0&&row.observedUs==102;}));
        DB::Transaction tx(db);
        const LC::Field parent{LC::Kind::Specialization,2,0,0,4,{7,0,0,0}};
        std::vector<LC::Field> winners;
        assert(LC::Store(db,address,100,{parent},&winners)&&winners.empty());
        assert(LC::Store(db,address,103,{parent},&winners)&&winners.size()==1);
        assert(db.Scalar("SELECT count(*) FROM private_live_configuration_values WHERE kind=16")==0);
        assert(LC::Read(db,address).size()==3);
        tx.Commit();db.Verify();
    }
    {
        namespace C=AlterEgo::Cache;
        namespace I=AlterEgo::CharacterIdentity;
        namespace LC=C::LiveConfigurationStore;
        namespace S=AlterEgo::Storage;
        namespace P=AlterEgo::Live::Configuration::Persistence;
        const auto path=(temp.dir/"private-extended-configuration-v20.db").u8string();
        {
            DB::Connection db(path,DB::Connection::OpenMode::Create);
            DB::Migrate(db,S::Rev1::AccountCacheApplicationId,20,C::UpgradeAccountCacheSchema);
            db.Exec("INSERT INTO cache_character_identity_state VALUES('A',1);"
                "INSERT INTO cache_character_bindings VALUES('A','Hero',1,'2021-02-03T04:05:06Z','Ranger','Human',1);"
                "INSERT INTO private_live_configuration_values VALUES('A','Hero',1,1,7,2,20,0,100,1,42,0,0,0,0,0,0);"
                "INSERT INTO private_live_equipment_binding VALUES('A','Hero',7,2,20,100,42,0,1,0,2,'Other');");
        }
        C::AccountCacheConnection db(path,DB::Connection::OpenMode::Existing);
        assert(db.Scalar("PRAGMA user_version")==S::Rev1::AccountCacheSchemaVersion);
        assert(db.Scalar("SELECT count(*) FROM private_live_equipment_binding WHERE observed_us=100 AND item_id=42 AND owner='Other' AND account_bound=0")==1);
        assert(db.Scalar("SELECT count(*) FROM private_live_configuration_values WHERE kind BETWEEN 17 AND 24")==0);
        const auto evidence=I::Normalize({"2021-02-03T04:05:06Z","Ranger","Human"});assert(evidence);
        const I::Address address{"A","Hero",{1,*evidence,1},1};
        DB::Transaction tx(db);
        AlterEgo::BuildTemplate ranger;ranger.tab=2;ranger.profession="Ranger";ranger.is_active=true;
        ranger.aquatic_skills.empty_slots=1;ranger.aquatic_skills.utilities[0]=77;
        ranger.pets_known=true;ranger.pets.terrestrial[0]=7;ranger.pets_empty_slots=2;
        const auto fields=P::BuildFields(2,&ranger);
        std::vector<LC::Field> winners;
        assert(LC::Store(db,address,110,fields,&winners)&&winners.size()==5);
        auto admitted=P::AdmittedBuild(ranger,LC::Receipt{winners});
        assert(admitted&&admitted->aquatic_skills.empty_slots==1&&admitted->aquatic_skills.utilities[0]==77);
        assert(admitted->pets_empty_slots==2&&admitted->pets.terrestrial[0]==7);
        assert(LC::Store(db,address,110,fields,&winners)&&winners.empty());
        assert(LC::Store(db,address,109,fields,&winners)&&winners.empty());
        AlterEgo::Character api;api.profession="Ranger";auto stale=ranger;
        stale.aquatic_skills.heal=8;stale.aquatic_skills.empty_slots=0;
        stale.pets.terrestrial[1]=9;stale.pets_empty_slots=0;api.build_tabs={stale};
        AlterEgo::Live::Configuration::BuildConflicts conflict;
        P::RetainBuildProtection(conflict,api,LC::Read(db,address));
        assert(conflict.BodyMask(2)==((1u<<18)|(1u<<24)));
        LC::Field base{LC::Kind::Item,2,14,0,1,{43}};
        LC::Field unused{LC::Kind::Upgrade2,2,14,43,1,{2}};
        assert(!LC::Store(db,address,111,{unused},&winners));
        assert(LC::Store(db,address,111,{unused,base},&winners)&&winners.size()==2);
        const auto history=LC::Read(db,address);
        const auto socket=std::find_if(history.begin(),history.end(),[](const auto& row){return row.field.kind==LC::Kind::Upgrade2;});
        assert(socket!=history.end()&&socket->Eligible(111,43)&&!socket->Eligible(110,43)&&!socket->Eligible(111,44));
        base.values[0]=44;
        assert(LC::Store(db,address,112,{base},&winners)&&winners.size()==1);
        assert(db.Scalar("SELECT count(*) FROM private_live_configuration_values WHERE kind=21")==0);
        tx.Commit();db.Verify();
    }
    {
        namespace C=AlterEgo::Cache;
        namespace I=AlterEgo::CharacterIdentity;
        namespace S=AlterEgo::Storage;
        namespace LC=C::LiveConfigurationStore;
        namespace P=AlterEgo::Live::Configuration::Persistence;
        const auto path=(temp.dir/"private-empty-stat-v21.db").u8string();
        {
            DB::Connection db(path,DB::Connection::OpenMode::Create);
            DB::Migrate(db,S::Rev1::AccountCacheApplicationId,21,C::UpgradeAccountCacheSchema);
            db.Exec("INSERT INTO cache_character_identity_state VALUES('A',1);"
                "INSERT INTO cache_character_bindings VALUES('A','Hero',1,'2021-02-03T04:05:06Z','Ranger','Human',1);"
                "INSERT INTO private_live_configuration_values VALUES('A','Hero',1,1,7,2,14,0,100,1,42,0,0,0,0,0,0);"
                "INSERT INTO private_live_configuration_values VALUES('A','Hero',1,1,8,2,14,42,100,1,61,0,0,0,0,0,0);"
                "INSERT INTO private_live_configuration_values VALUES('A','Hero',1,1,21,2,14,42,100,1,2,0,0,0,0,0,0);"
                "INSERT INTO private_live_equipment_binding VALUES('A','Hero',7,2,14,100,42,0,1,0,2,'Other');");
        }
        C::AccountCacheConnection db(path,DB::Connection::OpenMode::Existing);
        assert(db.Scalar("PRAGMA user_version")==S::Rev1::AccountCacheSchemaVersion);
        assert(db.Scalar("SELECT count(*) FROM private_live_configuration_values")==3);
        assert(db.Scalar("SELECT count(*) FROM private_live_equipment_binding WHERE owner='Other' AND observed_us=100")==1);
        const auto evidence=I::Normalize({"2021-02-03T04:05:06Z","Ranger","Human"});assert(evidence);
        const I::Address address{"A","Hero",{1,*evidence,1},1};
        DB::Transaction tx(db);
        LC::Field base{LC::Kind::Item,2,14,0,1,{42}},empty{LC::Kind::Stat,2,14,42,0,{}};
        std::vector<LC::Field> winners;
        assert(LC::Valid(empty));
        assert(!LC::Store(db,address,110,{empty},&winners));
        assert(LC::Store(db,address,110,{base,empty},&winners)&&winners.size()==2);
        assert(db.Scalar("SELECT count(*) FROM private_live_configuration_values WHERE kind=8 AND value_count=0 AND value1=0")==1);
        AlterEgo::Character gear;gear.profession="Ranger";gear.active_equipment_tab=2;
        auto observed=P::AdmittedEquipment(gear,LC::Receipt{winners});
        assert(observed&&observed->equipment.size()==1&&observed->equipment[0].stat_explicitly_empty);
        auto positive=empty;positive.count=1;positive.values[0]=61;
        assert(LC::Store(db,address,109,{base,positive},&winners)&&winners.empty());
        assert(LC::Store(db,address,110,{base,positive},&winners)&&winners.empty());
        assert(LC::Store(db,address,111,{base},&winners)&&winners.size()==1);
        observed=P::AdmittedEquipment(gear,LC::Receipt{winners});
        assert(observed&&!observed->equipment[0].stat_explicitly_empty&&!observed->equipment[0].stat_id);
        assert(LC::Store(db,address,112,{base,positive},&winners)&&winners.size()==2);
        observed=P::AdmittedEquipment(gear,LC::Receipt{winners});
        assert(observed&&observed->equipment[0].stat_id==61&&!observed->equipment[0].stat_explicitly_empty);
        assert(LC::Store(db,address,113,{base,empty},&winners)&&winners.size()==2);
        base.values[0]=43;
        assert(LC::Store(db,address,114,{base},&winners)&&winners.size()==1);
        assert(db.Scalar("SELECT count(*) FROM private_live_configuration_values WHERE kind=8")==0);
        tx.Commit();db.Verify();
    }
    {
        namespace C=AlterEgo::Cache;
        namespace I=AlterEgo::CharacterIdentity;
        namespace M=C::LiveMaterialsStore;
        namespace S=AlterEgo::Storage;
        const auto root=(temp.dir/"private-live-materials").u8string();
        const S::Paths paths(root);
        std::filesystem::create_directories(paths.CacheDirectory());
        {
            DB::Connection db(paths.AccountCache().u8string(),DB::Connection::OpenMode::Create);
            DB::Migrate(db,S::Rev1::AccountCacheApplicationId,4,C::UpgradeAccountCacheSchema);
            db.Exec("INSERT INTO cache_character_identity_state VALUES('A',1); INSERT INTO cache_character_bindings VALUES('A','Hero',1,'2021-02-03T04:05:06Z','Warrior','Human',1);"
                "INSERT INTO native_inventory_scopes VALUES('A','Materials','','Ready',100,100);"
                "INSERT INTO native_inventory_slots VALUES('A','Materials','','9',11,2,0,'',-1,-1);"
                "INSERT INTO native_inventory_slots VALUES('A','Materials','','1',12,0,0,'',-1,-1);"
                "INSERT INTO native_inventory_slot_stamps VALUES('A','Materials','',100000001);"
                "INSERT INTO private_live_storage_values VALUES('A','Bank','',0,0,1,0,0,100000002,11,2,0);");
        }
        C::AccountCacheConnection db(paths.AccountCache().u8string(),DB::Connection::OpenMode::Existing);
        assert(db.Scalar("PRAGMA user_version")==S::Rev1::AccountCacheSchemaVersion&&db.Scalar("SELECT count(*) FROM private_live_storage_values")==1);
        const auto evidence=I::Normalize({"2021-02-03T04:05:06Z","Warrior","Human"});assert(evidence);
        const I::Address address{"A","Hero",{1,*evidence,1},1};
        const auto current=[] {return true;};
        assert(M::Capture(root,address,100000001,{{11,0}},current));
        assert(M::Capture(root,address,100000002,{{11,0},{12,0},{13,INT64_C(4294967296)}},current));
        assert(db.Scalar("SELECT quantity FROM private_live_material_values WHERE item_id=13")==INT64_C(4294967296));
        auto projection=AlterEgo::NativeInventory::ReadPrivateProjection(db);
        assert(projection.states.size()==1&&!projection.states[0].liveConflict);
        assert(projection.materialConflicts.size()==1&&projection.materialConflicts.count({"A",11}));
        assert(projection.rows.size()==1&&projection.rows[0].slot.count==2);
        assert(projection.liveItems.size()==4); // retained bank plus three material IDs
        assert(std::any_of(projection.liveItems.begin(),projection.liveItems.end(),[](const auto& r){
            return r.slot.scope=="Materials"&&r.slot.id==11&&r.slot.count==0&&r.observedUs==100000002;
        }));
        assert(!M::Capture(root,address,100000002,{{11,9}},current));
        assert(M::Capture(root,address,100000003,{{11,2},{13,0}},current));
        assert(db.Scalar("SELECT quantity FROM private_live_material_values WHERE item_id=13")==0);
        assert(AlterEgo::NativeInventory::ReadPrivateProjection(db).materialConflicts.empty());
        // Repeated ArenaNet entries are valid distinct reported coordinates.
        db.Exec("INSERT INTO native_inventory_slots VALUES('A','Materials','','10',11,3,0,'',-1,-1);");
        assert(M::Capture(root,address,100000004,{{11,1},{12,1},{13,9}},current));
        assert(db.Scalar("SELECT quantity FROM private_live_material_values WHERE item_id=13")==9);
        projection=AlterEgo::NativeInventory::ReadPrivateProjection(db);
        assert(!projection.states[0].liveConflict&&projection.materialConflicts.size()==1&&projection.materialConflicts.count({"A",12}));
        assert(projection.rows.size()==2);
        assert(std::any_of(projection.liveItems.begin(),projection.liveItems.end(),[](const auto& r){
            return r.slot.scope=="Materials"&&r.slot.id==11&&!r.materialComparable;
        }));
        int fences=0;
        assert(!M::Capture(root,address,100000005,{{12,0}},[&]{return ++fences<3;}));
        assert(db.Scalar("SELECT quantity FROM private_live_material_values WHERE item_id=12")==1);
        db.Exec("UPDATE native_inventory_slot_stamps SET observed_us=100000006");
        assert(AlterEgo::NativeInventory::ReadPrivateProjection(db).materialConflicts.count({"A",12}));
        auto reconcileMaterial=db.Prepare("UPDATE native_inventory_slot_stamps SET observed_us=?");
        reconcileMaterial.Bind(1,100000004+AlterEgo::RefreshEngine::PrecedenceUs);reconcileMaterial.Execute();
        assert(AlterEgo::NativeInventory::ReadPrivateProjection(db).materialConflicts.empty());
        db.Exec("UPDATE native_inventory_slot_stamps SET observed_us=100000006");
        assert(M::Capture(root,address,100000005,{{12,0}},current));
        projection=AlterEgo::NativeInventory::ReadPrivateProjection(db);
        assert(std::any_of(projection.liveItems.begin(),projection.liveItems.end(),[](const auto& row){
            return row.slot.scope=="Materials"&&row.slot.id==12&&row.slot.count==0&&row.observedUs==100000005&&row.apiUs==100000006;
        }));
        assert(!M::Capture(root,address,100000005,{{12,99}},current));
        S::MaintenanceDetail::InvalidateAccountDatabase(paths.AccountCache(),S::CacheOperation::Characters);
        assert(db.Scalar("SELECT count(*) FROM private_live_material_values")==3);
        S::MaintenanceDetail::InvalidateAccountDatabase(paths.AccountCache(),S::CacheOperation::Inventory);
        assert(db.Scalar("SELECT count(*) FROM private_live_material_values")==0);
        db.Verify();
    }
    {
        namespace P=AlterEgo::Cache::PrivateObservations;
        namespace I=AlterEgo::CharacterIdentity;
        using J=P::Json;
        const auto root=(temp.dir/"private-observations").u8string();
        const AlterEgo::Storage::Paths paths(root);
        std::filesystem::create_directories(paths.CacheDirectory());
        AlterEgo::Cache::AccountCacheConnection db(paths.AccountCache().u8string(),DB::Connection::OpenMode::Create);
        db.Exec("INSERT INTO cache_character_identity_state VALUES('A',1); INSERT INTO cache_character_bindings VALUES('A','Hero',1,'2021-02-03T04:05:06Z','Warrior','Human',1)");
        const auto evidence=I::Normalize({"2021-02-03T04:05:06Z","Warrior","Human"});assert(evidence);
        I::Address address{"A","Hero",{1,*evidence,1},1};
        // D10.2: measure actual receipt preparation and durable capture
        // in a separate synthetic cache, without timing-based acceptance.
        {
            namespace LC=AlterEgo::Cache::LiveConfigurationStore;
            namespace C=AlterEgo::Live::Configuration;
            const auto perfRoot=(temp.dir/"d10-2-configuration-performance").u8string();
            const AlterEgo::Storage::Paths perfPaths(perfRoot);
            std::filesystem::create_directories(perfPaths.CacheDirectory());
            {
                AlterEgo::Cache::AccountCacheConnection fixture(perfPaths.AccountCache().u8string(),DB::Connection::OpenMode::Create);
                fixture.Exec("INSERT INTO cache_character_identity_state VALUES('A',1); INSERT INTO cache_character_bindings VALUES('A','Hero',1,'2021-02-03T04:05:06Z','Warrior','Human',1)");
            }
            using Clock=std::chrono::steady_clock;
            const auto us=[](auto begin,auto end){
                return std::chrono::duration<double,std::micro>(end-begin).count();
            };
            const auto median=[](std::vector<double> values){
                std::sort(values.begin(),values.end());return values[values.size()/2];
            };
            AlterEgo::Character retrieved;retrieved.active_equipment_tab=1;
            std::vector<LC::Field> fields{{LC::Kind::EquipmentSelection,0,0,0,1,{1}}};
            for(int tab=1;tab<=static_cast<int>(GWL_MAX_TEMPLATES);++tab){
                for(uint32_t slot=1;slot<=GWL_EQUIP_RELIC;++slot){
                    const int pos=static_cast<int>(slot);
                    AlterEgo::EquipmentItem row;row.tab=tab;row.slot=C::EquipmentSlot(slot);row.id=51;row.stat_id=61;
                    if(LC::SkinPosition(pos))row.skin=9002;
                    if(LC::DyePosition(pos))row.dyes={42,43,44,45};
                    if(tab<=2){
                        fields.push_back({LC::Kind::Item,tab,pos,0,1,{51}});
                        fields.push_back({LC::Kind::Stat,tab,pos,51,1,{61}});
                        if(row.skin)fields.push_back({LC::Kind::Skin,tab,pos,51,1,{9002}});
                        for(size_t i=0;i<row.dyes.size();++i)
                            fields.push_back({LC::DyeAt(i),tab,pos,51,3,{9002,2,static_cast<uint32_t>(row.dyes[i])}});
                    }
                    retrieved.equipment.push_back(std::move(row));
                }
            }
            std::vector<double> capture,prepare,merge,combined;
            for(int trial=1;trial<=32;++trial){
                std::vector<LC::Retained> history;
                auto began=Clock::now();
                const auto receipt=LC::CaptureFields(perfRoot,address,trial,fields,[]{return true;},&history);
                const auto captured=Clock::now();
                assert(receipt.Complete(fields.size())&&history.size()==fields.size());
                const auto body=C::Persistence::AdmittedEquipment(retrieved,receipt);assert(body);
                C::EquipmentObservation raw;
                C::EquipmentConflicts oldPlacement,newPlacement;
                const auto one=Clock::now();
                C::Persistence::ReconcileEquipmentReceipt(oldPlacement,retrieved,raw,receipt,1,true,&*body);
                const auto two=Clock::now();
                const auto delta=C::Persistence::PrepareEquipmentReceipt(retrieved,raw,receipt,1,true,&*body);
                const auto three=Clock::now();
                newPlacement.Reconcile(1,delta.body,delta.equipmentTab);
                const auto four=Clock::now();
                assert(oldPlacement.BodyMask(1)==newPlacement.BodyMask(1));
                capture.push_back(us(began,captured));combined.push_back(us(one,two));
                prepare.push_back(us(two,three));merge.push_back(us(three,four));
            }
            std::printf("d10_2_configuration: rows=%zu fields=%zu samples=%zu capture_history_median_us=%.3f old_locked_work_median_us=%.3f prepare_median_us=%.3f merge_median_us=%.3f\n",
                retrieved.equipment.size(),fields.size(),capture.size(),median(capture),median(combined),median(prepare),median(merge));
        }
        // Retained Live observations use the existing owner, exact binding,
        // independently timestamped typed fields and no API clock writes.
        namespace LC=AlterEgo::Cache::LiveConfigurationStore;
        const LC::Field selection{LC::Kind::BuildSelection,0,0,0,1,{2}},
            spec{LC::Kind::Specialization,2,0,0,4,{7,11,22,33}},
            heal{LC::Kind::Heal,2,0,0,1,{42}},
            item{LC::Kind::Item,1,GWL_EQUIP_HELM,0,1,{51}},
            stat{LC::Kind::Stat,1,GWL_EQUIP_HELM,51,1,{61}};
        const auto writeLive=[&](const I::Address& who,int64_t stamp,const std::vector<LC::Field>& fields){
            DB::Transaction tx(db);const bool ok=LC::Store(db,who,stamp,fields);
            if(ok)tx.Commit();
            return ok;
        };
        auto boundItem=item;
        AlterEgo::ItemBinding::Facts boundFacts;boundFacts.accountBound=false;boundFacts.characterBound=true;boundFacts.owner="Other";
        boundFacts.acquirePolicy=0;boundFacts.usePolicy=2;boundItem.binding=boundFacts;
        assert(writeLive(address,100,{selection,spec,heal,boundItem,stat}));
        assert(LC::Read(db,address).size()==5);
        auto nextHeal=heal;nextHeal.values[0]=43;
        assert(writeLive(address,110,{nextHeal}));
        assert(writeLive(address,109,{heal}));
        assert(writeLive(address,110,{heal}));
        const auto readLive=LC::Read(db,address);
        assert(readLive.size()==5&&readLive[2].field.kind==LC::Kind::Heal&&
               readLive[2].field.values[0]==43&&readLive[2].observedUs==110&&readLive[2].apiUs==0);
        assert(readLive[4].field.dependency==51&&readLive[4].observedUs==100);
        assert(readLive[3].field.binding==boundItem.binding&&readLive[3].Eligible(100));
        assert(readLive[2].Eligible(110)&&!readLive[2].Eligible(0)&&!readLive[2].Eligible(111));
        assert(readLive[4].Eligible(100,51)&&!readLive[4].Eligible(100,52));
        auto staleAddress=address;staleAddress.binding.revision=2;
        assert(!writeLive(staleAddress,120,{heal})&&LC::Read(db,staleAddress).empty());
        auto malformed=stat;malformed.dependency=0;
        assert(!writeLive(address,120,{heal,malformed}));
        assert(!writeLive(address,120,{stat})); // no same-receipt base
        assert(!writeLive(address,120,{item,LC::Field{LC::Kind::Stat,1,GWL_EQUIP_HELM,52,1,{61}}}));
        assert(!writeLive(address,120,{heal,heal}));
        assert(!writeLive(address,0,{heal}));
        assert(LC::Read(db,address)[2].observedUs==110);
        assert(db.Scalar("SELECT count(*) FROM character_snapshot")==0);
        assert(db.Scalar("SELECT count(*) FROM private_observation_snapshots")==0);
        assert(P::CaptureBuildTabs(root,address,J::array(),125));
        assert(writeLive(address,124,{heal}));
        assert(LC::Read(db,address)[2].observedUs==124&&LC::Read(db,address)[2].apiUs==125);
        assert(LC::Read(db,address)[2].Eligible(124)&&!LC::Read(db,address)[2].Eligible(110));
        assert(writeLive(address,126,{heal}));
        assert(LC::Read(db,address)[2].observedUs==126);
        // An omitted dependency is historical, not associated with a
        // replacement item by slot alone. A late prior-item receipt cannot
        // move the newer base item backwards.
        auto newItem=item;newItem.values[0]=52;
        assert(writeLive(address,127,{newItem}));
        assert(writeLive(address,126,{item}));
        const auto changed=LC::Read(db,address);
        assert(changed[3].field.values[0]==52&&changed[4].field.dependency==51);
        assert(!changed[3].field.binding&&db.Scalar("SELECT count(*) FROM private_live_equipment_binding")==0);
        // Exercise maximum admitted template ID and failed transactions.
        auto last=selection;last.values[0]=GWL_MAX_TEMPLATES;
        assert(writeLive(address,128,{last}));
        {DB::Transaction tx(db);assert(LC::Store(db,address,129,{selection}));}
        assert(LC::Read(db,address).front().field.values[0]==GWL_MAX_TEMPLATES);
        // Owner adapter rechecks the context after staging and before commit.
        int fences=0;
        assert(!LC::Capture(root,address,130,{selection},[&]{return ++fences<3;}));
        assert(LC::Read(db,address).front().observedUs==128);
        assert(LC::Capture(root,address,131,{selection},[]{return true;}));
        assert(LC::Read(db,address).front().observedUs==131);
        assert(!LC::Capture(root,address,130,{selection},[]{return true;}));
        // Mixed-source receipt accepts independently newer fields without
        // reviving an older active marker or dependent prior-item fact.
        const auto mixed=LC::CaptureFields(root,address,130,{selection,heal},[]{return true;});
        assert(mixed.fields.size()==1&&!mixed.Selection(LC::Kind::BuildSelection)&&mixed.Find(LC::Kind::Heal,2));
        assert(!mixed.Complete(2));
        const auto rejectedBase=LC::CaptureFields(root,address,126,{stat,item},[]{return true;});
        assert(rejectedBase.fields.empty());
        assert(LC::Read(db,address)[4].observedUs==100);
        const auto reordered=LC::CaptureFields(root,address,132,{stat,item},[]{return true;});
        assert(reordered.Complete(2)&&reordered.Find(LC::Kind::Stat,1,GWL_EQUIP_HELM));
        // Explicit empty observations retain the existing timestamp and base-item fences.
        const LC::Field emptyItem{LC::Kind::Item,1,GWL_EQUIP_HELM,0,0,{}};
        const LC::Field emptyInfusions{LC::Kind::Infusions,1,GWL_EQUIP_HELM,51,0,{}};
        assert(LC::Valid(emptyItem)&&LC::Valid(emptyInfusions));
        assert(LC::CaptureFields(root,address,133,{item,emptyInfusions},[]{return true;}).Complete(2));
        assert(LC::CaptureFields(root,address,134,{emptyItem},[]{return true;}).Complete(1));
        assert(LC::CaptureFields(root,address,133,{item,emptyInfusions},[]{return true;}).fields.empty());
        for(const auto& v:LC::Read(db,address))if(v.field.kind==LC::Kind::Item)assert(v.field.count==0&&v.observedUs==134);
        auto invalidEmpty=emptyInfusions;invalidEmpty.dependency=0;assert(!LC::Valid(invalidEmpty));
        // D10.5.3: replay a persisted removal, stale positive and re-equip
        // through the actual database owner. History supplies protection,
        // never an occupied/empty display or current dependent values.
        {
            namespace C=AlterEgo::Live::Configuration;
            DB::Transaction tx(db);
            AlterEgo::Character api;api.profession="Necromancer";api.active_equipment_tab=1;
            AlterEgo::EquipmentItem old;old.tab=1;old.slot="Helm";old.id=51;old.stat_id=61;
            api.equipment.push_back(old);
            C::EquipmentConflicts recovered;
            C::Persistence::RetainEquipmentBaseProtection(recovered,api,LC::Read(db,address));
            assert(recovered.BodyMask(1)[GWL_EQUIP_HELM]==3u);
            std::vector<LC::Field> winners;
            assert(LC::Store(db,address,133,{item,stat},&winners)&&winners.empty());
            assert(LC::Store(db,address,135,{item},&winners)&&winners.size()==1);
            const LC::Receipt current{winners};
            auto body=C::Persistence::AdmittedEquipment(api,current);
            assert(body&&body->equipment.size()==1&&body->equipment.front().id==51);
            assert(!body->equipment.front().stat_id&&!body->equipment.front().infusions_observed);
            C::Persistence::ReconcileEquipmentReceipt(recovered,api,{},current,1,true,&*body);
            assert(!recovered.BodyProtected(1));
            C::EquipmentConflicts reloaded;
            C::Persistence::RetainEquipmentBaseProtection(reloaded,api,LC::Read(db,address));
            assert(!reloaded.BodyProtected(1));
            auto staleEmpty=api;staleEmpty.equipment.front().id=0;
            staleEmpty.equipment.front().explicitly_empty=true;
            C::Persistence::RetainEquipmentBaseProtection(reloaded,staleEmpty,LC::Read(db,address));
            assert(reloaded.BodyMask(1)[GWL_EQUIP_HELM]==3u);
            assert(P::StoreEquipment(db,address,true,136+AlterEgo::RefreshEngine::PrecedenceUs,P::ProjectEquipment(J::array(),true)));
            C::EquipmentConflicts apiWon;
            C::Persistence::RetainEquipmentBaseProtection(apiWon,staleEmpty,LC::Read(db,address));
            assert(!apiWon.BodyProtected(1));
            // Roll back so existing independent historical assertions retain
            // their original fixture state.
        }
        // Partial positive receipt uses the same transaction and base/API
        // arbitration, while the durable complete (empty) collection remains historical.
        const LC::Field partialInfusions{LC::Kind::Infusions,1,GWL_EQUIP_HELM,51,1,{42},true};
        assert(LC::Valid(partialInfusions));
        auto invalidPartial=partialInfusions;invalidPartial.count=0;invalidPartial.values={};assert(!LC::Valid(invalidPartial));
        int partialFences=0;
        assert(LC::CaptureFields(root,address,135,{item,partialInfusions},[&]{return ++partialFences<3;}).fields.empty());
        assert(LC::Read(db,address).size()==6);
        {
            DB::Transaction tx(db);std::vector<LC::Field> winners;
            assert(LC::Store(db,address,135,{partialInfusions,item},&winners));
            const LC::Receipt receipt{winners};
            assert(receipt.Complete(2)&&receipt.Find(LC::Kind::Infusions,1,GWL_EQUIP_HELM)->partial);
            for(const auto& v:LC::Read(db,address))if(v.field.kind==LC::Kind::Infusions)
                assert(!v.field.partial&&v.field.count==0&&v.observedUs==133);
            assert(LC::Store(db,address,135,{item,partialInfusions},&winners)&&winners.empty());
            // Roll back this isolated test state to preserve subsequent
            // historical-cache maintenance assertions.
        }
        // Skin uses the existing exact-base and API watermark transaction.
        {
            DB::Transaction tx(db);
            const LC::Field skin{LC::Kind::Skin,1,GWL_EQUIP_HELM,51,1,{9001}};
            std::vector<LC::Field> winners;
            assert(LC::Valid(skin)&&!LC::Store(db,address,136,{skin},&winners));
            auto invalid=skin;invalid.position=GWL_EQUIP_RING_1;
            assert(!LC::Valid(invalid));
            invalid=skin;invalid.count=0;invalid.values={};assert(!LC::Valid(invalid));
            assert(LC::Store(db,address,136,{skin,item},&winners)&&winners.size()==2);
            assert(LC::Receipt{winners}.Find(LC::Kind::Skin,1,GWL_EQUIP_HELM));
            bool found=false;
            for(const auto& v:LC::Read(db,address))if(v.field.kind==LC::Kind::Skin){
                found=true;assert(v.field.values[0]==9001&&v.Eligible(136,51)&&!v.Eligible(136,52));
            }
            assert(found);
            auto changed=skin;changed.values[0]=9002;
            assert(LC::Store(db,address,136,{item,changed},&winners)&&winners.empty());
            assert(P::StoreEquipment(db,address,true,137,P::ProjectEquipment(J::array(),true)));
            assert(LC::Store(db,address,137,{item,changed},&winners)&&winners.size()==2);
            assert(LC::Store(db,address,138,{item,changed},&winners)&&winners.size()==2);
            const LC::Field dye{LC::Kind::Dye1,1,GWL_EQUIP_HELM,51,3,{9002,2,42}},
                absent{LC::Kind::Dye2,1,GWL_EQUIP_HELM,51,2,{9002,1}},
                remover{LC::Kind::Dye4,1,GWL_EQUIP_HELM,51,3,{9002,2,1}};
            assert(!LC::Store(db,address,139,{dye,item},&winners));
            assert(!LC::Store(db,address,139,{dye,item,skin},&winners));
            assert(LC::Store(db,address,139,{dye,absent,remover,changed,item},&winners)&&winners.size()==5);
            assert(LC::Store(db,address,138,{dye,item,changed},&winners)&&winners.empty());
            bool dyeFound=false;
            for(const auto& v:LC::Read(db,address))if(v.field.kind==LC::Kind::Dye1){
                dyeFound=true;assert(v.Eligible(139,51,9002)&&!v.Eligible(139,51,9001)&&!v.Eligible(139,51));
            }
            assert(dyeFound);
            // D9.1: reconstruct protective exclusions from the actual
            // durable rows after an unknown read, without a fresh dye receipt.
            namespace C=AlterEgo::Live::Configuration;
            AlterEgo::Character retrieved;retrieved.active_equipment_tab=1;
            AlterEgo::EquipmentItem gear;gear.id=51;gear.tab=1;gear.slot="Helm";gear.skin=0;gear.dyes={0,0,30,40};
            retrieved.equipment.push_back(gear);
            const auto effective=[](const AlterEgo::EquipmentItem& row){
                return C::EffectiveRetrievedSkin(row,[](uint32_t id){
                    AlterEgo::ItemInfo info;info.id=id;info.default_skin=9002;info.verified_at=1;
                    return std::optional<AlterEgo::ItemInfo>(info);
                });
            };
            assert(LC::Store(db,address,140,{item,changed},&winners)&&winners.size()==2);
            const LC::Receipt unknownReceipt{winners};
            const auto body=C::Persistence::AdmittedEquipment(retrieved,unknownReceipt);
            assert(body&&body->equipment.front().dyes.empty());
            // The worker prepares the receipt delta independently of its
            // retained owner. Unknown dyes must not settle old protection,
            // but an admitted replacement must retire old dependencies.
            C::EquipmentObservation raw;
            raw.body.slots[GWL_EQUIP_HELM].Compare(6,false);
            C::EquipmentConflicts initial;
            initial.bodies[1].slots[GWL_EQUIP_HELM].Compare(6,true);
            auto prepared=C::Persistence::PrepareEquipmentReceipt(retrieved,raw,unknownReceipt,1,true,&*body,effective);
            auto split=initial;split.Reconcile(1,prepared.body,prepared.equipmentTab);
            auto combined=initial;
            C::Persistence::ReconcileEquipmentReceipt(combined,retrieved,raw,unknownReceipt,1,true,&*body,effective);
            assert(split.BodyMask(1)==combined.BodyMask(1));
            assert(split.BodyMask(1)[GWL_EQUIP_HELM]&(1u<<6));
            const LC::Receipt replacement{{emptyItem}};
            prepared=C::Persistence::PrepareEquipmentReceipt(retrieved,raw,replacement,1,true,nullptr,effective);
            split.Reconcile(1,prepared.body,prepared.equipmentTab);
            assert(!(split.BodyMask(1)[GWL_EQUIP_HELM]&(1u<<6)));
            assert(split.BodyMask(1)[GWL_EQUIP_HELM]&(1u<<1));
            C::EquipmentConflicts restored;
            C::Persistence::RetainDyeProtection(restored,retrieved,LC::Read(db,address),effective);
            assert(restored.BodyMask(1)[GWL_EQUIP_HELM]==((1u<<6)|(1u<<9)));
            assert(!C::ProjectRetrievedWardrobe(retrieved,1,&*body,restored.BodyMask(1),effective));
            assert(!C::ProjectRetrievedWardrobe(retrieved,1,nullptr,restored.BodyMask(1),effective));
            assert(LC::Store(db,address,139,{item,changed,dye},&winners)&&winners.empty());
            assert(P::StoreEquipment(db,address,true,141+AlterEgo::RefreshEngine::PrecedenceUs,P::ProjectEquipment(J::array(),true)));
            C::EquipmentConflicts authoritative;
            C::Persistence::RetainDyeProtection(authoritative,retrieved,LC::Read(db,address),effective);
            assert(!authoritative.BodyProtected(1));
            assert(C::ProjectRetrievedWardrobe(retrieved,1,nullptr,authoritative.BodyMask(1),effective));
            assert(LC::Store(db,address,142,{item,skin},&winners)&&winners.size()==2);
            assert(db.Scalar("SELECT count(*) FROM private_live_configuration_values WHERE kind BETWEEN 12 AND 15")==0);
            assert(LC::Store(db,address,143,{item,changed,dye},&winners)&&winners.size()==3);
            assert(LC::Store(db,address,144,{emptyItem},&winners)&&winners.size()==1);
            assert(db.Scalar("SELECT count(*) FROM private_live_configuration_values WHERE kind BETWEEN 12 AND 15")==0);
            // Rolled back to preserve subsequent historical fixture counts.
        }
        // API body and selection watermarks do not veto current Live fields,
        // including equality. Roll back the fixture afterward.
        {
            DB::Transaction tx(db);
            assert(P::StoreEquipment(db,address,true,138,P::ProjectEquipment(J::array(),true)));
            assert(P::Store(db,"A","Hero",1,1,"character-summary",140,
                {{"active_equipment_tab",{P::Scalar(J(1),"number")}}}));
            const LC::Field gearSelection{LC::Kind::EquipmentSelection,0,0,0,1,{1}},
                inactiveItem{LC::Kind::Item,2,GWL_EQUIP_HELM,0,1,{51}},
                inactivePartial{LC::Kind::Infusions,2,GWL_EQUIP_HELM,51,1,{42},true},
                inactiveEmpty{LC::Kind::Upgrades,2,GWL_EQUIP_HELM,51,0,{}};
            std::vector<LC::Field> winners;
            assert(LC::Store(db,address,139,{gearSelection,inactiveItem,inactivePartial,inactiveEmpty},&winners));
            LC::Receipt receipt{winners};
            assert(receipt.fields.size()==4&&receipt.Selection(LC::Kind::EquipmentSelection)==1&&
                receipt.Find(LC::Kind::Item,2,GWL_EQUIP_HELM)&&receipt.Find(LC::Kind::Infusions,2,GWL_EQUIP_HELM)->partial);
            assert(LC::Store(db,address,140,{gearSelection,inactiveItem,inactivePartial,inactiveEmpty},&winners));
            assert(winners.size()==4&&LC::Receipt{winners}.Selection(LC::Kind::EquipmentSelection)==1);
            assert(P::StoreEquipment(db,address,true,141,P::ProjectEquipment(J::array(),true)));
            assert(LC::Store(db,address,141,{gearSelection,inactiveItem,inactivePartial,inactiveEmpty},&winners)&&winners.size()==4);
            assert(LC::Store(db,address,142,{gearSelection,item,partialInfusions},&winners));
            assert(winners.size()==3&&LC::Receipt{winners}.Selection(LC::Kind::EquipmentSelection)==1);
        }
        // Sparse specialization persistence retains each known trait's
        // original age. A new identity cannot inherit old dependent traits.
        {
            namespace C=AlterEgo::Live::Configuration;
            DB::Transaction tx(db);
            std::vector<LC::Field> winners;
            auto sparse=spec;sparse.values={7,0,24,0};
            assert(LC::Store(db,address,150,{sparse},&winners)&&winners.size()==1);
            assert(winners[0].values==sparse.values); // no historical value in current receipt
            auto read=LC::Read(db,address);
            auto saved=std::find_if(read.begin(),read.end(),[](const auto& v){return v.field.kind==LC::Kind::Specialization;});
            assert(saved!=read.end()&&saved->field.values[1]==11&&saved->field.values[2]==24&&saved->field.values[3]==33);
            assert(saved->traitUs[0]==100&&saved->traitUs[1]==150&&saved->traitUs[2]==100&&!saved->Eligible(150));
            AlterEgo::Character api;api.profession="Warrior";api.active_build_tab=2;
            auto& build=api.build_tabs.emplace_back();build.tab=2;build.profession=api.profession;
            build.specializations[0].spec_id=7;build.specializations[0].traits[0]=99;
            build.specializations[0].traits[1]=22;build.specializations[0].traits[2]=99;
            C::BuildConflicts history;
            C::Persistence::RetainBuildProtection(history,api,read);
            assert(history.BodyMask(2)==((1u<<2)|(1u<<3)|(1u<<4)));
            auto separated=read;
            for(auto& r:separated)r.apiUs=100+AlterEgo::RefreshEngine::PrecedenceUs;
            C::BuildConflicts splitAges;
            C::Persistence::RetainBuildProtection(splitAges,api,separated);
            assert(splitAges.BodyMask(2)==(1u<<3)); // only the middle tier remains preferred
            sparse.values={8,0,25,0};
            assert(LC::Store(db,address,151,{sparse},&winners)&&winners.size()==1);
            read=LC::Read(db,address);
            saved=std::find_if(read.begin(),read.end(),[](const auto& v){return v.field.kind==LC::Kind::Specialization;});
            assert(saved!=read.end()&&saved->field.values==sparse.values&&saved->traitUs[0]==0&&saved->traitUs[1]==151&&saved->traitUs[2]==0);
            C::BuildConflicts changed;
            C::Persistence::RetainBuildProtection(changed,api,read);
            assert(changed.BodyMask(2)==(1u<<1));
            assert(LC::Store(db,address,150,{spec},&winners)&&winners.empty());
            // A qualified independent specialization identity fits the
            // existing receipt even without positive traits. Omitted
            // traits retain historical protection but never become fresh
            // selected traits or explicit empty states in that receipt.
            AlterEgo::BuildTemplate zero;
            zero.tab=2;zero.profession=api.profession;zero.is_active=true;
            zero.specializations[0].spec_id=8;
            auto zeroFields=C::Persistence::BuildFields(2,&zero,false);
            assert(zeroFields.size()==1&&LC::Valid(zeroFields.front()));
            assert(LC::Store(db,address,152,zeroFields,&winners)&&winners.size()==1);
            const auto zeroBody=C::Persistence::AdmittedBuild(zero,LC::Receipt{winners});
            assert(zeroBody&&zeroBody->specializations[0].spec_id==8);
            assert(!zeroBody->specializations[0].explicitly_empty&&!zeroBody->specializations[0].empty_traits);
            for(auto trait:zeroBody->specializations[0].traits)assert(!trait);
            read=LC::Read(db,address);
            saved=std::find_if(read.begin(),read.end(),[](const auto& v){return v.field.kind==LC::Kind::Specialization;});
            assert(saved!=read.end()&&saved->field.values[2]==25&&saved->traitUs[1]==151&&!saved->Eligible(152));
            // A known zero replaces the positive tier rather than extending
            // its lifetime. Same-coordinate omission still keeps the original
            // timestamp for protection, never current display.
            auto cleared=zeroFields.front();cleared.empty_traits=2;
            assert(LC::Store(db,address,153,{cleared},&winners)&&winners.size()==1);
            auto body=C::Persistence::AdmittedBuild(zero,LC::Receipt{winners});
            assert(body&&body->specializations[0].empty_traits==2&&!body->specializations[0].traits[1]);
            read=LC::Read(db,address);
            saved=std::find_if(read.begin(),read.end(),[](const auto& v){return v.field.kind==LC::Kind::Specialization;});
            assert(saved!=read.end()&&!saved->field.values[2]&&saved->field.empty_traits==2&&saved->traitUs[1]==153);
            build.specializations[0].spec_id=8;build.specializations[0].traits[1]=25;
            C::BuildConflicts emptyProtection;
            C::Persistence::RetainBuildProtection(emptyProtection,api,read);
            assert(emptyProtection.BodyMask(2)==(1u<<3));
            assert(LC::Store(db,address,154,zeroFields,&winners)&&winners.size()==1);
            read=LC::Read(db,address);
            saved=std::find_if(read.begin(),read.end(),[](const auto& v){return v.field.kind==LC::Kind::Specialization;});
            assert(saved!=read.end()&&saved->field.empty_traits==2&&saved->traitUs[1]==153);
            assert(LC::Store(db,address,155,{sparse},&winners)&&winners.size()==1);
            read=LC::Read(db,address);
            saved=std::find_if(read.begin(),read.end(),[](const auto& v){return v.field.kind==LC::Kind::Specialization;});
            assert(saved!=read.end()&&saved->field.values[2]==25&&!saved->field.empty_traits&&saved->traitUs[1]==155);
            const LC::Field emptyLine{LC::Kind::Specialization,2,0,0,0,{}},emptyHeal{LC::Kind::Heal,2,0,0,0,{}};
            assert(LC::Store(db,address,156,{emptyLine,emptyHeal},&winners)&&winners.size()==2);
            body=C::Persistence::AdmittedBuild(zero,LC::Receipt{winners});
            assert(body&&body->specializations[0].explicitly_empty&&body->terrestrial_skills.empty_slots==1);
            read=LC::Read(db,address);
            saved=std::find_if(read.begin(),read.end(),[](const auto& v){return v.field.kind==LC::Kind::Specialization;});
            assert(saved!=read.end()&&saved->field.count==0&&!saved->field.values[0]&&!saved->traitUs[1]);
            C::BuildConflicts lineProtection;
            C::Persistence::RetainBuildProtection(lineProtection,api,read);
            assert(lineProtection.BodyMask(2)&(1u<<1));
            assert(LC::Store(db,address,157,{sparse,heal},&winners)&&winners.size()==2);
            assert(P::StoreStructured(db,address,"build_tabs","character-buildtabs",157+AlterEgo::RefreshEngine::PrecedenceUs,P::ProjectBuildTabs(J::array())));
            C::BuildConflicts retired;
            C::Persistence::RetainBuildProtection(retired,api,LC::Read(db,address));
            assert(!retired.BodyMask(2));
        }
        // A later anonymous observation must not destroy the historical
        // parent or refresh its timestamp. Both coordinate streams share
        // the exact receipt/admission and API watermark fences.
        {
            namespace C=AlterEgo::Live::Configuration;
            DB::Transaction tx(db);
            std::vector<LC::Field> winners;
            LC::Field parent{LC::Kind::Specialization,2,0,0,4,{8,12,23,34}};
            LC::Field anonymous{LC::Kind::Specialization,2,0,0,4,{}};
            anonymous.empty_traits=5;
            anonymous.values[2]=23; // known anonymous positive master trait
            assert(LC::Store(db,address,160,{parent},&winners)&&winners.size()==1);
            assert(LC::Store(db,address,161,{anonymous},&winners)&&winners.size()==1);
            AlterEgo::BuildTemplate observation;observation.tab=2;observation.profession="Warrior";
            auto admitted=C::Persistence::AdmittedBuild(observation,LC::Receipt{winners});
            assert(admitted&&!admitted->specializations[0].spec_id&&!admitted->specializations[0].explicitly_empty&&admitted->specializations[0].empty_traits==5&&admitted->specializations[0].traits[1]==23);
            auto read=LC::Read(db,address);
            auto retained=[&](bool anon){return std::find_if(read.begin(),read.end(),[&](const auto& row){
                return row.field.kind==LC::Kind::Specialization&&row.field.tab==2&&row.field.position==0&&
                    LC::AnonymousSpecialization(row.field)==anon;
            });};
            assert(retained(false)!=read.end()&&retained(false)->field.values[0]==8&&retained(false)->observedUs==160);
            assert(retained(true)!=read.end()&&retained(true)->observedUs==161&&retained(true)->traitUs[0]==161);
            AlterEgo::Character api;api.profession="Warrior";api.active_build_tab=2;
            auto& old=api.build_tabs.emplace_back();old.tab=2;old.profession=api.profession;
            old.specializations[0].spec_id=7;old.specializations[0].traits[0]=12;
            C::BuildConflicts protection;C::Persistence::RetainBuildProtection(protection,api,read);
            assert(protection.BodyMask(2)&(1u<<1));
            assert(LC::Store(db,address,160,{parent},&winners)&&winners.empty());
            assert(LC::Store(db,address,161,{parent},&winners)&&winners.empty());
            parent.values={8,14,24,0};
            assert(LC::Store(db,address,162,{parent},&winners)&&winners.size()==1);
            read=LC::Read(db,address);
            assert(retained(false)->field.values[1]==14&&retained(false)->observedUs==162);
            assert(retained(true)!=read.end()&&retained(true)->field.empty_traits==4&&!retained(true)->field.values[2]&&retained(true)->traitUs[2]==161);
            parent.values={7,0,0,0};
            assert(LC::Store(db,address,163,{parent},&winners)&&winners.size()==1);
            read=LC::Read(db,address);assert(retained(true)==read.end()&&retained(false)->field.values[0]==7);
            LC::Field removed{LC::Kind::Specialization,2,0,0,0,{}};
            assert(LC::Store(db,address,164,{removed},&winners)&&winners.size()==1);
            assert(LC::Store(db,address,165,{anonymous},&winners)&&winners.size()==1);
            read=LC::Read(db,address);
            assert(retained(false)->field.count==0&&retained(false)->observedUs==164&&retained(true)->observedUs==165);
            C::BuildConflicts emptyProtection;C::Persistence::RetainBuildProtection(emptyProtection,api,read);
            assert(emptyProtection.BodyMask(2)&(1u<<1));
            assert(P::StoreStructured(db,address,"build_tabs","character-buildtabs",166+AlterEgo::RefreshEngine::PrecedenceUs,P::ProjectBuildTabs(J::array())));
            C::BuildConflicts replaced;C::Persistence::RetainBuildProtection(replaced,api,LC::Read(db,address));
            assert(!replaced.BodyMask(2));
        }
        // Isolate inactive-build receipts from the earlier equipment fixture:
        // selection and bodies arbitrate independently of API chronology,
        // and an aborted transaction cannot expose any staged winners.
        const LC::Field inactiveHeal{LC::Kind::Heal,1,0,0,1,{44}},
            inactiveSpec{LC::Kind::Specialization,3,0,0,4,{8,12,23,34}};
        const auto priorCount=LC::Read(db,address).size();
        int buildFences=0;
        assert(LC::CaptureFields(root,address,136,{selection,inactiveHeal,inactiveSpec},
            [&]{return ++buildFences<3;}).fields.empty());
        assert(LC::Read(db,address).size()==priorCount);
        {
            DB::Transaction tx(db);
            assert(P::StoreStructured(db,address,"build_tabs","character-buildtabs",138,P::ProjectBuildTabs(J::array())));
            assert(P::Store(db,"A","Hero",1,1,"character-summary",140,
                {{"active_build_tab",{P::Scalar(J(2),"number")}}}));
            std::vector<LC::Field> winners;
            assert(LC::Store(db,address,139,{selection,spec,heal,inactiveHeal,inactiveSpec},&winners));
            LC::Receipt receipt{winners};
            assert(receipt.fields.size()==5&&receipt.Selection(LC::Kind::BuildSelection)==2&&
                receipt.Find(LC::Kind::Heal,1)&&receipt.Find(LC::Kind::Specialization,3,0));
            assert(LC::Store(db,address,140,{selection,spec,heal,inactiveHeal,inactiveSpec},&winners));
            assert(winners.size()==5&&LC::Receipt{winners}.Selection(LC::Kind::BuildSelection)==2);
            assert(LC::Store(db,address,139,{inactiveHeal,inactiveSpec},&winners)&&winners.empty());
            assert(P::StoreStructured(db,address,"build_tabs","character-buildtabs",141,P::ProjectBuildTabs(J::array())));
            assert(LC::Store(db,address,141,{selection,inactiveHeal,inactiveSpec},&winners)&&winners.size()==3&&LC::Receipt{winners}.Selection(LC::Kind::BuildSelection)==2);
            assert(LC::Store(db,address,142,{selection,inactiveHeal,inactiveSpec},&winners));
            assert(winners.size()==3&&LC::Receipt{winners}.Selection(LC::Kind::BuildSelection)==2);
            for(const auto& retained:LC::Read(db,address))if(retained.field.tab==3)
                assert(!retained.Eligible(0)&&!retained.Eligible(141)&&retained.Eligible(142));
        }
        assert(LC::Read(db,address).size()==priorCount);
        db.Exec("DELETE FROM private_observation_snapshots WHERE field='build_tabs'");
        J raw={{"name","Hero"},{"created",evidence->created},{"profession","Warrior"},{"race","Human"},
            {"title",0},{"guild",nullptr},{"flags",J::array()},{"recipes",{11,22}},{"backstory",{"2-1"}},
            {"training",J::array({{{"id",2},{"spent",0},{"done",false}}})},{"wvw_abilities",J::array({{{"id",3},{"rank",0}}})},
            {"equipment_pvp",{{"amulet",nullptr},{"sigils",J::array({1,nullptr})}}},
            {"crafting",J::array({{{"discipline","Chef"},{"rating",0},{"active",false}}})},{"heropoints",{"0-29"}}};
        auto store=[&](const J& j,int64_t stamp,bool combined){DB::Transaction tx(db);
            const auto ok=P::Store(db,"A","Hero",1,1,combined?"character-summary":"character-core",stamp,P::Character(address,j,combined));assert(ok);tx.Commit();};
        store(raw,100,true);
        // All approved simple collections use the same account-qualified writer.
        auto capture=[&](const std::string& account,const std::string& field,const J& values,int64_t stamp){
            return P::CaptureAccountCollection(root,account,field,values,stamp);
        };
        assert(!P::ReadAccountCollection(db,"A","account_recipes"));
        for(const auto& policy:P::AccountCollections){
            const J values=policy.text?J::array({"Z-2","a-1"}):J::array({22,11});
            assert(capture("A",policy.field,values,200));
            const auto result=P::ReadAccountCollection(db,"A",policy.field);
            assert(result&&result->observedUs==200&&result->members.size()==2);
            if(policy.text)assert(result->members[0].text=="Z-2"&&result->members[1].text=="a-1");
            else assert(result->members[0].number==22&&result->members[1].number==11);
        }
        assert(db.Scalar("SELECT count(*) FROM private_observation_values WHERE character='Hero' AND field='recipes'")==2);
        assert(capture("B","account_recipes",J::array({44}),201));
        assert(capture("A","account_recipes",J::array({33}),202));
        assert(capture("A","account_recipes",J::array({99}),201));
        assert(capture("A","account_recipes",J::array({99}),202));
        assert(P::ReadAccountCollection(db,"A","account_recipes")->members[0].number==33);
        assert(P::ReadAccountCollection(db,"B","account_recipes")->members[0].number==44);
        for(const auto& bad:std::vector<J>{J(nullptr),J::object(),J::array({0}),J::array({-1}),
             J::array({4294967296ULL}),J::array({1.5}),J::array({true}),J::array({"1"}),J::array({11,11})})
            assert(!capture("A","account_recipes",bad,203));
        for(const auto& bad:std::vector<J>{J::array({1}),J::array({""}),J::array({"x","x"}),
             J::array({std::string(129,'a')}),J::array({std::string("a\0b",3)})})
            assert(!capture("A","homestead_glyphs",bad,203));
        J oversized=J::array();
        for(size_t i=0;i<=P::CollectionPolicy("homestead_glyphs").maximum;++i)oversized.push_back(std::to_string(i));
        assert(!capture("A","homestead_glyphs",oversized,203));
        assert(!capture("","account_recipes",J::array(),203));
        assert(!capture("A","account_recipes",J::array(),0));
        assert(!capture("A","finishers",J::array(),203));
        assert(!capture("A","dailycrafting",J::array(),203));
        assert(!capture("A","heropoints",J::array(),203));
        {DB::Transaction tx(db);
            auto invalid=P::ProjectAccountCollection("account_recipes",J::array({11}));
            invalid.at("account_recipes")[0].number=0;
            assert(!P::Store(db,"A","",0,0,"account-collection",203,invalid));
            assert(!P::Store(db,"A","Hero",1,1,"account-collection",203,P::ProjectAccountCollection("account_recipes",J::array({11}))));
            tx.Commit();}
        assert(P::ReadAccountCollection(db,"A","account_recipes")->observedUs==202);
        assert(P::ReadAccountCollection(db,"A","homestead_glyphs")->observedUs==200);
        assert(capture("A","homestead_glyphs",J::array({"a-1"}),204));
        assert(P::ReadAccountCollection(db,"A","homestead_glyphs")->members.size()==1);
        assert(capture("A","account_recipes",J::array(),204));
        const auto empty=P::ReadAccountCollection(db,"A","account_recipes");
        assert(empty&&empty->observedUs==204&&empty->members.empty());
        assert(db.Scalar("SELECT count(*) FROM private_observation_values WHERE account='A' AND character='' AND field='account_recipes'")==0);
        assert(!P::ReadAccountCollection(db,"C","account_recipes"));
        // Existing UI skin ownership can include locally marked unlocks;
        // these never become authenticated source membership.
        const auto skinField=P::VerifiedSkinOwnership.field;
        assert(P::CaptureAccountCollection(root,"A",skinField,J::array({22,11}),205));
        assert(P::CaptureAccountCollection(root,"B",skinField,J::array({44}),205));
        AlterEgo::Cache::OwnershipSnapshot optimistic;optimistic.fetchedAt=206;optimistic.ids={11,22,99};
        assert(AlterEgo::Cache::WriteOwnership(root,"A",optimistic));
        auto skinSource=P::ReadAccountCollection(db,"A",skinField);
        assert(skinSource&&skinSource->observedUs==205&&skinSource->members.size()==2&&skinSource->members[0].number==22);
        assert(AlterEgo::Cache::ReadOwnership(root,"A")->ids.count(99)==1);
        assert(P::CaptureAccountCollection(root,"A",skinField,J::array({99}),204));
        assert(!P::CaptureAccountCollection(root,"A",skinField,J::array({99,99}),206));
        assert(P::ReadAccountCollection(db,"A",skinField)->members.size()==2);
        assert(P::CaptureAccountCollection(root,"A",skinField,J::array(),206));
        assert(P::ReadAccountCollection(db,"A",skinField)->members.empty());
        assert(P::ReadAccountCollection(db,"B",skinField)->members.size()==1);
        // Rich endpoint snapshots share the same private owner and watermark.
        auto progress=[&](const std::string& account,const std::string& field,const J& value,int64_t stamp){
            return P::CaptureAccountProgress(root,account,field,value,stamp);
        };
        auto readProgress=[&](const std::string& account,const std::string& field){
            return P::ReadAccountProgress(db,account,field);
        };
        const J finishers=J::parse(R"([{"id":9,"permanent":true},{"id":5,"permanent":false,"quantity":0},{"id":8,"permanent":false,"quantity":6}])");
        const J decorations=J::parse(R"([{"id":22,"count":12},{"id":11,"count":0}])");
        const J masteries=J::parse(R"([{"id":9},{"id":4,"level":0},{"id":5,"level":3}])");
        const J points=J::parse(R"({"totals":[{"region":"UnknownRegion","spent":5,"earned":2},{"region":"Tyria","spent":0,"earned":0}],"unlocked":[99,11]})");
        const J progression=J::parse(R"([{"id":"luck","value":9223372036854775807},{"id":"fractal_agony_impedance","value":4},{"id":"fractal_empowerment","value":0},{"id":"fractal_karmic_retribution","value":2},{"id":"Future-ID","value":77}])");
        const std::map<std::string,J> rich{{"finishers",finishers},{"homestead_decorations",decorations},
            {"masteries",masteries},{"mastery_points",points},{"account_progression",progression}};
        for(const auto& [field,payload]:rich){
            assert(!readProgress("A",field));
            assert(progress("A",field,payload,300));
            const auto snapshot=readProgress("A",field);
            assert(snapshot&&snapshot->observedUs==300&&!snapshot->members.empty());
            assert(!readProgress("B",field));
        }
        const auto fin=readProgress("A","finishers")->members;
        assert(fin.size()==3&&fin[0].number==9&&fin[0].done==1&&!fin[0].rank);
        assert(fin[1].done==0&&fin[1].rank==0&&fin[2].rank==6);
        const auto deco=readProgress("A","homestead_decorations")->members;
        assert(deco[0].number==22&&deco[0].rank==12&&deco[1].rank==0);
        const auto levels=readProgress("A","masteries")->members;
        assert(!levels[0].rank&&levels[1].rank==0&&levels[2].rank==3);
        const auto mp=readProgress("A","mastery_points")->members;
        assert(mp.size()==4&&mp[0].type=="mastery_total"&&mp[0].text=="UnknownRegion"&&mp[0].number==2&&mp[0].rank==5);
        assert(mp[1].number==0&&mp[1].rank==0&&mp[2].type=="mastery_unlocked"&&mp[2].number==99&&mp[3].number==11);
        const auto pr=readProgress("A","account_progression")->members;
        assert(pr.size()==5&&pr[0].text=="luck"&&pr[0].number==INT64_MAX&&pr[2].number==0&&pr[4].text=="Future-ID");
        // Exercise the actual Statistics account-fact projection, not only raw rows.
        {
            const auto projection=AlterEgo::NativeInventory::ReadPrivateProjection(db);
            const auto& facts=projection.accountFacts.at("A");
            assert(facts.at("permanent_finishers").number==1&&facts.at("placed_decoration_types").number==1);
            assert(!facts.count("mastery_levels")); // one unreported level makes the total unknown
            assert(facts.at("mastery_earned").number==2&&facts.at("mastery_spent").number==5);
            assert(facts.at("progression/luck").number==INT64_MAX&&facts.at("progression/fractal_empowerment").number==0);
        }
        assert(progress("B","account_progression",J::parse(R"([{"id":"luck","value":17}])"),301));
        assert(progress("A","finishers",J::parse(R"([{"id":8,"permanent":false,"quantity":1}])"),302));
        assert(progress("A","homestead_decorations",J::parse(R"([{"id":22,"count":1}])"),302));
        assert(progress("A","masteries",J::parse(R"([{"id":4}])"),302));
        assert(progress("A","mastery_points",J::parse(R"({"totals":[],"unlocked":[7]})"),302));
        assert(progress("A","account_progression",J::parse(R"([{"id":"fractal_empowerment","value":0}])"),302));
        for(const auto& [field,payload]:rich){
            assert(progress("A",field,payload,301));assert(progress("A",field,payload,302));
            const auto snapshot=readProgress("A",field);assert(snapshot->observedUs==302&&snapshot->members.size()==1);
        }
        assert(readProgress("A","finishers")->members[0].rank==1);
        assert(readProgress("A","homestead_decorations")->members[0].rank==1);
        assert(!readProgress("A","masteries")->members[0].rank);
        assert(readProgress("A","mastery_points")->members[0].number==7);
        assert(readProgress("A","account_progression")->members[0].text=="fractal_empowerment");
        assert(readProgress("B","account_progression")->members[0].number==17);
        for(const auto& [field,raw]:std::vector<std::pair<std::string,std::string>>{
            {"finishers",R"([{"id":0,"permanent":true}])"},{"finishers",R"([{"id":1,"permanent":0}])"},
            {"finishers",R"([{"id":1,"permanent":false,"quantity":null}])"},{"finishers",R"([{"id":1,"permanent":false,"quantity":-1}])"},
            {"homestead_decorations",R"([{"id":1}])"},{"homestead_decorations",R"([{"id":1,"count":1},{"id":1,"count":0}])"},
            {"masteries",R"([{"id":4294967296,"level":0}])"},{"masteries",R"([{"id":1,"level":1.5}])"},
            {"mastery_points",R"({"totals":[]})"},{"mastery_points",R"({"totals":[],"unlocked":[1,1]})"},
            {"mastery_points",R"({"totals":[{"region":"X","spent":0,"earned":0},{"region":"X","spent":1,"earned":2}],"unlocked":[]})"},
            {"account_progression",R"([{"id":"luck","value":9223372036854775808}])"},
            {"account_progression",R"([{"id":"","value":0}])"},{"account_progression",R"([{"id":"luck","value":0},{"id":"luck","value":1}])"}}){
            assert(!progress("A",field,J::parse(raw),303));
            assert(readProgress("A",field)->observedUs==302);
        }
        J tooMany=J::array();for(size_t i=0;i<=P::ProgressMaximum("account_progression");++i)
            tooMany.push_back(J{{"id",std::to_string(i)},{"value",0}});
        assert(!progress("A","account_progression",tooMany,303));
        assert(!progress("A","luck",J::array(),303));
        assert(!progress("A","dailycrafting",J::array(),303));
        assert(!progress("","masteries",J::array(),303));
        assert(!progress("A","masteries",J::array(),0));
        {DB::Transaction tx(db);
            auto invalid=P::ProjectAccountProgress("masteries",masteries);
            invalid.at("masteries")[0].rank=-1;
            assert(!P::Store(db,"A","",0,0,"account-progression",303,invalid));
            assert(!P::Store(db,"A","Hero",1,1,"account-progression",303,P::ProjectAccountProgress("finishers",finishers)));
            tx.Commit();}
        for(const auto& [field,payload]:rich){
            const J emptyRich=field=="mastery_points"?J{{"totals",J::array()},{"unlocked",J::array()}}:J::array();
            assert(progress("A",field,emptyRich,304));
            const auto snapshot=readProgress("A",field);
            assert(snapshot&&snapshot->observedUs==304&&snapshot->members.empty());
        }
        {
            const auto projection=AlterEgo::NativeInventory::ReadPrivateProjection(db);
            const auto& facts=projection.accountFacts.at("A");
            assert(facts.at("permanent_finishers").number==0&&facts.at("placed_decoration_types").number==0);
            assert(facts.at("mastery_levels").number==0&&facts.at("mastery_earned").number==0&&facts.at("mastery_spent").number==0);
            assert(!facts.count("progression/luck")); // an omitted individual ID is not zero
            assert(projection.accountFacts.at("B").at("progression/luck").number==17);
        }
        // Inject the same acquisition worker used by NativeAccounts; no
        // real credentials, HTTP, or live endpoint qualification.
        namespace A=AlterEgo::PrivateAccountAcquisition;
        constexpr int64_t epoch=1795219200, us=1000000;
        const auto* daily=A::Find("dailycrafting");
        assert(daily&&A::Find("home_cats")&&std::string(A::Find("home_cats")->path).find("?v=")!=std::string::npos);
        assert(!A::Find("luck")&&!A::Find("heropoints"));
        assert(std::string(A::Find("skin_ownership")->path)=="skins");
        const std::set<std::string> scopes{"account","unlocks","progression"};
        assert(!A::Permitted(*A::Find("home_nodes"),{"account","unlocks"}));
        assert(A::Permitted(*A::Find("emotes"),{"account"}));
        struct Reply{int status=200;J data;bool malformed=false;int64_t observedUs=0;bool deferred=false;bool Neutral()const{return deferred;}};
        int64_t timeUs=(epoch+120)*us,latency=10;
        bool alive=true,visible=true,changeAfterFetch=false,failCommit=false,staleReply=false,deferredReply=false;
        int calls=0,writes=0;
        auto invoke=[&](const std::string& account,const A::Endpoint& endpoint,const J& payload,
                bool manual=false,bool qualified=true,int status=200,int64_t failed=0,
                std::set<std::string> permissions={"account","unlocks","progression"}){
            return A::Execute(endpoint,qualified,account,permissions,manual,failed,
                [&]{return P::ReadAccountObservationStamp(db,account,endpoint.field,A::Source(endpoint));},
                [&](const A::Endpoint& e){
                    assert(std::string(e.field)==endpoint.field);++calls;
                    const auto stamp=timeUs+1;timeUs+=latency;
                    if(changeAfterFetch)alive=false;
                    return Reply{status,payload,false,staleReply?stamp-us:stamp,deferredReply};
                },
                [&](const P::Fields& fields,int64_t stamp,std::optional<P::DailyCraftingEvidence> evidence){
                    if(!alive||failCommit)return false;
                    ++writes;
                    DB::Transaction tx(db);if(!P::Store(db,account,"",0,0,A::Source(endpoint),stamp,fields,evidence))return false;
                    tx.Commit();return true;
                },[&]{return alive;},[&]{return visible;},[&]{return timeUs;});
        };
        using O=A::Outcome;
        size_t collectionDemandCount=0;
        for(const auto& endpoint:A::Endpoints){
            assert(!endpoint.liveQualified);
            if(endpoint.collectionFact){++collectionDemandCount;assert(endpoint.interval==A::Day&&endpoint.kind!=A::Kind::Daily);}
            else assert(endpoint.kind==A::Kind::Daily||std::string(endpoint.field)=="masteries"||std::string(endpoint.field)=="mastery_points"||std::string(endpoint.field)=="account_progression");
            assert(invoke("C",endpoint,J::array(),true,endpoint.liveQualified)==O::Skipped);
        }
        assert(collectionDemandCount==19);
        assert(calls==0&&writes==0);
        const auto* recipes=A::Find("account_recipes");assert(recipes);
        assert(invoke("C",*recipes,J::array(),false,true,200,0,{"account"})==O::Skipped);
        visible=false;assert(invoke("C",*recipes,J::array())==O::Cancelled);visible=true;
        assert(calls==0&&writes==0);
        assert(invoke("C",*recipes,J::array({19}))==O::Committed);
        assert(invoke("C",*recipes,J::array({20}))==O::Skipped);
        assert(invoke("C",*recipes,J::array(),true)==O::Committed);
        assert(P::ReadAccountCollection(db,"C","account_recipes")->members.empty());
        assert(!P::ReadAccountCollection(db,"D","account_recipes"));
        assert(invoke("D",*recipes,J::array({24}),false,true,403)==O::Failed);
        assert(!P::ReadAccountCollection(db,"D","account_recipes"));
        const auto failed=timeUs/us;
        assert(invoke("D",*recipes,J::array({24}),false,true,200,failed)==O::Skipped);
        assert(invoke("D",*recipes,J::array({24}),true,true,200,failed)==O::Committed);
        const auto verified=P::ReadAccountCollection(db,"D","account_recipes")->observedUs;
        assert(invoke("D",*recipes,J::array({0}),true)==O::Failed);
        staleReply=true;assert(invoke("D",*recipes,J::array({25}),true)==O::Failed);staleReply=false;
        failCommit=true;assert(invoke("D",*recipes,J::array({25}),true)==O::Failed);failCommit=false;
        changeAfterFetch=true;assert(invoke("D",*recipes,J::array({25}),true)==O::Cancelled);
        changeAfterFetch=false;alive=true;
        assert(P::ReadAccountCollection(db,"D","account_recipes")->observedUs==verified);
        deferredReply=true;
        const auto beforeDeferredWrites=writes;
        assert(invoke("D",*recipes,J::array({25}),true,true,0)==O::Deferred);
        assert(invoke("E",*recipes,J::array({25}),true,true,0)==O::Deferred);
        assert(writes==beforeDeferredWrites);
        assert(P::ReadAccountCollection(db,"D","account_recipes")->observedUs==verified);
        assert(!P::ReadAccountCollection(db,"E","account_recipes"));
        deferredReply=false;
        assert(invoke("C",*A::Find("finishers"),J::parse(R"([{"id":7,"permanent":false,"quantity":0}])"))==O::Committed);
        assert(P::ReadAccountProgress(db,"C","finishers")->members[0].rank==0);
        // Grace cannot be bypassed manually; an interval that crosses UTC
        // reset is ambiguous even when transport reports a valid array.
        timeUs=(epoch+30)*us;
        assert(invoke("C",*daily,J::array(),true)==O::Skipped);
        timeUs=(epoch+120)*us;
        assert(invoke("C",*daily,J::array({"cooldown-A"}))==O::Committed);
        assert(invoke("C",*daily,J::array())==O::Skipped);
        assert(invoke("C",*daily,J::array(),true)==O::Committed);
        auto dailySnap=P::ReadDailyCrafting(db,"C");
        assert(dailySnap&&dailySnap->resetEpoch==epoch&&dailySnap->members.empty());
        const auto dailyStamp=dailySnap->observedUs;
        timeUs=(epoch+A::Day-1)*us;latency=2*us;
        assert(invoke("C",*daily,J::array({"old"}),true)==O::Failed);
        assert(P::ReadDailyCrafting(db,"C")->observedUs==dailyStamp);
        timeUs=(epoch+A::Day+120)*us;latency=10;
        assert(invoke("C",*daily,J::array({"cooldown-B"}))==O::Committed);
        assert(P::ReadDailyCrafting(db,"C")->resetEpoch==epoch+A::Day);
        assert(!P::ReadDailyCrafting(db,"D"));
        {DB::Transaction tx(db);
            assert(!P::Store(db,"C","",0,0,"account-dailycrafting",timeUs,P::ProjectDailyCrafting(J::array())));
            assert(!P::Store(db,"C","",0,0,"account-dailycrafting",timeUs,P::ProjectDailyCrafting(J::array()),P::DailyCraftingEvidence{epoch,timeUs}));
            tx.Commit();}
        // Single flight isolates exact account, credential generation and
        // endpoint, and cancellation does not manufacture a failure clock.
        A::Admission admission;
        const A::Key key{"C",1,"dailycrafting"};
        auto ticket=admission.Claim(key,epoch);assert(ticket&&!admission.Claim(key,epoch));
        auto other=admission.Claim({"D",1,"dailycrafting"},epoch);assert(other);
        auto relink=admission.Claim({"C",2,"dailycrafting"},epoch);assert(relink);
        auto otherEndpoint=admission.Claim({"C",1,"account_recipes"},epoch);assert(otherEndpoint);
        ticket->Finish(O::Failed,epoch);ticket=admission.Claim(key,epoch+1);assert(ticket&&ticket->failure==epoch);
        ticket.reset();ticket=admission.Claim(key,epoch+2);assert(ticket&&ticket->failure==epoch);
        ticket->Finish(O::Deferred,epoch+3);
        assert(!admission.Claim(key,epoch+4)); // bounded local pacing
        ticket=admission.Claim(key,epoch+4,true);assert(ticket&&ticket->failure==epoch);
        ticket->Finish(O::Committed,epoch+5);ticket=admission.Claim(key,epoch+6);assert(ticket&&ticket->failure==0);
        ticket.reset();other.reset();relink.reset();otherEndpoint.reset();admission.Reset();
        A::CollectionVisit visit;
        assert(visit.Due(epoch,true)&&!visit.Due(epoch,false));
        visit.Record(A::Start::Deferred,epoch);
        assert(!visit.requested&&!visit.Due(epoch,true)&&visit.Due(epoch+1,true));
        visit.Refresh();
        visit.Record(A::Start::Deferred,epoch+1);
        assert(visit.manual&&visit.Due(epoch+2,false));
        visit.Record(A::Start::Started,epoch+2);
        assert(visit.requested&&!visit.Due(epoch+2,true));
        visit.Resume(epoch+2);
        assert(!visit.Due(epoch+6,true)&&visit.Due(epoch+7,true));
        visit.Record(A::Start::Started,epoch+7);
        visit.Resume(epoch+8);
        assert(!visit.Due(epoch+20,true));
        visit={};
        assert(visit.Due(epoch+20,true));
        assert(invoke("E",*A::Find("skin_ownership"),J::array({41,99}))==O::Committed);
        assert(P::ReadAccountCollection(db,"E","skin_ownership")->members.size()==2);
        J physical=J::array({{{"id",88},{"location","EquippedFromLegendaryArmory"},{"slot","Helm"},{"tabs",{1,2}},
                              {"upgrades",{31}},{"infusions",J::array()},{"dyes",J::array({0,nullptr})},
                              {"stats",{{"id",0},{"attributes",{{"Power",123}}}}}},
                             {{"id",89},{"location","Armory"},{"upgrades",nullptr}}});
        J tabRows=J::array({{{"tab",2},{"is_active",true},{"name","Gear"},{"equipment",physical},
                            {"equipment_pvp",{{"amulet",nullptr},{"sigils",J::array({10,nullptr})}}}}});
        // Narrow and combined build source evidence must not change the UI
        // projection or derive stock from a discovery-only response.
        const J build=J::array({{{"tab",2},{"is_active",true},{"build",{
            {"name",""},{"profession","Warrior"},
            {"specializations",J::array({nullptr,{{"id",0},{"traits",J::array({nullptr,0})}},J::object()})},
            {"skills",{{"heal",nullptr},{"utilities",J::array({0,nullptr})}}},
            {"aquatic_skills",nullptr},{"pets",{{"terrestrial",J::array()},{"aquatic",nullptr}}},
            {"legends",J::array({"",nullptr,"Legend1"})},{"aquatic_legends",J::array()},{"weapons",J::array({0})}}}}});
        assert(P::CaptureBuildTabs(root,address,build,90));
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='build_tabs' AND key='name' AND text_value=''")==1);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='build_tabs' AND key='specialization' AND row_ordinal=0 AND kind='null'")==1);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='build_tabs' AND key='traits' AND row_ordinal=1 AND ordinal=1 AND number_value=0")==1);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='build_tabs' AND key='skills.elite'")==0);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='build_tabs' AND key='skills.heal' AND kind='null'")==1);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='build_tabs' AND key='pets.terrestrial' AND kind='array'")==1);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='build_tabs' AND key='pets.aquatic' AND kind='null'")==1);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='build_tabs' AND key='legends' AND ordinal=0 AND text_value=''")==1);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='build_tabs' AND key='legends' AND ordinal=1 AND kind='null'")==1);
        auto badBuild=build;badBuild.push_back(build[0]);
        assert(!P::CaptureBuildTabs(root,address,badBuild,91));
        badBuild=build;badBuild[0]["build"]["skills"]["heal"]=-1;
        assert(!P::CaptureBuildTabs(root,address,badBuild,91));
        assert(P::CaptureBuildTabs(root,address,J::array(),89));
        assert(db.Scalar("SELECT observed_us FROM private_observation_snapshots WHERE field='build_tabs'")==90);
        auto combined=raw;combined["build_tabs"]=build;combined["build_tabs_unlocked"]=2;combined["active_build_tab"]=2;
        combined["equipment_tabs"]=tabRows;combined["equipment_tabs_unlocked"]=2;combined["active_equipment_tab"]=2;
        combined["equipment"]=physical;
        combined["bags"]=J::array({nullptr,{{"id",99},{"size",3},{"inventory",J::array({nullptr,{{"id",10},{"count",0},{"upgrades",J::array()}},nullptr})}}});
        combined["level"]=80;combined["age"]=0;combined["deaths"]=0;combined["gender"]="Female";
        assert(P::CaptureCharacter(root,address,combined,95,true,true));
        assert(db.Scalar("SELECT observed_us FROM private_observation_snapshots WHERE field='build_tabs'")==90);
        assert(db.Scalar("SELECT observed_us FROM private_observation_snapshots WHERE field='build_tabs_summary'")==95);
        assert(db.Scalar("SELECT observed_us FROM private_observation_snapshots WHERE field='equipment_tabs_summary'")==95);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='bags_discovery' AND key='item' AND kind='null'")==2);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='bags_discovery' AND key='count' AND number_value=0")==1);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_scopes")==0);
        assert(db.Scalar("SELECT count(*) FROM character_rows")==0);
        assert(db.Scalar("SELECT number_value FROM private_observation_values WHERE field='deaths'")==0);
        auto wrong=address;wrong.binding.revision=2;
        assert(!P::CaptureBuildTabs(root,wrong,build,96));
        auto wrongRaw=combined;wrongRaw["name"]="Other";
        assert(!P::CaptureCharacter(root,address,wrongRaw,96,true,true));
        combined["build_tabs_unlocked"]=1;combined["equipment_tabs_unlocked"]=1;
        assert(P::CaptureCharacter(root,address,combined,96,true,false));
        assert(db.Scalar("SELECT observed_us FROM private_observation_snapshots WHERE field='build_tabs'")==96);
        assert(db.Scalar("SELECT observed_us FROM private_observation_snapshots WHERE field='equipment_tabs'")==96);
        assert(db.Scalar("SELECT observed_us FROM private_observation_snapshots WHERE field='bags_discovery'")==95);
        auto partial=combined;partial["build_tabs"][0]["build"]=nullptr;
        partial["equipment_tabs"][0].erase("equipment");
        partial["equipment"]=nullptr;partial["equipment_pvp"]=nullptr;
        assert(P::CaptureCharacter(root,address,partial,97,true,true));
        assert(db.Scalar("SELECT observed_us FROM private_observation_snapshots WHERE field='build_tabs'")==96);
        assert(db.Scalar("SELECT observed_us FROM private_observation_snapshots WHERE field='equipment_tabs'")==96);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='build_tabs_summary' AND key='build' AND kind='null'")==1);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='equipment_physical_summary' AND kind='null'")==1);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='pvp_summary' AND key='equipment_pvp' AND kind='null'")==1);
        auto absent=raw;absent.erase("equipment_pvp");
        assert(P::CaptureCharacter(root,address,absent,98,true,true));
        assert(db.Scalar("SELECT observed_us FROM private_observation_snapshots WHERE field='pvp_summary'")==97);
        assert(P::CaptureBuildTabs(root,address,J::array(),97));
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='build_tabs'")==1);
        assert(db.Scalar("SELECT observed_us FROM private_observation_snapshots WHERE field='build_tabs'")==97);
        assert(P::CaptureEquipment(root,address,physical,false,100));
        assert(P::CaptureEquipment(root,address,tabRows,true,101));
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='equipment_physical' AND key='location' AND text_value='EquippedFromLegendaryArmory'")==1);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='equipment_physical' AND row_ordinal=0 AND key='infusions' AND kind='array'")==1);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='equipment_physical' AND row_ordinal=1 AND key='upgrades' AND kind='null'")==1);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='equipment_tabs' AND tab=2 AND key='equipment_pvp.sigils' AND ordinal=1 AND kind='null'")==1);
        assert(db.Scalar("SELECT number_value FROM private_equipment_values WHERE field='equipment_physical' AND key='stats.attributes.Power'")==123);
        assert(P::CaptureEquipment(root,address,J::array(),false,99));
        auto badGear=physical;badGear[0]["tabs"]="bad";
        assert(!P::CaptureEquipment(root,address,badGear,false,102));
        assert(db.Scalar("SELECT observed_us FROM private_observation_snapshots WHERE field='equipment_physical'")==100);
        AlterEgo::Storage::MaintenanceDetail::InvalidateAccountDatabase(paths.AccountCache(),AlterEgo::Storage::CacheOperation::Inventory);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='equipment_physical'")==0);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='bags_discovery'")==0);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='equipment_physical_summary'")==0);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='pvp_summary'")==1);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='build_tabs'")==1);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values WHERE field='equipment_tabs'")>0);
        // Inventory maintenance preserves all six configuration facts, including
        // the new explicit empty position and its historical infusion receipt.
        const auto retainedAfterMaintenance=LC::Read(db,address);
        assert(retainedAfterMaintenance.size()==6);
        assert(std::count_if(retainedAfterMaintenance.begin(),retainedAfterMaintenance.end(),[](const auto& v){
            return v.field.kind==LC::Kind::Item&&v.field.count==0&&v.observedUs==134;
        })==1);
        assert(std::count_if(retainedAfterMaintenance.begin(),retainedAfterMaintenance.end(),[](const auto& v){
            return v.field.kind==LC::Kind::Infusions&&v.field.count==0&&v.field.dependency==51&&v.observedUs==133;
        })==1);
        assert(P::ReadAccountCollection(db,"A","account_recipes")->observedUs==204);
        assert(readProgress("A","finishers")->observedUs==304);
        assert(P::ReadDailyCrafting(db,"C")->resetEpoch==epoch+A::Day);
        assert(readProgress("B","account_progression")->members[0].number==17);
        assert(P::ReadAccountCollection(db,"B","account_recipes")->members[0].number==44);
        assert(db.Scalar("SELECT count(*) FROM private_observation_values WHERE field='recipes'")==2);
        assert(db.Scalar("SELECT count(*) FROM private_observation_snapshots WHERE field='heropoints'")==0);
        assert(db.Scalar("SELECT count(*) FROM private_observation_snapshots WHERE field='flags'")==1);
        assert(db.Scalar("SELECT count(*) FROM private_observation_values WHERE field='flags'")==0);
        assert(db.Scalar("SELECT count(*) FROM private_observation_values WHERE field='crafting' AND rank_value=0 AND done_value=0")==1);
        assert(db.Scalar("SELECT count(*) FROM private_observation_values WHERE field='pvp_sigils' AND value_type='null'")==1);
        auto narrow=raw;narrow.erase("recipes");narrow["title"]=9;store(narrow,102,false);
        auto stale=raw;stale["title"]=3;stale["recipes"]=J::array();store(stale,99,true);
        assert(db.Scalar("SELECT number_value FROM private_observation_values WHERE field='title'")==9);
        assert(db.Scalar("SELECT count(*) FROM private_observation_values WHERE field='recipes'")==2);
        auto invalid=raw;invalid["recipes"]=J::array({-1});store(invalid,103,true);
        assert(db.Scalar("SELECT observed_us FROM private_observation_snapshots WHERE field='recipes'")==100);
        raw["recipes"]=J::array();store(raw,104,true);
        assert(db.Scalar("SELECT observed_us FROM private_observation_snapshots WHERE field='recipes'")==104);
        assert(db.Scalar("SELECT count(*) FROM private_observation_values WHERE field='recipes'")==0);
        {DB::Transaction tx(db);assert(!P::Store(db,"A","Hero",1,0,"character-summary",105,P::Character(address,raw,true)));tx.Commit();}
        {DB::Transaction tx(db);auto account=P::Account("A",J{{"id","A"},{"commander",false},{"access",{"GuildWars2"}},{"wvw",{{"rank",0},{"team_id",123}}}});
            assert(P::Store(db,"A","",0,0,"account",105,account));tx.Commit();}
        assert(db.Scalar("SELECT number_value FROM private_observation_values WHERE character='' AND field='commander'")==0);
        assert(db.Scalar("SELECT number_value FROM private_observation_values WHERE character='' AND field='wvw_team_id'")==123);
        db.Verify();
        AlterEgo::Storage::MaintenanceDetail::InvalidateAccountDatabase(paths.AccountCache(),AlterEgo::Storage::CacheOperation::Characters);
        assert(db.Scalar("SELECT count(*) FROM private_observation_snapshots WHERE character<>''")==0);
        assert(db.Scalar("SELECT count(*) FROM private_equipment_values")==0);
        assert(db.Scalar("SELECT count(*) FROM private_live_configuration_values")==0&&LC::Read(db,address).empty());
        assert(db.Scalar("SELECT count(*) FROM private_observation_snapshots WHERE character=''")>0);
        assert(P::ReadAccountCollection(db,"A","homestead_glyphs")->members.size()==1);
        assert(P::ReadAccountCollection(db,"B","account_recipes")->members[0].number==44);
        for(const auto& [field,payload]:rich)assert(readProgress("A",field)->observedUs==304);
        assert(P::ReadDailyCrafting(db,"C")->resetEpoch==epoch+A::Day);
        assert(readProgress("B","account_progression")->members[0].number==17);
        AlterEgo::Storage::MaintenanceDetail::InvalidateAccountDatabase(paths.AccountCache(),AlterEgo::Storage::CacheOperation::AccountProgress);
        assert(db.Scalar("SELECT count(*) FROM private_observation_snapshots")==0);
        assert(!P::ReadAccountCollection(db,"A","account_recipes"));
        assert(!P::ReadAccountCollection(db,"A","homestead_glyphs"));
        assert(!P::ReadAccountCollection(db,"B","account_recipes"));
        assert(!P::ReadAccountCollection(db,"A",skinField));
        assert(!P::ReadAccountCollection(db,"B",skinField));
        assert(!AlterEgo::Cache::ReadOwnership(root,"A"));
        for(const auto& [field,payload]:rich)assert(!readProgress("A",field));
        assert(!readProgress("B","account_progression"));
        assert(!P::ReadDailyCrafting(db,"C"));
        assert(db.Scalar("SELECT count(*) FROM private_observation_values")==0);
        db.Verify();
    }
    {
        namespace Cache=AlterEgo::Cache;
        namespace Codec=Cache::BuildCodec;
        namespace SE=AlterEgo::SkillEdit;
        using J=Codec::Json;
        using AlterEgo::BuildTemplate;
        const auto root=(temp.dir/"character-build-evidence").u8string();
        const AlterEgo::Storage::Paths paths(root);
        BuildTemplate full;full.tab=1;full.is_active=true;full.name="Full";full.profession="Necromancer";
        for(auto& spec:full.specializations){spec.spec_id=7;spec.traits[0]=1;spec.traits[1]=4;spec.traits[2]=7;}
        full.terrestrial_skills={11,{12,13,14},15,0};full.aquatic_skills={21,{22,23,24},25,0};
        auto line=full;line.tab=2;line.is_active=false;line.specializations[1]={};line.specializations[1].explicitly_empty=true;
        auto trait=full;trait.tab=3;trait.is_active=false;trait.specializations[1].traits[1]=0;trait.specializations[1].empty_traits=2;
        auto skill=full;skill.tab=4;skill.is_active=false;skill.terrestrial_skills.utilities[1]=0;skill.terrestrial_skills.empty_slots=4;
        auto water=full;water.tab=5;water.is_active=false;water.aquatic_skills={};water.aquatic_skills.empty_slots=31;
        auto mixed=skill;mixed.tab=6;mixed.aquatic_skills.heal=0; // unknown water heal, known empty land utility
        auto ranger=full;ranger.tab=7;ranger.is_active=false;ranger.profession="Ranger";ranger.pets_known=true;
        ranger.pets.terrestrial[0]=7;ranger.weapons_known=true;ranger.weapons={1,2};
        auto rev=full;rev.tab=8;rev.is_active=false;rev.profession="Revenant";rev.legends_known=true;
        rev.legends.terrestrial[0]="Legend2";rev.legends_empty_slots=2;rev.legends.aquatic[1]="LegendFuture";
        auto allEmpty=line;allEmpty.tab=9;for(auto& spec:allEmpty.specializations){spec={};spec.explicitly_empty=true;}
        const std::vector<BuildTemplate> originals={full,line,trait,skill,water,mixed,ranger,rev,allEmpty};
        J tabs=J::array();for(const auto& bt:originals)tabs.push_back(Codec::Encode(bt));
        // Historical numerical zeros are not explicit empty flags.
        auto legacy=Codec::Encode(water);legacy.erase("empty_evidence");legacy["tab"]=10;tabs.push_back(legacy);
        J ch={{"name","Hero"},{"account_name","A"},{"data_refreshed",100},{"build_tabs",tabs},
            {"equipment",J::array({{{"id",42},{"slot","Helm"},{"tab",1},{"infusions",{7,8}}}})}};
        J snapshot={{"last_updated",100},{"characters",J::array({ch})}};
        const auto resolve=[](uint16_t,uint32_t,int,int){return 0u;};
        const auto linkReady=[&](const BuildTemplate& bt){
            return SE::RetrievedSpecializationLinkFailure(bt).empty()&&
                SE::RetrievedSkillLinkFailure(SE::ProjectRetrievedSkillBar(bt.terrestrial_skills,false,0,0,resolve),false).empty()&&
                SE::RetrievedSkillLinkFailure(SE::ProjectRetrievedSkillBar(bt.aquatic_skills,false,0,1,resolve),true).empty();
        };
        // Production contradiction and native-link helpers use the restored
        // fields, not a parallel fixture interpretation.
        struct Catalog {
            struct Spec {uint32_t id=7;int verified_at=1;std::string profession="Necromancer";bool elite=false;std::vector<uint32_t> major_traits={1,2,3,4,5,6,7,8,9};};
            struct Skill {uint32_t id=13;int verified_at=1;std::string type="Utility";std::vector<std::string> professions={"Necromancer"};};
            static std::vector<uint32_t> GetProfessionSpecIds(const std::string&){return {7};}
            static std::optional<Spec> GetSpecInfo(uint32_t id){return id==7?std::optional<Spec>(Spec{}):std::nullopt;}
            static std::optional<Skill> GetSkillInfo(uint32_t id){return id==13?std::optional<Skill>(Skill{}):std::nullopt;}
        };
        const auto differences=[](const BuildTemplate& bt){
            AlterEgo::Character owner;owner.profession=bt.profession;owner.active_build_tab=1;owner.build_tabs={bt};
            GWL_BuildRow row{};row.index=static_cast<uint32_t>(bt.tab-1);row.active={GWL_VALUE_KNOWN,bt.is_active?1u:0u};
            for(unsigned tier=0;tier<3;++tier)row.traits[1][tier]={GWL_VALUE_KNOWN,1u+3u*tier};
            row.skills[2]={GWL_VALUE_KNOWN,13};
            return AlterEgo::Live::Configuration::BuildDifferences<Catalog>(owner,row,bt.is_active);
        };
        const auto link=[&](const BuildTemplate& bt){
            if(!linkReady(bt))return std::string{};
            const std::vector<uint32_t> traits={1,2,3,4,5,6,7,8,9};
            const auto packet=AlterEgo::ProjectDerivedBuildLink(bt,
                [&](uint32_t spec,int tier,int id){return SE::BuildTraitChoice(tier,id,spec==7?&traits:nullptr);},
                [](uint32_t id,int,int,const AlterEgo::DecodedBuildLink&)->std::optional<uint32_t>{return id;},
                [](int)->std::optional<uint32_t>{return 0u;});
            return packet?AlterEgo::ChatLink::EncodeBuild(*packet):std::string{};
        };
        for(size_t i=0;i<5;++i){
            assert(SE::RetrievedBuildCaptureFailure(originals[i],true,true).empty());
            assert(linkReady(originals[i])&&!link(originals[i]).empty());
        }
        assert(!differences(full).Conflict());
        assert(differences(line).contradictory==(1u<<5));
        assert(differences(trait).contradictory==(1u<<7));
        assert(differences(skill).contradictory==(1u<<15));
        assert(!differences(water).Conflict());
        assert(Cache::WriteCharacters(root,snapshot));
        auto verify=[&](const J& stored){
            const auto& restored=stored.at("characters").at(0).at("build_tabs");
            assert(restored.size()==10);
            for(size_t i=0;i<originals.size();++i){
                const auto bt=Codec::Decode(restored[i]);
                assert(Codec::Encode(bt)==Codec::Encode(originals[i]));
                assert(SE::RetrievedBuildCaptureFailure(bt,true,true)==SE::RetrievedBuildCaptureFailure(originals[i],true,true));
                assert(linkReady(bt)==linkReady(originals[i]));
                if(i<6||i==8){
                    const auto before=differences(originals[i]),after=differences(bt);
                    assert(before.comparable==after.comparable&&before.contradictory==after.contradictory);
                    assert(link(bt)==link(originals[i]));
                }
            }
            const auto a=Codec::Decode(restored[3]),w=Codec::Decode(restored[4]),m=Codec::Decode(restored[5]);
            assert(a.terrestrial_skills.empty_slots==4&&!a.aquatic_skills.empty_slots);
            assert(!w.terrestrial_skills.empty_slots&&w.aquatic_skills.empty_slots==31);
            assert(m.terrestrial_skills.empty_slots==4&&!m.aquatic_skills.empty_slots);
            assert(!SE::RetrievedBuildCaptureFailure(m,true,true).empty());
            const auto old=Codec::Decode(restored[9]);assert(!old.aquatic_skills.empty_slots&&!linkReady(old));
            const auto pet=Codec::Decode(restored[6]);assert(pet.pets_known&&pet.pets.terrestrial[0]==7&&!pet.pets.aquatic[0]&&!pet.legends_known);
            const auto legend=Codec::Decode(restored[7]);assert(legend.legends_known&&legend.legends_empty_slots==2&&!legend.pets_known);
            assert(stored.at("characters")[0]["equipment"]==ch["equipment"]);
        };
        auto read=Cache::ReadCharacters(root);assert(read);verify(*read);
        ch["data_refreshed"]=101;
        assert(Cache::WriteCharacters(root,J{{"last_updated",101},{"characters",J::array({ch})}},true));
        read=Cache::ReadCharacters(root);assert(read);verify(*read);
        // Invalid evidence must fail atomically, not overwrite good history.
        for(const J& badMask:{J(-1),J(1u<<22),J(UINT64_MAX),J(true),J(nullptr),J(Codec::LineBit(0)),J(Codec::SkillBit(0,0))}){
            auto bad=ch;bad["data_refreshed"]=102;bad["build_tabs"][0]["empty_evidence"]=badMask;
            assert(!Cache::WriteCharacters(root,J{{"last_updated",102},{"characters",J::array({bad})}},true));
            assert(Cache::ReadCharacters(root)==read);
        }
        auto missing=ch;missing["data_refreshed"]=102;missing["build_tabs"][0]["skills"].erase("heal");
        missing["build_tabs"][0]["empty_evidence"]=Codec::SkillBit(0,0);
        assert(!Cache::WriteCharacters(root,J{{"last_updated",102},{"characters",J::array({missing})}}));
        assert(Cache::ReadCharacters(root)==read);
        // Verified build tab identity must survive the cache boundary.
        auto verified=ch;
        verified["data_refreshed"]=102;verified["builds_verified"]=102;verified["active_build_tab"]=1;
        assert(Cache::WriteCharacters(root,J{{"last_updated",102},{"characters",J::array({verified})}},true));
        const auto good=Cache::ReadCharacters(root);assert(good);
        auto duplicate=verified;duplicate["build_tabs"][1]["tab"]=1;
        auto twoActive=verified;twoActive["build_tabs"][1]["is_active"]=true;
        auto wrongActive=verified;wrongActive["active_build_tab"]=2;
        auto invalidTab=verified;invalidTab["build_tabs"][1]["tab"]=INT64_C(4294967297);
        for(auto invalid:{duplicate,twoActive,wrongActive,invalidTab}){
            invalid["data_refreshed"]=103;invalid["builds_verified"]=103;
            assert(!Cache::WriteCharacters(root,J{{"last_updated",103},{"characters",J::array({invalid})}},true));
            assert(Cache::ReadCharacters(root)==good);
        }
        {
            Cache::AccountCacheConnection db(paths.AccountCache().u8string(),DB::Connection::OpenMode::Existing);
            db.Exec("UPDATE character_build_tabs SET tab=1 WHERE ordinal=1;");
            const auto projected=Cache::CharacterRows::Read(db);
            assert(projected&&projected->at("characters")[0]["build_tabs"].empty());
            assert(!projected->at("characters")[0].contains("builds_verified"));
            assert(projected->at("characters")[0]["active_build_tab"]==0);
            assert(projected->at("characters")[0]["equipment"]==verified["equipment"]);
            assert(db.Scalar("SELECT count(*) FROM character_build_tabs")==10);
            db.Exec("UPDATE character_build_tabs SET tab=2,is_active=2 WHERE ordinal=1;");
            const auto badFlag=Cache::CharacterRows::Read(db);
            assert(badFlag&&badFlag->at("characters")[0]["build_tabs"].empty());
        }
        {
            auto overflow=verified;
            overflow["data_refreshed"]=103;overflow["builds_verified"]=103;
            overflow["build_tabs"][0]["skills"]["heal"]=INT64_C(4294967307);
            assert(!Cache::WriteCharacters(root,J{{"last_updated",103},{"characters",J::array({overflow})}},true));
            Cache::AccountCacheConnection db(paths.AccountCache().u8string(),DB::Connection::OpenMode::Existing);
            db.Exec("UPDATE character_build_tabs SET is_active=0 WHERE ordinal=1;");
            db.Exec("UPDATE character_build_tabs SET bar0_heal=4294967307 WHERE ordinal=0;");
            const auto projected=Cache::CharacterRows::Read(db);
            assert(projected&&projected->at("characters")[0]["build_tabs"].empty());
            assert(!projected->at("characters")[0].contains("builds_verified"));
            assert(projected->at("characters")[0]["equipment"]==verified["equipment"]);
        }
        verified["data_refreshed"]=104;verified["builds_verified"]=104;
        assert(Cache::WriteCharacters(root,J{{"last_updated",104},{"characters",J::array({verified})}},true));
        assert(Cache::ReadCharacters(root)->at("characters")[0]["build_tabs"].size()==10);
        // Recover old zero defaults only when exact retained source fields
        // corroborate the same binding, observation second and build body.
        {
            const auto recoveredRoot=(temp.dir/"character-build-source-recovery").u8string();
            BuildTemplate old=full;old.tab=1;old.is_active=true;
            old.specializations[0]={};
            old.specializations[1].traits[1]=0;
            old.terrestrial_skills.utilities[1]=0;
            old.aquatic_skills={};
            const auto encoded=Codec::Encode(old);
            assert(!encoded.contains("empty_evidence"));
            J owner={{"name","Hero"},{"account_name","A"},{"data_refreshed",100},{"builds_verified",100},
                {"active_build_tab",1},{"build_tabs",J::array({encoded})}};
            const auto write=[&](const J& row){
                auto copy=owner;copy["build_tabs"][0]=row;
                return Cache::WriteCharacters(recoveredRoot,J{{"last_updated",100},{"characters",J::array({copy})}});
            };
            assert(write(encoded));
            Cache::AccountCacheConnection db(AlterEgo::Storage::Paths(recoveredRoot).AccountCache().u8string(),DB::Connection::OpenMode::Existing);
            db.Exec("INSERT INTO cache_character_identity_state VALUES('A',1);"
                "INSERT INTO cache_character_bindings VALUES('A','Hero',1,'2021-02-03T04:05:06Z','Necromancer','Human',1)");
            const auto identity=AlterEgo::CharacterIdentity::Normalize({"2021-02-03T04:05:06Z","Necromancer","Human"});assert(identity);
            const AlterEgo::CharacterIdentity::Address address{"A","Hero",{1,*identity,1},1};
            const auto raw=J::array({J{{"tab",1},{"is_active",true},{"build",{
                {"name",old.name},{"profession",old.profession},
                {"specializations",J::array({nullptr,J{{"id",7},{"traits",J::array({1,nullptr,7})}},
                    J{{"id",7},{"traits",J::array({1,4,7})}}})},
                {"skills",J{{"heal",11},{"utilities",J::array({12,0,14})},{"elite",15}}}
            }}}});
            const auto capture=[&](int64_t stamp,const J& payload){
                DB::Transaction tx(db);
                assert(Cache::PrivateObservations::StoreStructured(db,address,"build_tabs","character-buildtabs",stamp,
                    Cache::PrivateObservations::ProjectBuildTabs(payload)));
                tx.Commit();
            };
            const auto readRow=[&](){
                auto projected=Cache::CharacterRows::Read(db);assert(projected);
                return projected->at("characters")[0].at("build_tabs")[0];
            };
            assert(!readRow().contains("empty_evidence"));
            capture(100000001,raw);
            const auto recovered=Codec::Decode(readRow());
            assert(recovered.specializations[0].explicitly_empty);
            assert(recovered.specializations[1].empty_traits==2);
            assert(recovered.terrestrial_skills.empty_slots==4);
            assert(!recovered.aquatic_skills.empty_slots); // omitted bar stays unrecorded
            assert(SE::RetrievedBuildCaptureFailure(recovered,true,false).empty());
            assert(!SE::RetrievedBuildCaptureFailure(recovered,false,true).empty());
            assert(db.Scalar("SELECT count(*) FROM character_build_tabs WHERE empty_evidence IS NOT NULL")==0);
            auto mismatch=raw;mismatch[0]["build"]["skills"]["heal"]=99;
            capture(100000002,mismatch);assert(!readRow().contains("empty_evidence"));
            auto numeric=raw;numeric[0]["build"]["specializations"][0]=J{{"id",0},{"traits",J::array({0,nullptr,0})}};
            capture(100000003,numeric);assert(Codec::Decode(readRow()).specializations[0].explicitly_empty);
            db.Exec("UPDATE character_build_tabs SET empty_evidence=0");
            assert(readRow().at("empty_evidence")==0);
            db.Exec("UPDATE character_build_tabs SET empty_evidence=NULL");
            capture(101000001,raw);assert(!readRow().contains("empty_evidence"));
            db.Exec("UPDATE private_observation_snapshots SET observed_us=100000004,binding_revision=2 WHERE field='build_tabs'");
            assert(!readRow().contains("empty_evidence"));
        }
        // Actual predecessor migration retains legacy zero as unknown.
        const auto legacyRoot=(temp.dir/"character-build-evidence-v10").u8string();
        const auto legacyPath=AlterEgo::Storage::Paths(legacyRoot).AccountCache();
        std::filesystem::create_directories(legacyPath.parent_path());
        {
            DB::Connection db(legacyPath.u8string(),DB::Connection::OpenMode::Create);
            DB::Migrate(db,AlterEgo::Storage::Rev1::AccountCacheApplicationId,10,Cache::UpgradeAccountCacheSchema);
            db.Exec("INSERT INTO character_snapshot VALUES(1,10);INSERT INTO character_rows(character_id,account_name,name) VALUES(1,'A','Old');"
                "INSERT INTO character_build_tabs(character_id,ordinal,tab,spec0_id,bar0_heal) VALUES(1,0,1,0,0)");
        }
        auto historical=Cache::ReadCharacters(legacyRoot);assert(historical);
        const auto old=Codec::Decode(historical->at("characters")[0]["build_tabs"][0]);
        assert(!old.specializations[0].explicitly_empty&&!old.terrestrial_skills.empty_slots);
        assert(!linkReady(old));
    }
    {
        namespace Cache=AlterEgo::Cache;
        namespace Codec=Cache::EquipmentSocketCodec;
        namespace LC=AlterEgo::Live::Configuration;
        using J=Cache::CharacterRows::Json;
        using AlterEgo::EquipmentItem;
        const auto root=(temp.dir/"character-socket-evidence").u8string();
        EquipmentItem empty;empty.id=42;empty.slot="Helm";empty.tab=1;
        empty.upgrades_observed=true;empty.infusions_observed=true;
        auto positive=empty;positive.upgrades={7,8};positive.infusions={9};
        auto unknown=empty;unknown.upgrades_observed=false;unknown.infusions_observed=false;
        auto partial=positive;partial.upgrades_observed=false;partial.infusions_observed=false;
        const std::vector<EquipmentItem> originals={empty,positive,unknown,partial};
        J rows=J::array();
        for(const auto& item:originals){
            J row={{"id",item.id},{"slot",item.slot},{"tab",item.tab}};
            Codec::Encode(row,item);rows.push_back(row);
        }
        J ch={{"name","Hero"},{"account_name","A"},{"data_refreshed",100},{"equipment",rows}};
        J snapshot={{"last_updated",100},{"characters",J::array({ch})}};
        const auto differences=[](const EquipmentItem& item){
            AlterEgo::Character owner;owner.active_equipment_tab=1;owner.equipment={item};
            GWL_EquipmentRow row{};row.slot=GWL_EQUIP_HELM;row.state=GWL_SLOT_OCCUPIED;
            row.item_id={GWL_VALUE_KNOWN,42};row.upgrades[0]={GWL_VALUE_KNOWN,7};
            row.infusions[0]={GWL_VALUE_KNOWN,9};
            LC::EquipmentObservation diff;LC::EquipmentDifferences(owner,row,diff);
            return diff.body.slots[GWL_EQUIP_HELM];
        };
        assert((differences(empty).contradictory&24u)==24u);
        assert((differences(unknown).comparable&24u)==0);
        const auto verify=[&](const J& stored){
            const auto& restored=stored.at("characters").at(0).at("equipment");
            assert(restored==rows);
            for(size_t i=0;i<originals.size();++i){
                auto item=originals[i];
                item.upgrades.clear();item.infusions.clear();
                item.upgrades_observed=false;item.infusions_observed=false;
                Codec::Decode(restored[i],item);
                assert(item.upgrades==originals[i].upgrades&&item.infusions==originals[i].infusions);
                assert(item.upgrades_observed==originals[i].upgrades_observed);
                assert(item.infusions_observed==originals[i].infusions_observed);
                const auto a=differences(originals[i]),b=differences(item);
                assert(a.comparable==b.comparable&&a.contradictory==b.contradictory);
                // The comparison and recognition paths must not promote a
                // legacy or partial positive array after a real cache round-trip.
                std::vector<AlterEgo::ObservedInfusion> installed;
                std::vector<AlterEgo::InfusionRequirement> same;
                for(auto id:item.infusions){installed.push_back({id,{},false});same.push_back({id,{}});}
                auto larger=same;larger.push_back({10,{}});
                using V=AlterEgo::InfusionMatchVerdict;
                const auto expected=item.infusions_observed?V::Matches:V::NotVerified;
                const auto actual=AlterEgo::CompareEquipmentInfusions(same,installed,item,false);
                assert(actual==expected);
                assert(AlterEgo::CompareEquipmentInfusions(larger,installed,item,false)==
                    (item.infusions_observed?V::Different:V::NotVerified));
                assert(AlterEgo::SocketEvidence::UpgradesComplete(item)==item.upgrades_observed);
                AlterEgo::BuildComparison comparison;comparison.SetCoverage(true,true);
                comparison.Add("Build","Known","a","a","a","a");
                comparison.AddVerdict("Infusions","Slot",actual==V::Matches?
                    AlterEgo::BuildComparison::Verdict::Match:AlterEgo::BuildComparison::Verdict::Unverified,"expected","observed");
                assert(AlterEgo::Recognize(comparison).Full()==item.infusions_observed);
                AlterEgo::Character source;source.active_equipment_tab=1;source.equipment={item};
                const auto noSockets=[](const auto&){return false;};
                using namespace AlterEgo::CaptureSource;
                assert(SocketCaptureFailure(source,1,{"infusions"},noSockets).empty()==item.infusions_observed);
                assert(SocketCaptureFailure(source,1,{"runes"},noSockets).empty()==item.upgrades_observed);
                assert(SocketCaptureFailure(source,1,{"armor"},noSockets).empty());
                AlterEgo::BuildGearSlot captured;
                AlterEgo::CaptureObservedInfusions(captured,item);
                assert(captured.infusion_ids==item.infusions);
                assert(captured.infusion_snapshot==item.infusions_observed);
                assert(AlterEgo::HasSlotInfusionData(captured)==
                    (item.infusions_observed||!item.infusions.empty()));
            }
        };
        assert(Cache::WriteCharacters(root,snapshot));
        auto read=Cache::ReadCharacters(root);assert(read);verify(*read);
        ch["data_refreshed"]=101;
        assert(Cache::WriteCharacters(root,J{{"last_updated",101},{"characters",J::array({ch})}},true));
        read=Cache::ReadCharacters(root);assert(read);verify(*read);
        auto invalid=ch;invalid["data_refreshed"]=102;invalid["equipment"][0]["upgrades_observed"]=2;
        assert(!Cache::WriteCharacters(root,J{{"last_updated",102},{"characters",J::array({invalid})}},true));
        assert(Cache::ReadCharacters(root)==read);
        // Overflow, negative and fractional socket IDs cannot become
        // different valid IDs through narrowing. Reject at write; isolate
        // malformed persisted collection while retaining other evidence.
        for(const J& bad:{J(INT64_C(4294967303)),J(-1),J(7.5)}){
            auto malformed=ch;malformed["data_refreshed"]=102;
            malformed["equipment"][1]["upgrades"]=J::array({bad});
            assert(!Cache::WriteCharacters(root,J{{"last_updated",102},{"characters",J::array({malformed})}},true));
            assert(Cache::ReadCharacters(root)==read);
        }
        {
            Cache::AccountCacheConnection db(AlterEgo::Storage::Paths(root).AccountCache().u8string(),DB::Connection::OpenMode::Existing);
            db.Exec("UPDATE character_equipment_values SET value=4294967303 WHERE equipment_ordinal=1 AND kind='upgrades' AND ordinal=0;");
            const auto projected=Cache::CharacterRows::Read(db);
            assert(projected);
            const auto& row=projected->at("characters")[0]["equipment"][1];
            assert(row.at("id")==42&&!row.contains("upgrades")&&!row.contains("upgrades_observed"));
            assert(row.at("infusions")==J::array({9})&&row.at("infusions_observed")==true);
            assert(db.Scalar("SELECT value FROM character_equipment_values WHERE equipment_ordinal=1 AND kind='upgrades' AND ordinal=0")==INT64_C(4294967303));
        }
        ch["data_refreshed"]=103;
        assert(Cache::WriteCharacters(root,J{{"last_updated",103},{"characters",J::array({ch})}},true));
        verify(*Cache::ReadCharacters(root));
        // An independently retained, binding-qualified source observation
        // can recover lost flags, unlike an arbitrary legacy positive list.
        {
            const auto recoveredRoot=(temp.dir/"character-socket-source-recovery").u8string();
            J old={{"name","Hero"},{"account_name","A"},{"data_refreshed",100},{"tabs_verified",100},
                {"equipment",J::array({
                    J{{"id",42},{"slot","Helm"},{"tab",1},{"upgrades",J::array({7,8})},{"infusions",J::array({9})}},
                    J{{"id",43},{"slot","Coat"},{"tab",1},{"upgrades",J::array({7})}},
                    J{{"id",44},{"slot","Gloves"},{"tab",1},{"upgrades",J::array({8})},{"upgrades_observed",false}},
                    J{{"id",45},{"slot","Boots"},{"tab",1}},
                    J{{"id",46},{"slot","Ring1"},{"tab",1},{"infusions",J::array({9})}},
                    J{{"id",47},{"slot","Ring2"},{"tab",1}}})}};
            assert(Cache::WriteCharacters(recoveredRoot,J{{"last_updated",100},{"characters",J::array({old})}}));
            Cache::AccountCacheConnection db(AlterEgo::Storage::Paths(recoveredRoot).AccountCache().u8string(),DB::Connection::OpenMode::Existing);
            db.Exec("INSERT INTO cache_character_identity_state VALUES('A',1);"
                "INSERT INTO cache_character_bindings VALUES('A','Hero',1,'2021-02-03T04:05:06Z','Warrior','Human',1)");
            const auto evidence=AlterEgo::CharacterIdentity::Normalize({"2021-02-03T04:05:06Z","Warrior","Human"});assert(evidence);
            const AlterEgo::CharacterIdentity::Address address{"A","Hero",{1,*evidence,1},1};
            const J raw=J::array({J{{"tab",1},{"is_active",true},{"equipment",J::array({
                J{{"id",42},{"slot","Helm"},{"upgrades",J::array({7,8})},{"infusions",J::array({9})}},
                J{{"id",43},{"slot","Coat"},{"upgrades",J::array({6})}},
                J{{"id",44},{"slot","Gloves"},{"upgrades",J::array({8})}},
                J{{"id",45},{"slot","Boots"},{"upgrades",J::array()}},
                J{{"id",46},{"slot","Ring1"},{"infusions",J::array()}},
                J{{"id",47},{"slot","Ring2"},{"infusions",nullptr}}})}}});
            const auto capture=[&](int64_t stamp,const J& payload){
                DB::Transaction tx(db);
                assert(Cache::PrivateObservations::StoreEquipment(db,address,true,stamp,
                    Cache::PrivateObservations::ProjectEquipment(payload,true)));
                tx.Commit();
            };
            capture(100000001,raw);
            const auto readRows=[&](){
                auto restored=Cache::CharacterRows::Read(db);assert(restored);
                assert(restored->at("characters")[0].at("tabs_verified")==100);
                return restored->at("characters")[0].at("equipment");
            };
            auto recovered=readRows();
            assert(recovered[0].value("upgrades_observed",false)&&recovered[0].value("infusions_observed",false));
            assert(!recovered[1].contains("upgrades_observed")); // different list
            assert(recovered[2].contains("upgrades_observed")&&!recovered[2].at("upgrades_observed").get<bool>());
            assert(recovered[3].value("upgrades_observed",false)&&!recovered[3].contains("upgrades")); // explicit source empty
            assert(!recovered[3].contains("infusions_observed")); // omitted source field is not evidence
            assert(!recovered[4].contains("infusions_observed")); // mismatched positive list
            assert(!recovered[5].contains("infusions_observed")); // explicit null is not an array
            EquipmentItem emptyRecovered;Codec::Decode(recovered[3],emptyRecovered);
            assert(AlterEgo::SocketEvidence::UpgradesComplete(emptyRecovered)&&emptyRecovered.upgrades.empty());
            // A malformed cached vector must not be erased before empty-source
            // corroboration; the invalid projection retains no marker.
            db.Exec("UPDATE character_equipment_values SET value=4294967303 WHERE equipment_ordinal=4 AND kind='infusions'");
            auto corrupt=readRows();
            assert(!corrupt[4].contains("infusions")&&!corrupt[4].contains("infusions_observed"));
            db.Exec("UPDATE character_equipment_values SET value=9 WHERE equipment_ordinal=4 AND kind='infusions'");
            EquipmentItem item;Codec::Decode(recovered[0],item);
            assert(AlterEgo::SocketEvidence::UpgradesComplete(item)&&AlterEgo::SocketEvidence::InfusionsComplete(item));
            assert(db.Scalar("SELECT count(*) FROM character_equipment WHERE upgrades_observed=1 OR infusions_observed=1")==0);
            auto duplicate=raw;
            duplicate[0]["equipment"].push_back(raw[0]["equipment"][0]);
            capture(100000002,duplicate);
            assert(!readRows()[0].contains("upgrades_observed"));
            capture(101000001,raw);
            assert(!readRows()[0].contains("upgrades_observed")); // different observation second
            db.Exec("UPDATE private_observation_snapshots SET observed_us=100000003,binding_revision=2 WHERE field='equipment_tabs'");
            assert(!readRows()[0].contains("upgrades_observed")); // different binding
        }
        // Historical positive IDs and absent arrays retain their evidence
        // without upgrading either to an observed complete collection.
        for(const int version:{9,10,11,12}){
            const auto legacyRoot=(temp.dir/("character-socket-evidence-v"+std::to_string(version))).u8string();
            const auto path=AlterEgo::Storage::Paths(legacyRoot).AccountCache();
            std::filesystem::create_directories(path.parent_path());
            {
                DB::Connection db(path.u8string(),DB::Connection::OpenMode::Create);
                DB::Migrate(db,AlterEgo::Storage::Rev1::AccountCacheApplicationId,version,Cache::UpgradeAccountCacheSchema);
                db.Exec("INSERT INTO character_snapshot VALUES(1,10);INSERT INTO character_rows(character_id,account_name,name) VALUES(1,'A','Old');"
                    "INSERT INTO character_equipment(character_id,ordinal,item_id,slot,tab) VALUES(1,0,42,'Helm',1);"
                    "INSERT INTO character_equipment_values VALUES(1,0,'upgrades',0,7)");
            }
            auto old=Cache::ReadCharacters(legacyRoot);assert(old);
            EquipmentItem item;Codec::Decode(old->at("characters")[0]["equipment"][0],item);
            assert(item.upgrades==std::vector<uint32_t>{7}&&item.infusions.empty());
            assert(!item.upgrades_observed&&!item.infusions_observed);
            assert(!AlterEgo::SocketEvidence::UpgradesComplete(item));
            assert(!AlterEgo::SocketEvidence::InfusionsComplete(item));
        }
    }
    {
        namespace Cache=AlterEgo::Cache;
        using J=Cache::CharacterRows::Json;
        const auto root=(temp.dir/"characters").u8string();
        {
            namespace M=AlterEgo::CharacterMeasurements;
            const auto measurementRoot=(temp.dir/"character-measurements").u8string();
            auto rows=M::EncodeCrafting({"Chef","Artificer"},{0,-1},{false,true});
            J character={{"name","Measurements"},{"account_name","A.B"},{"age",0},{"deaths",0},
                {"crafting_cached",false},{"crafting",rows}};
            assert(Cache::WriteCharacters(measurementRoot,J{{"last_updated",100},{"characters",J::array({character})}}));
            auto restored=Cache::ReadCharacters(measurementRoot)->at("characters")[0];
            assert(M::Read(restored,"age")==0&&M::Read(restored,"deaths")==0);
            auto crafting=M::DecodeCrafting(restored.at("crafting"));
            assert(!crafting.complete&&crafting.rows[0].discipline=="Artificer"&&!crafting.rows[0].rating&&crafting.rows[1].rating==0&&!crafting.rows[1].active);
            character.erase("age");character["deaths"]=2;
            assert(Cache::WriteCharacters(measurementRoot,J{{"last_updated",101},{"characters",J::array({character})}},true));
            restored=Cache::ReadCharacters(measurementRoot)->at("characters")[0];
            assert(!M::Read(restored,"age")&&M::Read(restored,"deaths")==2);
        }
        const AlterEgo::Storage::Paths paths(root);
        J bt={{"tab",1},{"is_active",true},{"name","Build"},{"profession","Ranger"},
            {"pets",{1,2,3,4}},{"legends",{"a","b","c","d"}},{"weapons",{5,6}},
            {"specializations",J::array({{{"id",1},{"traits",{1,2,3}}},{{"id",2},{"traits",{3,2,1}}},{{"id",3},{"traits",{2,1,3}}}})},
            {"skills",{{"heal",10},{"utilities",{11,12,13}},{"elite",14}}}};
        J eq={{"id",42},{"slot","Helm"},{"tab",2},{"binding","Character"},{"bound_to","Hero"},
            {"upgrades",{3,4}},{"infusions",{9,8,7}},{"dyes",{0,22}},{"attributes",{{"Power",123}}}};
        J tool={{"id",43},{"slot","Pick"},{"tab",0},{"charges",0},{"upgrades",{55}}};
        J lure={{"id",44},{"slot","FishingLure"},{"tab",0},{"charges",17}};
        J ch={{"name","Hero"},{"account_name","A.B"},{"data_refreshed",99},{"crafting_cached",true},
            {"crafting",J::array({{{"discipline","Chef"},{"rating",400},{"active",false}}})},
            {"equipment",J::array({eq,tool,lure})},{"build_tabs",J::array({bt})},{"equipment_tab_names",{{"2","Gear"}}}};
        J other=ch;other["account_name"]="A_B";
        J unknown=ch;unknown.erase("account_name");unknown["build_tabs"][0].erase("pets");unknown["build_tabs"][0].erase("legends");unknown["build_tabs"][0].erase("weapons");
        J data={{"last_updated",100},{"characters",J::array({ch,other,unknown})}};
        std::filesystem::create_directories(paths.base);
        auto legacyData=data;legacyData["characters"][0]["heropoints"]={"0-29","0-10"};
        AlterEgo::Storage::WriteMigrationBytes(paths.base/"characters.json",legacyData.dump());
        assert(!Cache::ReadCharacters(root));
        assert(paths.AccountCache().filename()=="private.db");
        std::filesystem::create_directories(paths.CacheDirectory());
        AlterEgo::Storage::WriteMigrationBytes(paths.CacheDirectory()/"account.db","previous cache");
        assert(AlterEgo::Storage::ReadMigrationBytes(paths.CacheDirectory()/"account.db")=="previous cache");
        assert(!Cache::ReadCharacters(root));
        assert(AlterEgo::Storage::ReadMigrationBytes(paths.base/"characters.json")==legacyData.dump());
        assert(Cache::WriteCharacters(root,legacyData));
        auto read=Cache::ReadCharacters(root);assert(read&&read->at("characters").size()==3);
        assert(!read->at("characters")[0].contains("heropoints"));
        assert(read->at("characters")[0]==ch);
        assert(!read->at("characters")[0].contains("core_verified")); // old aggregate is not per-scope evidence
        assert(!read->at("characters")[0]["equipment"][0].contains("charges"));
        assert(read->at("characters")[0]["equipment"][1]["charges"]==0);
        assert(read->at("characters")[0]["equipment"][2]["charges"]==17);
        struct ToolRow {int id;std::string slot;int tab;};
        const std::vector<ToolRow> tools{{1,"Pick",2},{2,"Pick",0},{3,"Axe",3},{4,"Sickle",2}};
        assert(AlterEgo::CharacterTools::Find(tools,"Pick",2)->id==2);
        assert(!AlterEgo::CharacterTools::Find(tools,"Axe",2));
        assert(AlterEgo::CharacterTools::Find(tools,"Sickle",2)->id==4);
        assert(!AlterEgo::CharacterTools::Find(tools,"Helm",2));
        assert(read->at("characters")[1]==other);
        assert(read->at("characters")[2].at("account_name")=="");
        assert(!read->at("characters")[2]["build_tabs"][0].contains("pets"));
        assert(!read->at("characters")[2]["build_tabs"][0].contains("weapons"));
        auto bad=data;bad["characters"].push_back(ch);
        assert(!Cache::WriteCharacters(root,bad));assert(Cache::ReadCharacters(root)==read);
        auto stale=data;stale["last_updated"]=99;
        assert(!Cache::WriteCharacters(root,stale));assert(Cache::ReadCharacters(root)==read);
        auto updated=data;updated["last_updated"]=101;updated["characters"][0]["equipment"][0]["infusions"]={99};
        // Existing typed cache columns must preserve the reserved explicit
        // empty marker distinctly from legacy empty strings and raw IDs.
        const std::string emptyLegend="\x01" "AE_EMPTY_LEGEND";
        updated["characters"][0]["build_tabs"][0]["legends"]=J::array({"Legend2",emptyLegend,"","LegendFuture"});
        assert(Cache::WriteCharacters(root,updated));
        assert(Cache::ReadCharacters(root)->at("characters")[0]["build_tabs"][0]["legends"]==updated["characters"][0]["build_tabs"][0]["legends"]);
        assert(Cache::ReadCharacters(root)->at("characters")[0]["equipment"][0]["infusions"]==J::array({99}));
        Cache::AccountCacheConnection db(paths.AccountCache().u8string(),DB::Connection::OpenMode::Existing);
        // Round-trip null/zero through the actual typed cache schema.
        {
            DB::Transaction tx(db);
            auto skinEvidence=ch;skinEvidence["data_refreshed"]=102;
            skinEvidence["equipment"][0]["skin"]=nullptr;skinEvidence["equipment"][1]["skin"]=0;
            Cache::CharacterRows::Store(db,J{{"last_updated",102},{"characters",J::array({skinEvidence})}},true);
            const auto restoredCache=Cache::CharacterRows::Read(db);
            assert(restoredCache);
            const auto restored=restoredCache->at("characters")[0].at("equipment");
            assert(!AlterEgo::DyeChannels::RetrievedSkin(restored[0],false));
            assert(AlterEgo::DyeChannels::RetrievedSkin(restored[1],false)==0u);
        }
        assert(db.Scalar("SELECT count(*) FROM character_rows")==3);
        const auto beforeIncrement=Cache::ReadCharacters(root);
        auto one=ch;one["data_refreshed"]=102;one["equipment"][0]["infusions"]={77};
        one["core_verified"]=100;one["tabs_verified"]=102;one["physical_verified"]=101;
        one["equipment"][1]["physical_supplement"]=true;
        J change={{"last_updated",102},{"characters",J::array({one})}};
        assert(Cache::HasCharacterSnapshot(root)==std::optional<bool>(true));
        assert(Cache::WriteCharacters(root,change,true));
        auto afterIncrement=Cache::ReadCharacters(root);
        assert(afterIncrement->at("characters")[0]==one);
        assert(!afterIncrement->at("characters")[0].contains("builds_verified"));
        assert(afterIncrement->at("characters")[0]["equipment"][1]["physical_supplement"]==true);
        assert(afterIncrement->at("characters")[1]==beforeIncrement->at("characters")[1]);
        assert(afterIncrement->at("characters")[2]==beforeIncrement->at("characters")[2]);
        assert(!Cache::WriteCharacters(root,J{{"last_updated",103},{"characters",J::array({ch})}},true));
        assert(Cache::ReadCharacters(root)==afterIncrement);
        auto malformed=one;malformed["data_refreshed"]=103;malformed["equipment"][0]["infusions"]="invalid";
        assert(!Cache::WriteCharacters(root,J{{"last_updated",103},{"characters",J::array({malformed})}},true));
        assert(Cache::ReadCharacters(root)==afterIncrement);
        auto invalidScope=one;invalidScope["data_refreshed"]=103;invalidScope["core_verified"]=-1;
        assert(!Cache::WriteCharacters(root,J{{"last_updated",103},{"characters",J::array({invalidScope})}},true));
        assert(Cache::ReadCharacters(root)==afterIncrement);
        // Fault injection after the prior character snapshot exists:
        // failed storage must preserve both the old rows and scope clocks.
        // Inject on an already validated connection so strict schema
        // preflight cannot turn this into a mere open-rejection test.
        db.Exec("CREATE TEMP TRIGGER reject_character_write BEFORE INSERT ON main.character_equipment BEGIN SELECT RAISE(ABORT,'test rollback'); END");
        auto interrupted=one;interrupted["data_refreshed"]=103;interrupted["tabs_verified"]=103;
        interrupted["equipment"][0]["infusions"]={66};
        bool writeRolledBack=false;
        try{
            DB::Transaction tx(db);
            Cache::CharacterRows::Store(db,J{{"last_updated",103},{"characters",J::array({interrupted})}},true);
            tx.Commit();
        }catch(const DB::Error& e){writeRolledBack=std::string(e.what()).find("test rollback")!=std::string::npos;}
        assert(writeRolledBack);
        assert(Cache::CharacterRows::Read(db)==afterIncrement);
        assert(Cache::ReadCharacters(root)==afterIncrement);
        db.Exec("DROP TRIGGER temp.reject_character_write");
        auto newChar=one;newChar["name"]="New Hero";
        assert(Cache::WriteCharacters(root,J{{"last_updated",103},{"characters",J::array({newChar})}},true));
        const auto beforeDelete=Cache::ReadCharacters(root);
        assert(beforeDelete->at("characters").size()==4);
        // Abort mid-transaction: neither account may be partially removed.
        db.Exec("CREATE TEMP TRIGGER reject_roster_delete BEFORE DELETE ON main.character_rows WHEN OLD.account_name='A_B' BEGIN SELECT RAISE(ABORT,'test rollback'); END");
        bool deleteRolledBack=false;
        try{
            DB::Transaction tx(db);
            assert(Cache::CharacterRows::DeleteAbsent(db,{{"A.B",{"New Hero"}},{"A_B",{}}}));
            tx.Commit();
        }catch(const DB::Error& e){deleteRolledBack=std::string(e.what()).find("test rollback")!=std::string::npos;}
        assert(deleteRolledBack);
        assert(Cache::CharacterRows::Read(db)==beforeDelete);
        assert(Cache::ReadCharacters(root)==beforeDelete);
        db.Exec("DROP TRIGGER temp.reject_roster_delete");
        assert(Cache::DeleteAbsentCharacters(root,{{"A.B",{"New Hero"}},{"",{}}}));
        const auto afterDelete=Cache::ReadCharacters(root);
        assert(afterDelete->at("characters").size()==3);
        assert(afterDelete->at("characters")[0]==beforeDelete->at("characters")[1]);
        assert(afterDelete->at("characters")[1]==beforeDelete->at("characters")[2]);
        assert(afterDelete->at("characters")[2]==beforeDelete->at("characters")[3]);
        assert(db.Scalar("SELECT count(*) FROM character_rows WHERE character_id=1")==0);
        assert(db.Scalar("SELECT count(*) FROM character_equipment WHERE character_id=1")==0);
        assert(db.Scalar("SELECT count(*) FROM character_rows WHERE character_id=4")==1);
        assert(Cache::DeleteAbsentCharacters(root,{{"A.B",{"New Hero"}}}));
        assert(Cache::ReadCharacters(root)==afterDelete);
        db.Verify();
    }
    {
        namespace Cache=AlterEgo::Cache;
        using D=Cache::CompletionDataset;
        using J=Cache::CompletionRows::Json;
        const auto root=(temp.dir/"completion").u8string();
        const AlterEgo::Storage::Paths paths(root);
        std::filesystem::create_directories(paths.base);
        J clear={{"id",9125},{"name","Strikes"},{"tier","Weekly"},{"done",false},{"current",1},{"max",3},
            {"bitNames",{"Bears","Old Lion's Court","Other"}},{"bitDone",{1,0,0}}};
        J clears={{"account","A.B"},{"fetch_time",100},{"dailyFractals",J::array()},
            {"dailyBounties",J::array()},{"weeklyWings",J::array()},{"weeklyStrikes",clear}};
        AlterEgo::Storage::WriteMigrationBytes(paths.base/"clears_cache_A_B.json",clears.dump());
        assert(!Cache::ReadCompletion(root,D::Clears,"A_B"));
        assert(!Cache::HasCompletion(root,D::Clears,"A_B"));
        assert(!Cache::ReadCompletion(root,D::Clears,"A.B"));
        assert(AlterEgo::Storage::ReadMigrationBytes(paths.base/"clears_cache_A_B.json")==clears.dump());
        assert(Cache::WriteCompletion(root,D::Clears,"A.B",clears));
        assert(Cache::ReadCompletion(root,D::Clears,"A.B")==clears);
        auto other=clears;other["account"]="A_B";other["weeklyStrikes"]["bitDone"]={0,1,0};
        assert(Cache::WriteCompletion(root,D::Clears,"A_B",other));
        assert(Cache::ReadCompletion(root,D::Clears,"A.B")==clears);
        assert(Cache::ReadCompletion(root,D::Clears,"A_B")==other);
        auto stale=clears;stale["fetch_time"]=99;
        assert(!Cache::WriteCompletion(root,D::Clears,"A.B",stale));
        auto bad=clears;bad["fetch_time"]=101;bad["weeklyStrikes"]["bitDone"]={2};
        assert(!Cache::WriteCompletion(root,D::Clears,"A.B",bad));
        assert(Cache::ReadCompletion(root,D::Clears,"A.B")==clears);
        J period={{"meta_progress_current",1},{"meta_progress_complete",6},{"meta_reward_astral",450},
            {"meta_reward_claimed",false},{"objectives",J::array({{{"id",42},{"title","Weekly boss"},{"track","PvE"},
                {"acclaim",50},{"progress_current",1},{"progress_complete",1},{"claimed",true}}})}};
        J vault={{"fetch_time",200},{"season_end",300},{"daily",period},{"weekly",period},{"special",period}};
        AlterEgo::Storage::WriteMigrationBytes(paths.base/"vault_cache.json",vault.dump());
        assert(!Cache::ReadCompletion(root,D::Vault,"A.B"));
        assert(AlterEgo::Storage::ReadMigrationBytes(paths.base/"vault_cache.json")==vault.dump());
        vault["account"]="A.B";
        for(const char* section:{"daily","weekly","special"})vault[section]["fetched_at"]=200;
        assert(Cache::WriteCompletion(root,D::Vault,"A.B",vault));
        assert(Cache::ReadCompletion(root,D::Vault,"A.B")==vault);
        assert(Cache::HasCompletion(root,D::Vault,"A.B"));
        assert(!Cache::HasCompletion(root,D::Vault,"A_B"));
        auto reset=vault;reset["fetch_time"]=201;reset["weekly"]["fetched_at"]=201;reset["weekly"]["objectives"][0]["claimed"]=false;
        reset["weekly"]["objectives"][0]["progress_current"]=0;
        assert(Cache::WriteCompletion(root,D::Vault,"A.B",reset));
        assert(Cache::ReadCompletion(root,D::Vault,"A.B")==reset);
        assert(!Cache::WriteCompletion(root,D::Vault,"A.B",vault));
        assert(!Cache::WriteCompletion(root,D::Vault,"A_B",vault));
        Cache::AccountCacheConnection db(paths.AccountCache().u8string(),DB::Connection::OpenMode::Existing);db.Verify();
        assert(db.Scalar("SELECT count(*) FROM clears_snapshots")==2);
        // A partial current-day commit must not relabel a failed prior section.
        J partial={{"account","A.B"},{"dailyFractals",J::array({clear})},{"section_stamps",{{"dailyFractals",300}}}};
        assert(Cache::WriteClearsSections(root,"A.B",partial));
        auto merged=Cache::ReadCompletion(root,D::Clears,"A.B");
        assert(merged&&merged->at("section_stamps").at("dailyFractals")==300&&merged->at("section_stamps").at("weeklyStrikes")==100);
        J independent={{"account","A.B"},{"weeklyStrikes",clear},{"section_stamps",{{"weeklyStrikes",250}}}};
        assert(Cache::WriteClearsSections(root,"A.B",independent));
        auto both=Cache::ReadCompletion(root,D::Clears,"A.B");
        assert(both->at("fetch_time")==300&&both->at("section_stamps").at("weeklyStrikes")==250);
        independent["section_stamps"]["weeklyStrikes"]=249;independent["weeklyStrikes"]["name"]="stale";
        assert(Cache::WriteClearsSections(root,"A.B",independent));
        assert(Cache::ReadCompletion(root,D::Clears,"A.B")==both);
        partial["section_stamps"]["dailyFractals"]=301;partial["dailyFractals"]=J::array();
        assert(!Cache::WriteClearsSections(root,"A.B",partial));
        assert(Cache::ReadCompletion(root,D::Clears,"A.B")==both);
        assert(db.Scalar("SELECT count(*) FROM vault_snapshots")==1);
    }
    {
        // Exercise the actual runtime adapters together, after all isolated
        // direct schema fixtures: closing the runtime must not reopen SQL.
        namespace C=AlterEgo::Cache;
        namespace N=AlterEgo::NativeInventory;
        Scratch scratch;
        const auto root=scratch.dir.u8string();
        const AlterEgo::Storage::Paths paths(root);
        auto& owner=C::AccountCacheOwner();
        auto& publicOwner=C::PublicCacheOwner();
        assert(owner.Start(paths.AccountCache()));
        assert(publicOwner.Start(paths.PublicCache()));
        assert(!C::ReadAchievements(root,"A")&&!std::filesystem::exists(paths.AccountCache()));
        C::AchievementSnapshot progress;progress.fetchedAt=100;
        assert(C::WriteAchievements(root,"A",progress));
        C::OwnershipSnapshot owned;owned.fetchedAt=101;owned.ids={7,9};
        assert(C::WriteOwnership(root,"A",owned));
        assert(N::StoreRoster(root,"A",{"Character"},102));
        std::thread caller([&]{
            assert(C::ReadAchievements(root,"A")->fetchedAt==100);
            assert(C::ReadOwnership(root,"A")->ids==owned.ids);
            assert(N::ReadRoster(root,"A")->count("Character")==1);
            const auto inventory=N::Read(root);
            assert(inventory.rosters.at("A").count("Character")==1);
            assert(!std::filesystem::exists(paths.PublicCache()));
        });caller.join();
        assert(!C::ReadAchievements(root,"B")&&!C::ReadOwnership(root,"B"));
        // Real public adapters share one connection independently of private evidence.
        const auto stamp=C::ReferenceSnapshotTime();
        assert(C::WriteVaultSeason(root,{100,200}));
        nlohmann::json accepted;
        assert(C::WriteItemObservations(root,nlohmann::json::array({{{"id",7},{"name","Test item"},{"type","CraftingMaterial"},{"flags",nlohmann::json::array()}}}),stamp,accepted));
        N::StoreCurrencies(root,nlohmann::json::array({{{"id",1},{"name","Test currency"},{"order",1}}}),stamp);
        N::Slot slot;slot.account="A";slot.scope="Bank";slot.position="0";slot.id=7;slot.count=3;
        const std::vector<N::Slot> stock{slot};
        assert(N::Record(root,{"A","Bank","","Ready",103,103},&stock));
        auto before=N::Read(root);
        assert(before.rows.size()==1&&before.rows.front().name=="Test item"&&before.rows.front().slot.count==3);
        assert(before.publicGeneration==C::InventoryPublicGeneration());
        assert(!before.NeedsLocalProjection(C::InventoryPublicGeneration()));
        // Unrelated public writes do not invalidate Inventory definitions.
        assert(C::WriteVaultSeason(root,{101,201}));
        assert(before.publicGeneration==C::InventoryPublicGeneration());
        // A real metadata writer (not an authenticated refresh) advances
        // generation; re-enrichment preserves exact private quantities/stamps.
        assert(C::WriteItemObservations(root,nlohmann::json::array({{{"id",7},{"name","New item name"},{"type","CraftingMaterial"},{"flags",nlohmann::json::array()}}}),C::ReferenceSnapshotTime(),accepted));
        assert(before.publicGeneration!=C::InventoryPublicGeneration());
        N::ReadForPublication(root,[&](N::Projection current){
            assert(current.publicGeneration==C::InventoryPublicGeneration());
            assert(current.rows.size()==1&&current.rows.front().name=="New item name");
            assert(current.rows.front().slot.count==3&&current.rows.front().captured==103);
        });
        // An interrupted write may invalidate, but never publish uncommitted metadata.
        {
            std::lock_guard<std::mutex> lock(C::PublicCacheMutex());
            C::WithPublicCache(paths.PublicCache(),DB::Connection::OpenMode::Existing,[](DB::Connection& db){
                DB::Transaction tx(db);db.Exec("UPDATE reference_items SET name='Not committed' WHERE id=7");
            });
        }
        assert(N::Read(root).rows.front().name=="New item name");
        {
            std::lock_guard<std::mutex> lock(C::PublicCacheMutex());
            C::WithPublicCache(paths.PublicCache(),DB::Connection::OpenMode::Existing,[](DB::Connection& db){
                db.Exec("UPDATE reference_items SET details='invalid JSON' WHERE id=7");
            });
        }
        auto malformed=N::Read(root);
        assert(!malformed.metadataError.empty()&&malformed.rows.front().slot.count==3&&!malformed.metadata.at(7).complete);
        {
            std::lock_guard<std::mutex> lock(C::PublicCacheMutex());
            C::WithPublicCache(paths.PublicCache(),DB::Connection::OpenMode::Existing,[](DB::Connection& db){
                db.Exec("UPDATE reference_items SET details=NULL WHERE id=7");
            });
        }
        assert(N::Read(root).metadataError.empty());
        const auto publicThread=C::WithPublicCache(paths.PublicCache(),DB::Connection::OpenMode::Existing,[](DB::Connection& db){
            assert(db.Scalar("PRAGMA synchronous")==1);
            return std::this_thread::get_id();
        });
        const auto privateThread=C::WithAccountCache(paths.AccountCache(),DB::Connection::OpenMode::Existing,[](DB::Connection& db){assert(db.Scalar("PRAGMA synchronous")==1);return std::this_thread::get_id();});
        namespace W=AlterEgo::WikiEvents;
        namespace G=AlterEgo::Geography;
        auto& wikiOwner=C::WikiCacheOwner();
        assert(wikiOwner.Start(paths.WikiCache()));
        auto first=W::LoadBest(root);
        auto next=first;
        auto& phase=next.evidence.at("Fire Elemental");
        phase.chatlink="[&BEcAAAA=]";phase.location=71;phase.geography.reset();
        assert(!W::QualifyFromArenaNet(root,next)&&phase.location==71);
        C::WithPublicCache(paths.PublicCache(),DB::Connection::OpenMode::Existing,[](auto& db){
            const G::Scope scope{"floor_map",1,-1,5,91};
            auto data=nlohmann::json::parse(R"({"id":91,"name":"Map","points_of_interest":{"71":{"id":71,"type":"waypoint","name":"Waypoint","coord":[1,2],"chat_link":"[&BEcAAAA=]"}}})");
            DB::Transaction tx(db);assert(G::Store(db,scope,G::Normalize(scope,data),1000));tx.Commit();
        });
        assert(W::QualifyFromArenaNet(root,next)&&phase.geography->map==91&&phase.geography->observedUs==1000);
        assert(phase.verified==first.evidence.at("Fire Elemental").verified);
        auto wikiThread=C::Wiki::WithDb(root,[&](auto& db){
            assert(db.Scalar("PRAGMA synchronous")==1&&db.Scalar("PRAGMA user_version")==1);
            assert(db.Scalar("PRAGMA application_id")==AlterEgo::Storage::Rev1::WikiApplicationId);
            DB::Transaction tx(db);W::Store(db,next);tx.Commit();
            return std::this_thread::get_id();
        });
        assert(wikiThread!=publicThread&&wikiThread!=privateThread&&wikiThread!=std::this_thread::get_id());
        assert(wikiOwner.Close());
        bool wikiClosed=false;try{W::LoadBest(root);}catch(const DB::Error&){wikiClosed=true;}
        assert(wikiClosed&&wikiOwner.Start(paths.WikiCache()));
        assert(C::Wiki::WithDb(root,[](auto& db){return W::Read(db);}).evidence.at("Fire Elemental").geography==phase.geography);
        assert(wikiOwner.Close());
        assert(publicThread!=privateThread&&publicThread!=std::this_thread::get_id());
        // Simulate external SQLite writers: active runtime owners must
        // continue reading their last committed WAL snapshots without
        // contending for the writer reservation. Never publish uncommitted data.
        {
            DB::Connection writer(paths.AccountCache().u8string(),DB::Connection::OpenMode::Existing,
                std::nullopt,DB::Connection::JournalMode::Wal);
            DB::Transaction tx(writer);
            writer.Exec("UPDATE achievement_snapshots SET fetched_at=999 WHERE account='A'; DELETE FROM owned_skins WHERE account='A'");
            assert(C::ReadAchievements(root,"A")->fetchedAt==100);
            assert(C::ReadOwnership(root,"A")->ids==owned.ids);
            assert(N::ReadRoster(root,"A")->count("Character")==1);
        }
        {
            DB::Connection writer(paths.PublicCache().u8string(),DB::Connection::OpenMode::Existing,
                std::nullopt,DB::Connection::JournalMode::Wal);
            DB::Transaction tx(writer);
            writer.Exec("UPDATE reference_items SET name='Uncommitted' WHERE id=7");
            const auto rows=C::ReadItems(root,C::ItemDataset::Details);
            assert(rows&&rows->is_array());
            const auto found=std::find_if(rows->begin(),rows->end(),[](const auto& row){return row.at("id")==7;});
            assert(found!=rows->end()&&found->at("name")=="New item name");
            assert(N::Read(root).rows.front().name=="New item name");
        }
        std::thread publicCaller([&]{
            assert(C::ReadVaultSeason(root)->end==201);
            assert(C::MissingInventoryItemMetadata(root,{7}).empty());
            assert(!N::MissingCurrencyDefinitions(root,{1}));
            assert(C::WithPublicCache(paths.PublicCache(),DB::Connection::OpenMode::Existing,[](DB::Connection&){return std::this_thread::get_id();})==publicThread);
            assert(N::Read(root).rosters.at("A").count("Character")==1);
        });publicCaller.join();
        assert(publicOwner.Close());
        // With the ArenaNet owner closed the last Wiki observation remains usable.
        assert(wikiOwner.Start(paths.WikiCache()));
        auto offline=W::LoadBest(root);
        assert(offline.timers==next.timers&&offline.verified==next.verified);
        assert(offline.evidence.at("Fire Elemental").geography==phase.geography);
        assert(wikiOwner.Close());
        bool publicClosed=false;
        try{(void)C::ReadVaultSeason(root);}catch(...){publicClosed=true;}
        assert(publicClosed);
        const auto privateOnly=N::Read(root);
        assert(!privateOnly.metadataError.empty()&&privateOnly.rosters.at("A").count("Character")==1);
        // A transient read failure must not acknowledge the current token.
        assert(privateOnly.publicReadFailed&&privateOnly.NeedsLocalProjection(C::InventoryPublicGeneration()));
        assert(!N::ReadRoster(root,"A",privateOnly.rosterStamps.at("A")+1));
        assert(N::ReadRoster(root,"A",privateOnly.rosterStamps.at("A"))->count("Character")==1);
        assert(privateOnly.rows.front().slot.count==3&&privateOnly.rows.front().name.empty()&&privateOnly.metadata.empty());
        assert(publicOwner.Start(paths.PublicCache()));
        assert(C::ReadVaultSeason(root)->end==201);
        auto recovered=N::Read(root);
        assert(recovered.metadataError.empty()&&recovered.rows.front().name=="New item name"&&recovered.rows.front().captured==103);
        assert(!recovered.NeedsLocalProjection(C::InventoryPublicGeneration()));
        assert(C::MissingInventoryItemMetadata(root,{7}).empty());
        assert(publicOwner.Close());
        assert(owner.Close());
        bool closed=false;
        try{(void)C::WriteAchievements(root,"B",progress);}catch(...){closed=true;}
        assert(closed);
        assert(owner.Start(paths.AccountCache()));
        assert(C::ReadAchievements(root,"A")->fetchedAt==100);
        assert(!C::ReadAchievements(root,"B"));
        assert(C::ReadOwnership(root,"A")->ids==owned.ids);
        assert(owner.Close());
    }
    {
        // Persistent registry, actual link compensation and projection edits.
        namespace I=AlterEgo::CharacterIdentity;
        Scratch scratch;
        const auto path=AlterEgo::Storage::Paths(scratch.dir.u8string()).Accounts();
        auto& owner=I::RegistryOwner();
        assert(owner.Start(path));
        assert(!std::filesystem::exists(path));
        std::filesystem::create_directories(path.parent_path());
        using M=DB::Connection::OpenMode;
        std::string credential;
        auto thread=I::WithRegistry(path,M::Create,[&](DB::Connection& db){
            assert(db.Scalar("PRAGMA synchronous")==2);
            assert(!I::CommitAccountLink(db,"A","Account","Label","[]",[]{return false;},[]{assert(false);return false;}));
            assert(db.Scalar("SELECT count(*) FROM accounts")==0);
            assert(I::CommitAccountLink(db,"A","Account","Label","[]",[&]{credential="first";return true;},[]{assert(false);return false;}));
            // Fixture-only deferred constraint causes a failure at COMMIT.
            db.Exec("CREATE TABLE test_fault(id TEXT REFERENCES accounts(id) DEFERRABLE INITIALLY DEFERRED)");
            return std::this_thread::get_id();
        });
        assert(thread!=std::this_thread::get_id()&&credential=="first");
        bool compensated=false,failed=false;
        try{I::WithRegistry(path,M::Existing,[&](DB::Connection& db){
            I::CommitAccountLink(db,"A","Changed","Label","[]",[&]{
                db.Exec("INSERT INTO test_fault VALUES('missing')");
                credential="second";return true;
            },[&]{credential="first";compensated=true;return true;});
        });}catch(...){failed=true;}
        assert(failed&&compensated&&credential=="first");
        assert(I::WithRegistry(path,M::Existing,[](DB::Connection& db){return I::PendingCredentialLinks(db).empty();}));
        bool compensationFailed=false;
        try{I::WithRegistry(path,M::Existing,[&](DB::Connection& db){
            I::CommitAccountLink(db,"A","Changed","Label","[]",[&]{
                db.Exec("INSERT INTO test_fault VALUES('missing')");credential="second";return true;
            },[]{return false;});
        });}catch(const I::CredentialCompensationFailed&){compensationFailed=true;}
        assert(compensationFailed&&credential=="second");
        assert(I::WithRegistry(path,M::Existing,[](DB::Connection& db){
            return db.Scalar("SELECT count(*) FROM accounts WHERE name='Account'")==1&&db.Scalar("SELECT count(*) FROM test_fault")==0;
        }));
        assert(I::WithRegistry(path,M::Existing,[](DB::Connection& db){return I::PendingCredentialLinks(db)==std::set<std::string>{"A"};}));
        assert(owner.Close()&&owner.Start(path));
        assert(I::WithRegistry(path,M::Existing,[](DB::Connection& db){return I::PendingCredentialLinks(db)==std::set<std::string>{"A"};}));
        // A failed repair must not clear the pre-existing durable intent.
        assert(!I::WithRegistry(path,M::Existing,[&](DB::Connection& db){
            return I::CommitAccountLink(db,"A","Account","Label","[]",[]{return false;},[]{assert(false);return false;});
        }));
        assert(I::WithRegistry(path,M::Existing,[](DB::Connection& db){return I::PendingCredentialLinks(db).count("A")==1;}));
        assert(I::WithRegistry(path,M::Existing,[&](DB::Connection& db){
            return I::CommitAccountLink(db,"A","Account","Label","[]",[&]{credential="first";return true;},[]{assert(false);return false;});
        }));
        assert(I::WithRegistry(path,M::Existing,[](DB::Connection& db){return I::PendingCredentialLinks(db).empty();}));
        // Simulate interruption after writing intent and before SQL registry publication.
        I::WithRegistry(path,M::Existing,[](DB::Connection& db){db.Exec("INSERT INTO credential_link_pending VALUES('A')");});
        assert(owner.Close()&&owner.Start(path));
        assert(I::WithRegistry(path,M::Existing,[](DB::Connection& db){
            return I::PendingCredentialLinks(db).count("A")==1&&db.Scalar("SELECT count(*) FROM accounts WHERE name='Account'")==1;
        }));
        thread=I::WithRegistry(path,M::Existing,[](DB::Connection& db){I::ClearCredentialLink(db,"A");return std::this_thread::get_id();});
        std::thread caller([&]{
            const auto next=I::EditRegistryProjection(path,M::Existing,
                [](DB::Connection& db){db.Exec("UPDATE accounts SET label='updated' WHERE id='A'");return true;},
                [](DB::Connection& db){return db.Scalar("SELECT count(*) FROM accounts WHERE label='updated' AND name='Account'");});
            assert(next&&*next==1);
            const auto rejected=I::EditRegistryProjection(path,M::Existing,
                [](DB::Connection& db){db.Exec("DELETE FROM accounts");return false;},
                [](DB::Connection& db){return db.Scalar("SELECT count(*) FROM accounts");});
            assert(!rejected);
            assert(I::WithRegistry(path,M::Existing,[&](DB::Connection& db){
                assert(db.Scalar("SELECT count(*) FROM accounts")==1);
                assert(db.Scalar("SELECT count(*) FROM test_fault")==0);
                db.Exec("DROP TABLE test_fault");
                return std::this_thread::get_id();
            })==thread);
        });caller.join();
        {I::RegistryConnection reader(path.u8string(),M::ReadOnly);
         assert(reader.Scalar("SELECT count(*) FROM accounts WHERE label='updated'")==1);}
        assert(owner.Close());
        bool closed=false;
        try{I::WithRegistry(path,M::Existing,[](DB::Connection& db){return db.Scalar("SELECT count(*) FROM accounts");});}catch(...){closed=true;}
        assert(closed&&owner.Start(path));
        assert(I::WithRegistry(path,M::Existing,[](DB::Connection& db){return db.Scalar("SELECT count(*) FROM accounts WHERE label='updated'");})==1);
        assert(owner.Close());
    }
    {
        namespace S=AlterEgo::Settings;
        Scratch scratch;const auto root=scratch.dir.u8string();const auto path=AlterEgo::Storage::Paths(root).Settings();
        assert(S::Owner().Start(path));
        assert(!S::Load(root,"settings.json")&&!std::filesystem::exists(path));
        const nlohmann::json prefs={{"show_age",true},{"auto_refresh_datasets",uint32_t(7)},{"wallet_pins",{7,9}},
            {"font",{{"px",17.25},{"path","font.ttf"},{"future","opaque"}}},{"future_field",{{"a",1}}}};
        S::Save(root,"settings.json",prefs);
        assert(S::Load(root,"settings.json")==prefs);
        assert(S::Load(root,"settings.json")->at("auto_refresh_datasets").is_number_unsigned());
        S::Save(root,"settings.json",{{"show_age",false},{"font",{{"px",19.5}}},{"inventory_presentation",2},{"inventory_wallet_alphabetical",true},{"inventory_combine_bags",true},{"inventory_combine_bank",false}});
        // Round-trip the actual typed settings owner with normalized dashboard
        // preferences while retaining unrelated and unknown fields.
        namespace D=AlterEgo::StatisticsDashboard;
        auto dashboard=D::Preferences::Restore({7,4,7,999},AlterEgo::Statistics::AllSections,1<<8,1<<7,false);
        dashboard.SetExpanded(4,false);
        auto updated=*S::Load(root,"settings.json");
        updated["statistics_card_order"]=dashboard.order;
        updated["statistics_expanded"]=dashboard.expanded;
        updated["statistics_card_hidden"]=dashboard.hidden;
        updated["statistics_card_full"]=dashboard.full;
        AlterEgo::DashboardGrid::Core mosaic;
        assert(D::InitialMosaic(mosaic,dashboard));
        const auto raw=D::EncodeMosaic(mosaic.PreferredLayouts());
        assert(D::DecodeMosaic(raw));
        // Earlier reader opens the legacy preferences before migration.
        namespace L=AlterEgo::LegacyMosaicSettings;
        S::Owner().Call(path,DB::Connection::OpenMode::Existing,[&](DB::Connection& db){
            assert(L::Read(db,"settings.json")==S::Read(db,"settings.json"));
        });
        // Reproduce #1433's typed sequence in the real database. The
        // pre-mosaic reader must reject exactly this incompatible encoding.
        S::Save(root,"settings.json",updated);
        S::Owner().Call(path,DB::Connection::OpenMode::Existing,[&](DB::Connection& db){
            DB::Transaction tx(db);
            db.Exec("INSERT INTO preference_fields VALUES('settings.json','statistics_grid_layout_v1','U')");
            auto insert=db.Prepare("INSERT INTO preference_values VALUES('settings.json','statistics_grid_layout_v1',?,?,NULL,NULL)");
            for(size_t i=0;i<raw.size();++i){
                insert.Bind(1,int64_t(i));insert.Bind(2,int64_t(raw[i]));insert.Execute();insert.Reset();
            }
            tx.Commit();
            bool rejectedOld=false;
            try{(void)L::Read(db,"settings.json");}catch(...){rejectedOld=true;}
            assert(rejectedOld);
        });
        updated["statistics_grid_layout_v1"]=raw;
        assert(S::Load(root,"settings.json")==updated);
        S::Save(root,"settings.json",updated);
        // The exact old reader and writer now reopen the same DB. An old
        // ordinary save retains unknown extensions via its established merge.
        S::Owner().Call(path,DB::Connection::OpenMode::Existing,[&](DB::Connection& db){
            assert(db.Scalar("SELECT count(*) FROM preference_fields WHERE path='statistics_grid_layout_v1'")==0);
            DB::Transaction tx(db);
            auto before=L::Read(db,"settings.json");assert(before&&*before==updated);
            auto legacy=*before;legacy.erase("statistics_grid_layout_v1");legacy["show_age"]=true;
            S::MergeUnknown(L::Schema().at("settings.json"),legacy,*before);
            L::Put(db,"settings.json",legacy);tx.Commit();
        });
        updated["show_age"]=true;
        assert(S::Load(root,"settings.json")==updated);
        const auto saved=S::Load(root,"settings.json");
        assert(saved->at("statistics_grid_layout_v1").get<std::vector<uint32_t>>()==raw);
        assert(D::Preferences::Restore(saved->at("statistics_card_order").get<std::vector<uint32_t>>(),
            saved->at("statistics_expanded").get<int>(),saved->at("statistics_card_hidden").get<int>(),
            saved->at("statistics_card_full").get<int>(),false)==dashboard);
        assert(saved->at("future_field")==prefs.at("future_field")&&saved->at("font").at("future")=="opaque");
        assert(!saved->contains("wallet_pins")&&!saved->at("font").contains("path"));
        assert(saved->at("inventory_presentation")==2&&saved->at("inventory_wallet_alphabetical")==true&&saved->at("inventory_combine_bags")==true&&saved->at("inventory_combine_bank")==false);
        const nlohmann::json session={{"selected_character_ref",{{"account","A"},{"local_id",int64_t(123)},{"character","Hero"}}},
            {"skin_filters",{{"category",nlohmann::json::array()},{"rarity",{"Rare"}}}}};
        S::Replace(root,{{"session.json",session},{"ach_tracked.json",nlohmann::json{{"pinned",{3,1,5}}}}});
        assert(S::Load(root,"session.json")==session);
        assert(S::Load(root,"ach_tracked.json")->at("pinned")==nlohmann::json::array({3,1,5}));
        bool rejected=false;
        try{S::Replace(root,{{"settings.json",nlohmann::json{{"show_age",true}}},{"session.json",nlohmann::json{{"main_tab","bad"}}}});}
        catch(...){rejected=true;}
        assert(rejected&&S::Load(root,"settings.json")==saved&&S::Load(root,"session.json")==session);
        const auto thread=S::Owner().Call(path,DB::Connection::OpenMode::Existing,[](DB::Connection& db){
            assert(db.Scalar("PRAGMA synchronous")==2);
            assert(db.Scalar("SELECT count(*) FROM preference_extensions")==3);
            return std::this_thread::get_id();
        });
        std::thread caller([&]{assert(S::Load(root,"session.json")==session);assert(S::Owner().Call(path,DB::Connection::OpenMode::Existing,[](DB::Connection&){return std::this_thread::get_id();})==thread);});caller.join();
        assert(thread!=std::this_thread::get_id()&&S::Owner().Close());
        assert(S::Owner().Start(path)&&S::Load(root,"settings.json")==saved);
        // Malformed opaque extensions survive unrelated saves unchanged.
        auto malformed=*saved;malformed["statistics_grid_layout_v1"]={-1,"future",1.5};
        S::Save(root,"settings.json",malformed);
        auto ordinary=malformed;ordinary.erase("statistics_grid_layout_v1");ordinary["show_age"]=false;
        S::Save(root,"settings.json",ordinary);
        assert(S::Load(root,"settings.json")->at("statistics_grid_layout_v1")==malformed.at("statistics_grid_layout_v1"));
        S::Save(root,"settings.json",*saved);
        // Inert original selection and invalid qualified evidence survive
        // ordinary UI saves without being restored as live intent.
        auto original=session;original["selected_char"]="Original Hero";original["selected_char_account"]="Old";
        S::Replace(root,{{"session.json",original}});
        S::Save(root,"session.json",{{"main_tab",2}});
        auto retained=S::Load(root,"session.json");
        assert(retained->at("selected_char")=="Original Hero"&&retained->at("selected_char_account")=="Old");
        assert(!retained->contains("selected_character_ref")&&retained->at("legacy_selected_character")==session.at("selected_character_ref"));
        S::Save(root,"session.json",{{"main_tab",3}});
        assert(S::Load(root,"session.json")->at("legacy_selected_character")==session.at("selected_character_ref"));
        // A cleared optional object may still contain unknown extensions.
        // Save must retain those extensions without reviving its typed identity.
        const nlohmann::json future={{"opaque",nlohmann::json::array({1,"two"})}};
        auto extended=session;
        extended["selected_character_ref"]["future_selection"]=future;
        extended["compare_character_ref"]={{"account","A"},{"local_id",int64_t(42)},{"future_compare",future}};
        S::Replace(root,{{"session.json",extended}});
        S::Save(root,"session.json",{{"main_tab",4}});
        retained=S::Load(root,"session.json");
        assert(retained->at("selected_character_ref")==nlohmann::json({{"future_selection",future}}));
        assert(retained->at("compare_character_ref")==nlohmann::json({{"future_compare",future}}));
        assert(!AlterEgo::CharacterIdentity::DecodeSelection(retained->at("selected_character_ref")));
        assert(!AlterEgo::CharacterIdentity::DecodeSelection(retained->at("compare_character_ref")));
        S::Save(root,"session.json",{{"main_tab",5}});
        retained=S::Load(root,"session.json");
        assert(retained->at("legacy_selected_character")==extended.at("selected_character_ref"));
        assert(retained->at("selected_character_ref").at("future_selection")==future);
        S::Replace(root,{{"session.json",nlohmann::json{{"main_tab",6}}}});
        assert(!S::Load(root,"session.json")->contains("selected_character_ref"));
        const nlohmann::json ranks=nlohmann::json::array({{{"account","A"},{"character","Hero"},{"created","2015-02-03T04:05:06Z"},{"profession","Warrior"},{"race","Human"},{"rank",2}}});
        S::Replace(root,{{"char_sort.json",nlohmann::json{{"sort_mode",1},{"custom_order_refs",ranks}}}});
        S::Save(root,"char_sort.json",{{"sort_mode",2}});
        assert(S::Load(root,"char_sort.json")->at("custom_order_refs")==ranks);
        auto newer=ranks;newer[0]["rank"]=3;
        S::Replace(root,{{"char_sort.json",nlohmann::json{{"sort_mode",3},{"custom_order_refs",newer}}}});
        assert(!S::AcknowledgeStagedOrder(root,ranks)&&S::Load(root,"char_sort.json")->at("custom_order_refs")==newer);
        assert(S::AcknowledgeStagedOrder(root,newer)&&!S::Load(root,"char_sort.json")->contains("custom_order_refs"));
        assert(S::Load(root,"char_sort.json")->at("sort_mode")==3&&!S::AcknowledgeStagedOrder(root,newer));
        S::Replace(root,{{"char_sort.json",nlohmann::json{{"custom_order_refs","malformed"}}}});
        S::Save(root,"char_sort.json",{{"sort_mode",4}});
        assert(S::Load(root,"char_sort.json")->at("custom_order_refs")=="malformed");
        S::Replace(root,{{"session.json",std::nullopt}});
        assert(!S::Load(root,"session.json")&&S::Owner().Close());
    }
    return 0;
}
