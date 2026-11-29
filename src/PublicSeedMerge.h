#pragma once
// Local-first seed merge primitives. The caller owns public repository
// serialization and validated private staging. No transport, UI, private
// data, market quotes or active file replacement here.
#include "PublicSeedValidation.h"
namespace AlterEgo::PublicSeed {
// Positive complete snapshot markers come only from the shared exact-index
// writer. Validate the durable typed rows rather than infer readiness from
// age, count alone or a display name. Invalid local evidence fails closed.
inline bool HasLocalAdditionalCatalog(Database::Connection& local,const std::string& dataset){
    return AdditionalCatalog::Read(local,dataset).stamp>0;
}
inline std::set<std::string> MissingAdditionalCatalogs(Database::Connection& local,
                                                        const std::set<std::string>& required){
    std::set<std::string> missing;
    for(const auto& dataset:required)
        if(!HasLocalAdditionalCatalog(local,dataset))missing.insert(dataset);
    return missing;
}
struct AdditionalCandidateObservation {
    std::string dataset;
    Json index,rows;
    int64_t stamp=0;
};
// Call only with a read-only connection to an admitted private stage.
// Decode outside the live owner lock; the canonical writer revalidates the
// exact index and typed rows before committing to the local repository.
inline AdditionalCandidateObservation ReadAdditionalCandidate(Database::Connection& candidate,
    const std::string& dataset,const SeedCancellation& cancel={}){
    RequireSeed(candidate.Scalar("PRAGMA application_id")==Cache::kPublicApplicationId&&
                candidate.Scalar("PRAGMA user_version")==Cache::kPublicSchemaVersion,"Foreign seed identity");
    auto snapshot=AdditionalCatalog::Read(candidate,dataset);
    RequireSeed(snapshot.stamp>0&&!snapshot.definitions.empty(),"Missing additional candidate dataset");
    AdditionalCandidateObservation observation{dataset,Json::array(),Json::array(),snapshot.stamp};
    for(const auto& def:snapshot.definitions){
        cancel.Checkpoint();
        auto row=AdditionalCatalog::Decode(dataset,def);
        observation.index.push_back(row.at("id"));
        observation.rows.push_back(std::move(row));
    }
    cancel.Checkpoint();return observation;
}
// Recheck completeness inside the same transaction as the canonical store:
// a local observation published since planning wins even if its clock is
// older than the candidate. An invalid/foreign destination is not replaced.
inline bool CommitMissingAdditionalCatalog(Database::Connection& local,
    const AdditionalCandidateObservation& observation,const SeedCancellation& cancel={}){
    cancel.Checkpoint();
    RequireSeed(local.Scalar("PRAGMA application_id")==Cache::kPublicApplicationId&&
                local.Scalar("PRAGMA user_version")==Cache::kPublicSchemaVersion,"Foreign local public identity");
    Database::Transaction tx(local);
    if(HasLocalAdditionalCatalog(local,observation.dataset)){tx.Commit();return false;}
    if(!AdditionalCatalog::Store(local,observation.dataset,observation.index,observation.rows,observation.stamp))
        throw std::runtime_error("Additional candidate admission failed");
    cancel.Checkpoint();tx.Commit();return true;
}
}
