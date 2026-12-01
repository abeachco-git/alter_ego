#pragma once
// First hostile-file boundary, shared by the portable verifier and future
// bootstrap. No destination database or runtime publication is touched here.
// Checksum integrity and externally qualified authenticity are separate gates.
#include "PublicSeedGroups.h"
#include "SeedChecksum.h"
#include "Geography.h"
#include <fstream>
#include <atomic>
namespace AlterEgo::PublicSeed {
inline void RequireSeed(bool ok,const char* reason){
    if(!ok)throw std::runtime_error(reason);
}
inline void ExactKeys(const Json& obj,std::initializer_list<const char*> keys){
    RequireSeed(obj.is_object()&&obj.size()==keys.size(),"Unexpected manifest fields");
    for(auto key:keys)RequireSeed(obj.contains(key),"Missing manifest field");
}
inline bool HexDigest(const Json& v){
    if(!v.is_string())return false;
    const auto& s=v.get_ref<const std::string&>();
    return s.size()==64&&std::all_of(s.begin(),s.end(),[](char c){return(c>='0'&&c<='9')||(c>='a'&&c<='f');});
}
void VerifyExactSchema(Database::Connection& db);
std::set<uint32_t> SeedIds(const Json& rows,bool zero=false,bool empty=false);
void MatchIds(Database::Connection& db,const char* sql,std::set<uint32_t> ids);
inline void MatchStrings(Database::Connection& db,const char* sql,std::set<std::string> ids){
    auto q=db.Prepare(sql);
    while(q.Step())RequireSeed(ids.erase(q.Text(0))==1,"Unexpected stored string ID");
    RequireSeed(ids.empty(),"Missing stored string ID");
}
void VerifyWatermarks(Database::Connection& db,const char* key,std::set<uint32_t> ids,int64_t first,int64_t last);
inline void FreshAt(Database::Connection& db,const std::string& key,int64_t first,int64_t last){
    auto q=db.Prepare("SELECT saved_at FROM reference_freshness WHERE dataset=?");
    q.Bind(1,key);
    RequireSeed(q.Step()&&q.Integer(0)>=first/1000000&&q.Integer(0)<=last/1000000,"Invalid seed dataset freshness");
}
inline void SnapshotAt(Database::Connection& db,const char* key,int64_t first,int64_t last){
    auto q=db.Prepare("SELECT captured_at FROM reference_metadata_snapshots WHERE dataset=?");
    q.Bind(1,std::string(key));
    RequireSeed(q.Step()&&q.Integer(0)>=first&&q.Integer(0)<=last,"Invalid seed snapshot timestamp");
}
// Validate stored item observations without constructing an entire catalog in
// memory. Use the same optional-field and upgrade classification as admission.
void VerifyStoredItems(Database::Connection& db);
void VerifyStoredCommerce(Database::Connection& db);
void VerifyStoredCompanions(Database::Connection& db);
// Validate ordered source children before readers normalize their ordinals.
void VerifyChildOrdinals(Database::Connection& db,const char* table,const char* owner,size_t bound);
void VerifyStoredReferenceRows(Database::Connection& db);
void VerifyStoredProfessionRows(Database::Connection& db);
void VerifyStoredSkinRows(Database::Connection& db);
void VerifyStoredAchievementRows(Database::Connection& db);
void VerifyStoredGroupRows(Database::Connection& db,bool complete);
inline constexpr const char* FullSeedScope="public-reference-catalogs";
inline constexpr const char* StandardSeedScope="public-reference-catalogs-standard";
inline bool ExcludedCatalog(const Json& row){return row==Json{{"excluded",true}};}
void VerifySeedCoverage(Database::Connection& db,const Json& coverage,bool standard=false);
// Local explicit candidates are validated, never declared authenticated.
// Remote admission requires an independently trusted manifest digest.
// The caller owns a private standalone staged file for verification/merge.
struct AdmissionEvidence{
    bool remote=false;
    std::string trustedManifestDigest;
    SeedCancellation cancellation;
};
inline constexpr uintmax_t MaxSeedDatabaseBytes=256ull*1024*1024,MaxSeedManifestBytes=32ull*1024*1024;
inline bool RegularSeedFile(const std::filesystem::path& p,uintmax_t max){
    namespace fs=std::filesystem;
    return fs::is_regular_file(fs::symlink_status(p))&&fs::file_size(p)>0&&fs::file_size(p)<=max;
}
void RequireStandaloneSeedFile(const std::filesystem::path& file);
void VerifyCandidateFile(const std::filesystem::path& file,const std::filesystem::path& manifest,
                                const AdmissionEvidence& evidence={});

// Runtime verifies standalone cache data, not a release-authentication claim.
void VerifyStandaloneCandidate(const std::filesystem::path& file,const SeedCancellation& cancel={});
}
