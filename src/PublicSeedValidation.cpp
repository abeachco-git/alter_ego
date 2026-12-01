#include "PublicSeedValidation.h"

namespace AlterEgo::PublicSeed {
void VerifyCandidateFile(const std::filesystem::path& file,const std::filesystem::path& manifest,
                                const AdmissionEvidence& evidence){
    const auto& cancel=evidence.cancellation;cancel.Checkpoint();
    RequireSeed(!evidence.remote||!evidence.trustedManifestDigest.empty(),"Remote seed has no trusted manifest evidence");
    namespace fs=std::filesystem;
    constexpr auto maxDb=MaxSeedDatabaseBytes,maxManifest=MaxSeedManifestBytes;
    RequireSeed(RegularSeedFile(file,maxDb)&&RegularSeedFile(manifest,maxManifest),"Invalid seed file size or path");
    RequireStandaloneSeedFile(file);
    std::ifstream in(manifest,std::ios::binary);
    std::string body(static_cast<size_t>(fs::file_size(manifest)),'\0');
    RequireSeed(static_cast<bool>(in.read(body.data(),static_cast<std::streamsize>(body.size())))&&in.peek()==std::char_traits<char>::eof(),"Cannot read seed manifest");
    cancel.Checkpoint();
    if(!evidence.trustedManifestDigest.empty())
        RequireSeed(HexDigest(Json(evidence.trustedManifestDigest))&&Digest(body)==evidence.trustedManifestDigest,"Untrusted seed manifest digest");
    const auto m=Untrusted::Parse(body,{maxManifest,6000000,4096,24});
    ExactKeys(m,{"format","scope","release_eligible","source","language","sha256","bytes","observations_sha256","coverage","profession_schema"});
    RequireSeed(m.at("format").is_number_integer()&&m.at("format")==1&&(m.at("scope")==FullSeedScope||m.at("scope")==StandardSeedScope)&&
        m.at("release_eligible")==false&&m.at("source")=="https://api.guildwars2.com"&&m.at("language")=="en"&&
        m.at("profession_schema")==ProfessionMetadata::Schema&&m.at("bytes").is_number_unsigned()&&m.at("bytes")==fs::file_size(file)&&
        HexDigest(m.at("sha256"))&&HexDigest(m.at("observations_sha256")),"Invalid seed manifest envelope");
    const auto bytes=m.at("bytes").get<uintmax_t>();
    const auto expectedDigest=m.at("sha256").get<std::string>();
    RequireSeed(DigestFile(file,bytes,maxDb,cancel)==expectedDigest,"Seed checksum mismatch");
    Database::Connection db(file.u8string(),Database::Connection::OpenMode::ReadOnly);
    db.BoundUntrustedRead(std::chrono::seconds(90),cancel.cancelled,cancel.context);
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    RequireSeed(db.Scalar("PRAGMA application_id")==Cache::kPublicApplicationId&&db.Scalar("PRAGMA user_version")==Cache::kPublicSchemaVersion,"Foreign seed identity");
    {
        auto journal=db.Prepare("PRAGMA journal_mode");
        RequireSeed(journal.Step()&&journal.Text(0)=="delete"&&!journal.Step(),"Seed must be standalone DELETE journal");
    }
    cancel.Checkpoint();VerifyExactSchema(db);
    cancel.Checkpoint();db.Verify();
    cancel.Checkpoint();VerifyLocalExclusions(db);
    cancel.Checkpoint();VerifySeedCoverage(db,m.at("coverage"),m.at("scope")==StandardSeedScope);
    cancel.Checkpoint();
    // Detect unexpected modification while validating the staged input.
    RequireSeed(RegularSeedFile(file,maxDb)&&DigestFile(file,bytes,maxDb,cancel)==expectedDigest,"Seed changed during validation");
    RequireStandaloneSeedFile(file);
    cancel.Checkpoint();tx.Commit();
}

void VerifyStandaloneCandidate(const std::filesystem::path& file,const SeedCancellation& cancel){
    cancel.Checkpoint();
    RequireSeed(RegularSeedFile(file,MaxSeedDatabaseBytes),"Invalid seed file size or path");
    RequireStandaloneSeedFile(file);
    const auto bytes=std::filesystem::file_size(file);
    const auto digest=DigestFile(file,bytes,MaxSeedDatabaseBytes,cancel);
    {
        Database::Connection db(file.u8string(),Database::Connection::OpenMode::ReadOnly);
        db.BoundUntrustedRead(std::chrono::seconds(90),cancel.cancelled,cancel.context);
        Database::Transaction tx(db,Database::Transaction::Mode::Read);
        RequireSeed(db.Scalar("PRAGMA application_id")==Cache::kPublicApplicationId&&db.Scalar("PRAGMA user_version")==Cache::kPublicSchemaVersion,"Foreign seed identity");
        {auto journal=db.Prepare("PRAGMA journal_mode");RequireSeed(journal.Step()&&journal.Text(0)=="delete"&&!journal.Step(),"Seed must be standalone DELETE journal");}
        cancel.Checkpoint();VerifyExactSchema(db);db.Verify();VerifyLocalExclusions(db);
        // Exact source-index coverage is verified by the development tool.
        // Runtime validates the durable data and ordinary freshness evidence.
        cancel.Checkpoint();VerifyStoredItems(db);VerifyStoredCommerce(db);VerifyStoredCompanions(db);
        cancel.Checkpoint();VerifyStoredReferenceRows(db);VerifyStoredProfessionRows(db);VerifyStoredSkinRows(db);VerifyStoredAchievementRows(db);
        VerifyStoredGroupRows(db,PublicCatalog::Fresh(db,"ach_groups")>0);
    Geography::Verify(db,Cache::ReferenceSnapshotTime()+60000000);
    const auto geo=Geography::Coverage(db);
    if(geo.is_null())RequireSeed(db.Scalar("SELECT count(*) FROM geography_scopes")==0,"Geography without catalogue evidence");
    else {
        const auto expected=Geography::ScopeIndex(geo.at("ids")),observed=Geography::ScopeIndex(geo.at("observed_ids"));
        RequireSeed(std::includes(expected.begin(),expected.end(),observed.begin(),observed.end()),"Unexpected geography scope");
        auto q=db.Prepare("SELECT count(*) FROM geography_scopes WHERE observed_us>?");
        q.Bind(1,RequestStamp(geo));RequireSeed(q.Step()&&q.Integer(0)==0,"Geography outside scan");
    }
        const auto maxUs=Cache::ReferenceSnapshotTime()+60000000;
        auto times=[&](const char* sql,int64_t maximum){
            auto q=db.Prepare(sql);q.Bind(1,maximum);
            RequireSeed(q.Step()&&q.Integer(0)==0,"Invalid seed source timestamp");
        };
        times("SELECT count(*) FROM reference_freshness WHERE saved_at<=0 OR saved_at>?",maxUs/1000000);
        times("SELECT count(*) FROM reference_metadata_snapshots WHERE captured_at<=0 OR captured_at>?",maxUs);
        times("SELECT count(*) FROM reference_record_watermarks WHERE request_at<=0 OR request_at>?",maxUs);
        times("SELECT count(*) FROM reference_items WHERE verified_at<=0 OR verified_at>?",maxUs);
        times("SELECT count(*) FROM public_additional_snapshots WHERE observed_us<=0 OR observed_us>?",maxUs);
        std::set<std::string> freshness{"item_cache","public_item_discovery","public_upgrades","commerce_item_map","public_legends","public_pets","public_vault","skill_cache","trait_cache","spec_cache","itemstat_cache","dye_cache","skin_catalog","public_skins","ach_name_index","ach_defs","ach_name_index_verified","public_stats","public_dyes","ach_groups"};
        for(const auto& name:ProfessionMetadata::Names())freshness.insert(ProfessionMetadata::Key(name));
        auto keys=db.Prepare("SELECT dataset FROM reference_freshness");
        while(keys.Step())RequireSeed(freshness.count(keys.Text(0))==1,"Unexpected seed freshness key");
        RequireSeed(db.Scalar("SELECT count(*) FROM reference_items i WHERE i.complete<>1 OR i.type='' OR i.partial_name_us IS NOT NULL OR NOT EXISTS(SELECT 1 FROM native_item_flags f WHERE f.item_id=i.id) OR NOT EXISTS(SELECT 1 FROM public_item_index x WHERE x.id=i.id) OR NOT EXISTS(SELECT 1 FROM reference_record_watermarks w WHERE w.dataset='native_item_flags' AND w.id=i.id AND w.request_at=i.verified_at)")==0,"Invalid seed item membership");
        RequireSeed(db.Scalar("SELECT count(*) FROM native_item_flags f WHERE NOT EXISTS(SELECT 1 FROM reference_items i WHERE i.id=f.item_id)")==0,"Unexpected seed item flags");
        RequireSeed(db.Scalar("SELECT count(*) FROM commerce_skin_items c WHERE c.ordinal<0 OR c.skin_id NOT BETWEEN 1 AND 4294967295 OR NOT EXISTS(SELECT 1 FROM public_item_index i WHERE i.id=c.item_id)")==0,"Invalid commerce mapping");
        RequireSeed(db.Scalar("SELECT count(*) FROM commerce_vendor_prices WHERE skin_id NOT BETWEEN 1 AND 4294967295 OR copper<0")==0,"Invalid vendor mapping");
        if(PublicCatalog::Fresh(db,"public_upgrades")||PublicCatalog::Fresh(db,"commerce_item_map")||PublicCatalog::Fresh(db,"public_item_discovery")){
            RequireSeed(PublicCatalog::Fresh(db,"public_upgrades")&&PublicCatalog::Fresh(db,"commerce_item_map")&&PublicCatalog::Fresh(db,"public_item_discovery")&&db.Scalar("SELECT count(*) FROM public_item_index")==db.Scalar("SELECT count(*) FROM reference_items")&&db.Scalar("SELECT count(DISTINCT kind) FROM public_upgrade_items")==5&&db.Scalar("SELECT count(*) FROM commerce_skin_items")>0,"Invalid complete item coverage");
        }
        RequireSeed(db.Scalar("SELECT count(*) FROM achievement_definitions d WHERE tiers_known<>1 OR max_count<>coalesce((SELECT max(required_count) FROM achievement_tiers t WHERE t.id=d.id),0) OR total_ap<>coalesce((SELECT sum(points) FROM achievement_tiers t WHERE t.id=d.id),0) OR (rewards_known=0 AND EXISTS(SELECT 1 FROM achievement_rewards r WHERE r.id=d.id)) OR (bits_state<>1 AND EXISTS(SELECT 1 FROM achievement_bits b WHERE b.id=d.id))")==0,"Invalid achievement evidence");
        RequireSeed(db.Scalar("SELECT count(*) FROM achievement_names n LEFT JOIN achievement_definitions d USING(id) WHERE d.id IS NULL OR n.name<>d.name")==0&&db.Scalar("SELECT count(*) FROM achievement_names")==db.Scalar("SELECT count(*) FROM achievement_definitions"),"Invalid achievement name membership");
        RequireSeed(db.Scalar("SELECT count(*) FROM public_legends l WHERE NOT EXISTS(SELECT 1 FROM reference_skills s WHERE s.id=l.swap_skill)")==0,"Missing independent legend invocation");
        RequireSeed(db.Scalar("SELECT count(*) FROM native_currencies WHERE icon_known<>1")==0,"Unexpected currency rows");
        for(const auto* dataset:AdditionalCatalog::Datasets){cancel.Checkpoint();(void)AdditionalCatalog::Read(db,dataset);}
        cancel.Checkpoint();tx.Commit();
    }
    RequireStandaloneSeedFile(file);
    RequireSeed(RegularSeedFile(file,MaxSeedDatabaseBytes)&&DigestFile(file,bytes,MaxSeedDatabaseBytes,cancel)==digest,"Seed changed during validation");
}
}
