#pragma once
#include "CharacterIdentityCore.h"
#include "Database.h"
#include "ConnectionOwner.h"
#include "StoragePaths.h"

namespace AlterEgo::CharacterIdentity {
// The durable identity registry belongs with accounts, not the disposable
// cache. Unlinking credentials must not delete historical identity records.
void CreateAccountRegistry(Database::Connection& db,int version);
// Canonical open path for registry reads, writes and portable exports.
// WAL/FULL is safe here: export reads SQLite, never a live database file.
class RegistryConnection final : public Database::Connection {
public:
    explicit RegistryConnection(const std::string& path,OpenMode mode)
        : Database::Connection(path,mode,
            ExpectedSchema{Storage::kAccountRegistryApplicationId,Storage::kAccountRegistrySchemaVersion},
            JournalMode::Wal) {
        if(Scalar("PRAGMA application_id")==0)
            Database::Migrate(*this,Storage::kAccountRegistryApplicationId,
                Storage::kAccountRegistrySchemaVersion,CreateAccountRegistry);
    }
};
// Runtime commands execute on one thread; read-only portable export and
// startup diagnostics retain independent snapshot connections.
Database::ConnectionOwner<RegistryConnection>& RegistryOwner();
template<class Fn> auto WithRegistry(const std::filesystem::path& path,Database::Connection::OpenMode mode,Fn fn){
    return RegistryOwner().Call(path,mode,std::move(fn));
}
// Prepare the owned projection before commit; only publish on the caller.
template<class Edit,class Project> auto EditRegistryProjection(const std::filesystem::path& path,
    Database::Connection::OpenMode mode,Edit edit,Project project){
    using R=std::invoke_result_t<Project,Database::Connection&>;
    return WithRegistry(path,mode,[&](Database::Connection& db)->std::optional<R>{
        Database::Transaction tx(db);
        if(!edit(db))return std::nullopt;
        auto next=project(db);tx.Commit();return next;
    });
}
// Credential Manager is not part of SQLite's transaction. Commit a
// secret-free intent before touching it; remove the intent atomically with
// the verified registry row or after confirmed compensation. An interrupted
// operation is never authorization to use an unknown key with old permissions.
struct CredentialCompensationFailed : std::runtime_error {
    CredentialCompensationFailed():std::runtime_error("Credential rollback failed"){}
};
struct CredentialIntentRetained : std::runtime_error {
    CredentialIntentRetained():std::runtime_error("Credential link intent retained"){}
};
inline std::set<std::string> PendingCredentialLinks(Database::Connection& db){
    std::set<std::string> out;auto q=db.Prepare("SELECT account FROM credential_link_pending");
    while(q.Step()){
        const auto id=q.Text(0);
        if(!Text(id)||out.size()>=MaxRecords)throw std::runtime_error("Invalid credential intent");
        out.insert(id);
    }
    return out;
}
inline void ClearCredentialLink(Database::Connection& db,const std::string& id){
    auto q=db.Prepare("DELETE FROM credential_link_pending WHERE account=?");q.Bind(1,id);q.Execute();
}
template<class SaveCredential,class RestoreCredential> bool CommitAccountLink(
    Database::Connection& db,const std::string& id,const std::string& name,
    const std::string& label,const std::string& permissions,SaveCredential save,RestoreCredential restore){
    bool wasPending=false;
    {
        Database::Transaction tx(db);
        auto prior=db.Prepare("SELECT 1 FROM credential_link_pending WHERE account=?");
        prior.Bind(1,id);wasPending=prior.Step();prior.Reset();
        auto mark=db.Prepare("INSERT OR IGNORE INTO credential_link_pending VALUES(?)");
        mark.Bind(1,id);mark.Execute();tx.Commit();
    }
    const auto clearNewIntent=[&]{
        if(wasPending)return; // failed repair must not re-authorize a questionable key
        try{Database::Transaction tx(db);ClearCredentialLink(db,id);tx.Commit();}
        catch(...){throw CredentialIntentRetained{};}
    };
    bool credentialMayHaveChanged=false,linked=false;
    try{
        Database::Transaction tx(db);
        auto q=db.Prepare("INSERT INTO accounts VALUES(?,?,?,?) ON CONFLICT(id) DO UPDATE SET name=excluded.name,label=excluded.label,permissions=excluded.permissions");
        q.Bind(1,id);q.Bind(2,name);q.Bind(3,label);q.Bind(4,permissions);q.Execute();
        credentialMayHaveChanged=true;
        linked=save();
        if(linked){
            ClearCredentialLink(db,id);tx.Commit();
        }else credentialMayHaveChanged=false;
    }catch(...){
        // The SQL transaction has unwound before compensation. Failure
        // retains the durable intent and requires an explicit validated repair.
        if(credentialMayHaveChanged){
            try{if(!restore())throw CredentialCompensationFailed{};}
            catch(...){throw CredentialCompensationFailed{};}
        }
        clearNewIntent();throw;
    }
    if(!linked)clearNewIntent();
    return linked;
}
// Caller owns a consistent transaction or serial account-registry access.
// A missing registry is not equivalent to verified empty character evidence.
State Read(Database::Connection& db,const std::string& account);
std::optional<RosterEvidence> ReadVerifiedRoster(Database::Connection& db,const std::string& account);
// This is the durable commit primitive, NOT a live roster publisher. The
// future owner must hold the credential/roster generation gate and stage
// dependent migration/recovery before publishing a changed identity.
std::optional<Plan> Commit(Database::Connection& db,const std::string& account,
    int64_t expectedRevision,const std::set<std::string>& roster,
    const std::vector<Observation>& observations,bool confirmAbsences=false,
    const std::optional<RosterEvidence>& verifiedRoster=std::nullopt);
} // namespace AlterEgo::CharacterIdentity
