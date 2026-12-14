#pragma once
// One SQLite selection owner. Promote immutable bytes before commit; keep
// exact process selections until verified unmap and protect live versions.
#include "Database.h"
#include "LiveReleasePolicy.h"
#include <charconv>

namespace AlterEgo::Live {
struct ProcessIdentity {
    std::uint32_t pid=0;
    std::uint64_t creation=0; // Windows process creation FILETIME
};
struct ProcessSelection {
    ProcessIdentity process;
    std::optional<Identity> selected;
    bool enabled=false,activationAllowed=false;
};
inline std::string VersionDirectory(const Identity& id){
    ValidateIdentity(id);
    return id.Manual()?"manual-"+id.digest:
        "github-"+std::to_string(id.releaseId)+"-"+std::to_string(id.assetId)+"-"+id.digest;
}
inline Identity ParseVersionDirectory(const std::string& text){
    Require(text.size()>=71&&text.size()<=112,"state_identity");
    Identity id;
    if(text.substr(0,7)=="manual-")id.digest=text.substr(7);
    else {
        Require(text.substr(0,7)=="github-","state_identity");
        const auto first=text.find('-',7);
        Require(first!=std::string::npos,"state_identity");
        const auto second=text.find('-',first+1);
        Require(second!=std::string::npos,"state_identity");
        id.releaseId=Number(std::string_view(text).substr(7,first-7));
        id.assetId=Number(std::string_view(text).substr(first+1,second-first-1));
        id.digest=text.substr(second+1);
    }
    Require(VersionDirectory(id)==text,"state_identity");return id;
}
class StateStore {
    static constexpr int ApplicationId=0x41454c32; // AEL2, ordinary selection ledger
    static constexpr int SchemaVersion=1;
    static constexpr auto StateTable=
        "CREATE TABLE installation(id INTEGER PRIMARY KEY CHECK(id=1),selected TEXT,previous TEXT,enabled INTEGER NOT NULL CHECK(enabled IN(0,1)))";
    static constexpr auto ProcessTable=
        "CREATE TABLE process_selection(pid INTEGER NOT NULL,creation TEXT NOT NULL,selected TEXT,activation_allowed INTEGER NOT NULL CHECK(activation_allowed IN(0,1)),PRIMARY KEY(pid,creation)) WITHOUT ROWID";
    Database::Connection db_;
    static std::uint64_t ReadNumber(Database::Statement& s,int column){
        Require(!s.IsNull(column)&&s.Integer(column)>=0,"state_integer");
        return static_cast<std::uint64_t>(s.Integer(column));
    }
    static void BindIdentity(Database::Statement& q,int column,const std::optional<Identity>& id){
        if(id)q.Bind(column,VersionDirectory(*id));else q.BindNull(column);
    }
    static std::optional<Identity> ReadIdentity(Database::Statement& q,int column){
        if(q.IsNull(column))return {};
        return ParseVersionDirectory(q.Text(column));
    }
    static void ValidateLayout(Database::Connection& db){
        auto q=db.Prepare("SELECT name,sql FROM sqlite_schema WHERE name NOT LIKE 'sqlite_%' ORDER BY name");
        Require(q.Step()&&q.Text(0)=="installation"&&q.Text(1)==StateTable,"state_schema");
        Require(q.Step()&&q.Text(0)=="process_selection"&&q.Text(1)==ProcessTable,"state_schema");
        Require(!q.Step(),"state_schema");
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
    State Read(){
        auto q=db_.Prepare("SELECT selected,previous,enabled FROM installation WHERE id=1 AND typeof(enabled)='integer' AND enabled IN(0,1) AND (selected IS NULL OR (typeof(selected)='text' AND length(selected)<=112)) AND (previous IS NULL OR (typeof(previous)='text' AND length(previous)<=112))");
        Require(q.Step(),"state_missing");
        State s{ReadIdentity(q,0),ReadIdentity(q,1),q.Integer(2)==1};
        Require(!q.Step(),"state_conflict");ValidateState(s);return s;
    }
    void Write(const State& s){
        ValidateState(s);
        auto q=db_.Prepare("INSERT INTO installation(id,selected,previous,enabled) VALUES(1,?,?,?) ON CONFLICT(id) DO UPDATE SET selected=excluded.selected,previous=excluded.previous,enabled=excluded.enabled");
        BindIdentity(q,1,s.selected);BindIdentity(q,2,s.previous);q.Bind(3,std::int64_t(s.enabled));q.Execute();
    }
public:
    explicit StateStore(const std::filesystem::path& path,bool fresh=false)
        :db_(path.u8string(),fresh?Database::Connection::OpenMode::Create:Database::Connection::OpenMode::Existing,
             Database::Connection::ExpectedSchema{ApplicationId,SchemaVersion,true,ValidateLayout}){
        if(db_.Scalar("PRAGMA user_version")==0){
            Require(fresh,"state_missing");
            Database::Migrate(db_,ApplicationId,SchemaVersion,[&](Database::Connection& db,int step){
                Require(step==1,"state_schema");db.Exec(StateTable);db.Exec(ProcessTable);Write({});
            });
        }
        ValidateLayout(db_);
        Database::Transaction tx(db_,Database::Transaction::Mode::Read);Read();tx.Commit();
    }
    State Current(){
        Database::Transaction tx(db_,Database::Transaction::Mode::Read);
        auto snapshot=Read();tx.Commit();return snapshot;
    }
    template<class Promote>
    State Select(const Identity& id,std::string_view binary,Intent intent,Promote promote){
        Database::Transaction tx(db_);const auto prior=Read();
        VerifyBinary(id,binary);ValidatePe(binary);
        const auto next=SelectInstalled(prior,id,intent);
        promote(id);Write(next);tx.Commit();return next;
    }
    State Remove(){
        Database::Transaction tx(db_);auto next=Read();
        next.selected.reset();next.previous.reset();Write(next);tx.Commit();return next;
    }
    // Installation preference is deliberately independent of selected bytes.
    // Disable latches every existing process record without releasing any
    // version lease. Enabling only changes the preference, never the latch.
    void SetEnabled(bool enabled){
        Database::Transaction tx(db_);Read();
        auto q=db_.Prepare("UPDATE installation SET enabled=? WHERE id=1 AND enabled<>?");
        const std::int64_t value=enabled?1:0;q.Bind(1,value);q.Bind(2,value);q.Execute();
        if(!enabled){
            Require(db_.Scalar("SELECT count(*) FROM process_selection")<=1024,"process_capacity");
            db_.Exec("UPDATE process_selection SET activation_allowed=0 WHERE activation_allowed<>0");
        }
        tx.Commit();
    }
    ProcessSelection CaptureProcess(ProcessIdentity process){
        CheckProcess(process);
        Database::Transaction tx(db_);const auto snapshot=Read();
        std::optional<Identity> selected;
        const bool enabled=snapshot.enabled;bool allowed=enabled,found=false;
        {
            auto q=db_.Prepare("SELECT selected,activation_allowed,typeof(activation_allowed) FROM process_selection WHERE pid=? AND creation=? AND (selected IS NULL OR (typeof(selected)='text' AND length(selected)<=112))");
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
            selected=snapshot.selected;
            auto q=db_.Prepare("INSERT INTO process_selection(pid,creation,selected,activation_allowed) VALUES(?,?,?,?)");
            BindProcess(q,process);BindIdentity(q,3,selected);q.Bind(4,static_cast<std::int64_t>(allowed));q.Execute();
        }
        tx.Commit();return {process,std::move(selected),enabled,allowed};
    }
    // The lifecycle owner may release its own pin only after verified unmap.
    // Other processes' pins remain protected until their own shutdown or exit.
    void ReleaseUnmappedProcess(ProcessIdentity process){
        Database::Transaction tx(db_);Read();
        auto q=db_.Prepare("DELETE FROM process_selection WHERE pid=? AND creation=?");
        BindProcess(q,process);q.Execute();tx.Commit();
    }
    // Retire the former rollback selection without disturbing live process pins.
    void DiscardPrevious(){
        Database::Transaction tx(db_);auto next=Read();
        if(next.previous){next.previous.reset();Write(next);}
        tx.Commit();
    }
    // Caller must establish that this exact process identity is no longer
    // alive. Same-process retirement uses ReleaseUnmappedProcess after unmap.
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
        append(snapshot.selected);append(snapshot.previous);
        auto q=db_.Prepare("SELECT selected,typeof(selected),length(selected) FROM process_selection");
        std::size_t count=0;
        while(q.Step()){
            Require(++count<=1024,"process_capacity");
            Require(q.IsNull(0)||(q.Text(1)=="text"&&q.Integer(2)>=71&&q.Integer(2)<=112),"state_identity");
            append(ReadIdentity(q,0));
        }
        tx.Commit();return result;
    }
};
} // namespace AlterEgo::Live
