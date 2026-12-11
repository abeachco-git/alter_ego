#pragma once
// Host-owned release ledger. Reuse the canonical SQLite FULL/DELETE
// transactions; a directory promotion must complete before selecting it.
// The filesystem adapter must qualify paths, hold the installation lock
// across publication and commit, and ensure process identities are genuine.
#include "Database.h"
#include "LiveReleasePolicy.h"
#include <charconv>

namespace AlterEgo::Live {
struct SignedMetadata {
    std::string bytes,signature;
};
struct TrustFloor {
    State floor;
    std::string root;
    VerifySignature verify=nullptr;
};
struct ProcessIdentity {
    std::uint32_t pid=0;
    std::uint64_t creation=0; // Windows process creation FILETIME
};
struct ProcessSelection {
    ProcessIdentity process;
    std::optional<Identity> selected;
    bool enabled=true,activationAllowed=true;
};
inline std::string VersionDirectory(const Identity& id){
    Require(id.epoch>0&&id.epoch<=MaxNumber&&id.sequence>0&&id.sequence<=MaxNumber&&LowerHex(id.digest,64),"state_identity");
    return "e"+std::to_string(id.epoch)+"-s"+std::to_string(id.sequence)+"-"+id.digest;
}
inline Identity ParseVersionDirectory(const std::string& text){
    Require(text.size()>=70&&text.size()<=106&&text.front()=='e',"state_identity");
    const auto sep=text.find("-s"),end=text.find('-',sep==std::string::npos?0:sep+2);
    Require(sep!=std::string::npos&&end!=std::string::npos,"state_identity");
    Identity id{Number(std::string_view(text).substr(1,sep-1)),
        Number(std::string_view(text).substr(sep+2,end-sep-2)),text.substr(end+1)};
    Require(VersionDirectory(id)==text,"state_identity");return id;
}
class StateStore {
    static constexpr int ApplicationId=0x41454c31; // AEL1, independent optional trust ledger
    static constexpr int SchemaVersion=2;
    static constexpr auto StateTable=
        "CREATE TABLE trust_state(id INTEGER PRIMARY KEY CHECK(id=1),revision INTEGER NOT NULL,epoch INTEGER NOT NULL,policy_digest TEXT NOT NULL,high_sequence INTEGER NOT NULL,high_digest TEXT NOT NULL,selected TEXT,previous TEXT,policy_bytes TEXT NOT NULL,policy_signature TEXT NOT NULL)";
    static constexpr auto ProcessTable=
        "CREATE TABLE process_selection(pid INTEGER NOT NULL,creation TEXT NOT NULL,selected TEXT,PRIMARY KEY(pid,creation)) WITHOUT ROWID";
    static constexpr auto StateTableV2=
        "CREATE TABLE trust_state(id INTEGER PRIMARY KEY CHECK(id=1),revision INTEGER NOT NULL,epoch INTEGER NOT NULL,policy_digest TEXT NOT NULL,high_sequence INTEGER NOT NULL,high_digest TEXT NOT NULL,selected TEXT,previous TEXT,policy_bytes TEXT NOT NULL,policy_signature TEXT NOT NULL, enabled INTEGER NOT NULL DEFAULT 1 CHECK(enabled IN(0,1)))";
    static constexpr auto ProcessTableV2=
        "CREATE TABLE process_selection(pid INTEGER NOT NULL,creation TEXT NOT NULL,selected TEXT, activation_allowed INTEGER NOT NULL DEFAULT 1 CHECK(activation_allowed IN(0,1)),PRIMARY KEY(pid,creation)) WITHOUT ROWID";
    TrustFloor trust_;
    Database::Connection db_;
    static std::int64_t SqlNumber(std::uint64_t n){
        Require(n<=MaxNumber,"state_integer");return static_cast<std::int64_t>(n);
    }
    static std::uint64_t ReadNumber(Database::Statement& s,int column){
        Require(!s.IsNull(column)&&s.Integer(column)>=0,"state_integer");
        return static_cast<std::uint64_t>(s.Integer(column));
    }
    static std::string EncodeSignature(std::string_view signature){
        Require(signature.size()==64,"state_policy");
        constexpr char digits[]="0123456789abcdef";
        std::string result;result.reserve(128);
        for(unsigned char c:signature){result.push_back(digits[c>>4]);result.push_back(digits[c&15]);}
        return result;
    }
    static std::string EncodeIdentity(const Identity& id){return VersionDirectory(id);}
    static void BindIdentity(Database::Statement& q,int column,const std::optional<Identity>& id){
        if(id)q.Bind(column,EncodeIdentity(*id));else q.BindNull(column);
    }
    static std::optional<Identity> ReadIdentity(Database::Statement& q,int column){
        if(q.IsNull(column))return {};
        return ParseVersionDirectory(q.Text(column));
    }
    static void ValidateTables(Database::Connection& db,const char* process,const char* state){
        auto q=db.Prepare("SELECT name,sql FROM sqlite_schema WHERE name NOT LIKE 'sqlite_%' ORDER BY name");
        Require(q.Step()&&q.Text(0)=="process_selection"&&q.Text(1)==process,"state_schema");
        Require(q.Step()&&q.Text(0)=="trust_state"&&q.Text(1)==state,"state_schema");
        Require(!q.Step(),"state_schema");
    }
    static void ValidateLayoutV1(Database::Connection& db){ValidateTables(db,ProcessTable,StateTable);}
    static void ValidateLayout(Database::Connection& db){ValidateTables(db,ProcessTableV2,StateTableV2);}
    static Database::Connection Open(const std::filesystem::path& path,bool fresh){
        using DB=Database::Connection;
        try{
            return DB(path.u8string(),fresh?DB::OpenMode::Create:DB::OpenMode::Existing,
                DB::ExpectedSchema{ApplicationId,SchemaVersion,true,ValidateLayout});
        }catch(const Database::Error& e){
            if(fresh||e.code!=SQLITE_NOTADB)throw;
        }
        // Only the exact, integrity-checked v1 layout may be migrated.
        return DB(path.u8string(),DB::OpenMode::Existing,
            DB::ExpectedSchema{ApplicationId,1,true,ValidateLayoutV1});
    }
    bool ReadEnabled(){
        auto q=db_.Prepare("SELECT enabled FROM trust_state WHERE id=1 AND typeof(enabled)='integer' AND enabled IN(0,1)");
        Require(q.Step(),"activation_preference");const bool enabled=q.Integer(0)==1;
        Require(!q.Step(),"activation_preference");return enabled;
    }
    static TrustFloor CheckedTrust(TrustFloor trust){
        ValidateState(trust.floor);
        Require(!trust.floor.highSequence&&!trust.floor.selected&&!trust.floor.previous&&
                trust.root.size()==64&&trust.verify,"trust_unavailable");
        return trust;
    }
    static void CheckProcess(ProcessIdentity process){
        Require(process.pid!=0&&process.creation!=0,"process_identity");
    }
    static void BindProcess(Database::Statement& q,ProcessIdentity process){
        CheckProcess(process);
        q.Bind(1,static_cast<std::int64_t>(process.pid));
        // FILETIME is unsigned; canonical decimal avoids signed overflow.
        q.Bind(2,std::to_string(process.creation));
    }
    std::vector<ProcessIdentity> ReadProcessIdentities(){
        std::vector<ProcessIdentity> result;
        auto q=db_.Prepare("SELECT pid,creation,typeof(pid),typeof(creation),length(creation) FROM process_selection");
        while(q.Step()){
            Require(result.size()<1024,"process_capacity");
            const auto pid=ReadNumber(q,0);
            Require(pid>0&&pid<=UINT32_MAX&&q.Text(2)=="integer"&&
                q.Text(3)=="text"&&q.Integer(4)>0&&q.Integer(4)<=20,"process_identity");
            const auto text=q.Text(1);
            std::uint64_t creation=0;
            const auto parsed=std::from_chars(text.data(),text.data()+text.size(),creation);
            Require(parsed.ec==std::errc{}&&parsed.ptr==text.data()+text.size()&&
                creation!=0&&std::to_string(creation)==text,"process_identity");
            result.push_back({static_cast<std::uint32_t>(pid),creation});
        }
        return result;
    }
    struct Snapshot {
        AcceptedPolicy accepted;
        SignedMetadata signedPolicy;
    };
    Snapshot Read(){
        auto q=db_.Prepare("SELECT revision,epoch,policy_digest,high_sequence,high_digest,selected,previous,policy_bytes,policy_signature FROM trust_state WHERE id=1 AND typeof(revision)='integer' AND typeof(epoch)='integer' AND typeof(high_sequence)='integer' AND length(policy_bytes) BETWEEN 1 AND 4096 AND length(policy_signature)=128 AND length(policy_digest)=64 AND length(high_digest)<=64 AND (selected IS NULL OR length(selected)<=106) AND (previous IS NULL OR length(previous)<=106)");
        Require(q.Step(),"state_missing");
        State s;
        s.revision=ReadNumber(q,0);s.epoch=ReadNumber(q,1);s.policyDigest=q.Text(2);
        s.highSequence=ReadNumber(q,3);s.highDigest=q.Text(4);
        s.selected=ReadIdentity(q,5);s.previous=ReadIdentity(q,6);
        SignedMetadata pair{q.Text(7),DecodeHex(q.Text(8),128)};
        Require(!q.Step(),"state_conflict");
        ValidateState(s);
        // Validate against BOTH the trusted bootstrap floor and the saved
        // exact policy identity. Never infer authentication from local storage.
        auto floor=Live::AcceptPolicy(trust_.floor,pair.bytes,pair.signature,trust_.root,trust_.verify);
        Require(floor.state.revision==s.revision&&floor.state.epoch==s.epoch&&floor.state.policyDigest==s.policyDigest,"state_policy");
        return {{std::move(floor.policy),std::move(s)},std::move(pair)};
    }
    void Write(const State& state,const SignedMetadata& pair){
        ValidateState(state);
        Require(pair.bytes.size()<=MaxMetadata&&Digest(pair.bytes)==state.policyDigest&&pair.signature.size()==64,"state_policy");
        auto q=db_.Prepare("INSERT INTO trust_state(id,revision,epoch,policy_digest,high_sequence,high_digest,selected,previous,policy_bytes,policy_signature) VALUES(1,?,?,?,?,?,?,?,?,?) ON CONFLICT(id) DO UPDATE SET revision=excluded.revision,epoch=excluded.epoch,policy_digest=excluded.policy_digest,high_sequence=excluded.high_sequence,high_digest=excluded.high_digest,selected=excluded.selected,previous=excluded.previous,policy_bytes=excluded.policy_bytes,policy_signature=excluded.policy_signature");
        q.Bind(1,SqlNumber(state.revision));q.Bind(2,SqlNumber(state.epoch));q.Bind(3,state.policyDigest);
        q.Bind(4,SqlNumber(state.highSequence));q.Bind(5,state.highDigest);
        BindIdentity(q,6,state.selected);BindIdentity(q,7,state.previous);
        q.Bind(8,pair.bytes);q.Bind(9,EncodeSignature(pair.signature));q.Execute();
    }
public:
    // Only an explicitly qualified fresh installation may use Create.
    // Missing existing state is never automatically reinitialized.
    // Directory/sidecar safety and missing-state recovery are adapter duties.
    StateStore(const std::filesystem::path& path,TrustFloor trust,
               const std::optional<SignedMetadata>& initialize={})
        :trust_(CheckedTrust(std::move(trust))),
         db_(Open(path,bool(initialize))){
        const auto version=db_.Scalar("PRAGMA user_version");
        if(version<SchemaVersion){
            std::optional<AcceptedPolicy> initial;
            if(version==0){
                Require(bool(initialize),"state_missing");
                initial=Live::AcceptPolicy(trust_.floor,initialize->bytes,initialize->signature,trust_.root,trust_.verify);
            }else{
                // Authenticate retained policy before changing the v1 schema.
                Database::Transaction tx(db_,Database::Transaction::Mode::Read);Read();tx.Commit();
            }
            Database::Migrate(db_,ApplicationId,SchemaVersion,[&](Database::Connection& db,int step){
                if(step==1){Require(bool(initial)&&bool(initialize),"state_missing");db.Exec(StateTable);db.Exec(ProcessTable);Write(initial->state,*initialize);}
                else if(step==2){
                    db.Exec("ALTER TABLE trust_state ADD COLUMN enabled INTEGER NOT NULL DEFAULT 1 CHECK(enabled IN(0,1))");
                    db.Exec("ALTER TABLE process_selection ADD COLUMN activation_allowed INTEGER NOT NULL DEFAULT 1 CHECK(activation_allowed IN(0,1))");
                    ValidateLayout(db);
                }else Require(false,"state_schema");
            });
        }
        ValidateLayout(db_);
        Database::Transaction tx(db_,Database::Transaction::Mode::Read);
        Read();ReadEnabled();tx.Commit();
    }
    AcceptedPolicy Current(){
        Database::Transaction tx(db_,Database::Transaction::Mode::Read);
        auto snapshot=Read();tx.Commit();return std::move(snapshot.accepted);
    }
    AcceptedPolicy UpdatePolicy(const SignedMetadata& pair){
        Database::Transaction tx(db_);
        auto snapshot=Read();
        auto next=Live::AcceptPolicy(snapshot.accepted.state,pair.bytes,pair.signature,trust_.root,trust_.verify);
        if(next.state.revision!=snapshot.accepted.state.revision)Write(next.state,pair);
        tx.Commit();return next;
    }
    // The callback must complete durable immutable promotion (install), or
    // verify an existing directory (rollback). It executes under the writer
    // transaction and external installation lock, never on the render thread.
    // Failure leaves the previous committed state; an orphaned promoted
    // directory is NOT an authorized rollback target.
    template<class Promote>
    State Select(const SignedMetadata& manifest,std::string_view binary,Intent intent,Promote promote){
        Require(intent==Intent::Install||intent==Intent::ExplicitRollback,"intent");
        Database::Transaction tx(db_);auto snapshot=Read();
        const auto m=AuthenticateManifest(snapshot.accepted,manifest.bytes,manifest.signature,trust_.verify,intent);
        VerifyBinary(m,binary);
        const auto next=SelectInstalled(snapshot.accepted.state,m,intent);
        promote(m);Write(next,snapshot.signedPolicy);tx.Commit();return next;
    }
    State Remove(){
        Database::Transaction tx(db_);auto snapshot=Read();
        auto next=RemoveSelection(snapshot.accepted.state);
        Write(next,snapshot.signedPolicy);tx.Commit();return next;
    }
    // Installation preference is deliberately independent of selected bytes.
    // Disable latches every existing process record without releasing any
    // version lease. Enabling only changes the preference, never the latch.
    void SetEnabled(bool enabled){
        Database::Transaction tx(db_);Read();ReadEnabled();
        auto q=db_.Prepare("UPDATE trust_state SET enabled=? WHERE id=1 AND enabled<>?");
        const std::int64_t value=enabled?1:0;q.Bind(1,value);q.Bind(2,value);q.Execute();
        if(!enabled){
            Require(db_.Scalar("SELECT count(*) FROM process_selection")<=1024,"process_capacity");
            db_.Exec("UPDATE process_selection SET activation_allowed=0 WHERE activation_allowed<>0");
        }
        tx.Commit();
    }
    ProcessSelection CaptureProcess(ProcessIdentity process){
        CheckProcess(process);
        Database::Transaction tx(db_);auto snapshot=Read();
        std::optional<Identity> selected;
        const bool enabled=ReadEnabled();bool allowed=enabled,found=false;
        {
            auto q=db_.Prepare("SELECT selected,activation_allowed,typeof(activation_allowed) FROM process_selection WHERE pid=? AND creation=?");
            BindProcess(q,process);found=q.Step();
            if(found){
                selected=ReadIdentity(q,0);
                Require(q.Text(2)=="integer"&&(q.Integer(1)==0||q.Integer(1)==1),"process_activation");
                allowed=q.Integer(1)==1;
                Require((enabled||!allowed)&&!q.Step(),"process_activation");
            }
        }
        if(!found){
            Require(db_.Scalar("SELECT count(*) FROM process_selection")<1024,"process_capacity");
            selected=snapshot.accepted.state.selected;
            auto q=db_.Prepare("INSERT INTO process_selection(pid,creation,selected,activation_allowed) VALUES(?,?,?,?)");
            BindProcess(q,process);BindIdentity(q,3,selected);q.Bind(4,static_cast<std::int64_t>(allowed));q.Execute();
        }
        tx.Commit();return {process,std::move(selected),enabled,allowed};
    }
    // Caller must establish that this exact process identity is no longer
    // alive. Never retire a lease merely because Nexus unloaded.
    void ForgetExitedProcess(ProcessIdentity process){
        Database::Transaction tx(db_);Read();
        auto q=db_.Prepare("DELETE FROM process_selection WHERE pid=? AND creation=?");
        BindProcess(q,process);q.Execute();tx.Commit();
    }
    // The installation owner holds the external lock. Keep the complete
    // read/proof/delete sequence in one writer transaction. A failed or
    // indeterminate liveness check is not a proof of process exit.
    template<class ConfirmExited>
    std::size_t PruneExitedProcesses(ConfirmExited exited){
        Database::Transaction tx(db_);Read();
        const auto processes=ReadProcessIdentities();
        auto q=db_.Prepare("DELETE FROM process_selection WHERE pid=? AND creation=?");
        std::size_t count=0;
        for(const auto& process:processes){
            if(!exited(process))continue;
            BindProcess(q,process);q.Execute();q.Reset();++count;
        }
        tx.Commit();return count;
    }
    // No deletion occurs here. The filesystem adapter must combine these
    // identities with the current selected/previous versions under the same
    // cross-process installation lock before any cleanup.
    std::vector<Identity> ProtectedVersions(){
        Database::Transaction tx(db_,Database::Transaction::Mode::Read);
        auto snapshot=Read();
        std::vector<Identity> result;
        auto append=[&](const std::optional<Identity>& id){
            if(id&&std::find(result.begin(),result.end(),*id)==result.end())result.push_back(*id);
        };
        append(snapshot.accepted.state.selected);append(snapshot.accepted.state.previous);
        auto q=db_.Prepare("SELECT selected FROM process_selection");
        std::size_t count=0;
        while(q.Step()){Require(++count<=1024,"process_capacity");append(ReadIdentity(q,0));}
        tx.Commit();return result;
    }
};
} // namespace AlterEgo::Live
