#pragma once
// SQLite connection, statement and transaction ownership. No Nexus or UI calls.
// One owning thread per connection; do not share a statement across threads.
// Statements and transactions must be destroyed before their connection.
#include <sqlite3.h>
#include <cstdint>
#include <cctype>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <algorithm>
#include <filesystem>
#include <optional>
#include <chrono>

namespace AlterEgo::Database {

class Error : public std::runtime_error {
public:
    int code;
    Error(int result, std::string message)
        : std::runtime_error(std::move(message)), code(result) {}
};

inline void Check(sqlite3* db, int rc, const char* operation) {
    if (rc != SQLITE_OK)
        throw Error(rc, std::string(operation) + ": " +
            (db ? sqlite3_errmsg(db) : sqlite3_errstr(rc)));
}

class Statement {
    sqlite3* db_;
    sqlite3_stmt* stmt_ = nullptr;
    std::vector<bool> bound_;
    void Mark(int index){bound_.at(static_cast<std::size_t>(index-1))=true;}
public:
    Statement(sqlite3* db, const char* sql) : db_(db) {
        const char* tail=nullptr;
        const int rc = sqlite3_prepare_v2(db_, sql, -1, &stmt_, &tail);
        if (rc != SQLITE_OK) {
            if (stmt_) sqlite3_finalize(stmt_);
            Check(db_, rc, "prepare");
        }
        if (!stmt_) throw Error(SQLITE_MISUSE, "Empty SQL statement");
        while(tail && *tail && std::isspace(static_cast<unsigned char>(*tail)))++tail;
        if(tail && *tail){sqlite3_finalize(stmt_);stmt_=nullptr;throw Error(SQLITE_MISUSE,"Unexpected trailing SQL");}
        try{bound_.resize(static_cast<std::size_t>(sqlite3_bind_parameter_count(stmt_)),false);}
        catch(...){sqlite3_finalize(stmt_);stmt_=nullptr;throw;}
    }
    ~Statement() { sqlite3_finalize(stmt_); }
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;
    Statement(Statement&&) = delete;
    Statement& operator=(Statement&&) = delete;

    void Bind(int index, std::int64_t value) {
        Check(db_, sqlite3_bind_int64(stmt_, index, value), "bind integer");Mark(index);
    }
    void Bind(int index, const std::string& value) {
        if (value.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
            throw Error(SQLITE_TOOBIG, "Text binding exceeds size limit");
        Check(db_, sqlite3_bind_text(stmt_, index, value.data(),
            static_cast<int>(value.size()), SQLITE_TRANSIENT), "bind text");Mark(index);
    }
    void BindReal(int index,double value) {
        Check(db_, sqlite3_bind_double(stmt_,index,value), "bind real");Mark(index);
    }
    double Real(int column) const {return sqlite3_column_double(stmt_,column);}
    void BindNull(int index) {
        Check(db_, sqlite3_bind_null(stmt_, index), "bind null");Mark(index);
    }
    bool Step() {
        if(std::find(bound_.begin(),bound_.end(),false)!=bound_.end())throw Error(SQLITE_MISUSE,"Missing SQL parameter binding");
        const int rc = sqlite3_step(stmt_);
        if (rc == SQLITE_ROW) return true;
        if (rc == SQLITE_DONE) return false;
        Check(db_, rc, "step");
        return false;
    }
    void Execute() {
        if (Step()) throw Error(SQLITE_MISUSE, "Expected no result rows");
    }
    void Reset() {
        Check(db_, sqlite3_reset(stmt_), "reset");
        Check(db_, sqlite3_clear_bindings(stmt_), "clear bindings");
        std::fill(bound_.begin(),bound_.end(),false);
    }
    bool IsNull(int column) const {
        return sqlite3_column_type(stmt_, column) == SQLITE_NULL;
    }
    std::int64_t Integer(int column) const {
        return sqlite3_column_int64(stmt_, column);
    }
    std::string Text(int column) const {
        const auto* value = sqlite3_column_text(stmt_, column);
        const int size = sqlite3_column_bytes(stmt_, column);
        if (!value) {
            if (!IsNull(column)) throw Error(SQLITE_NOMEM, "Read text");
            return {};
        }
        return std::string(reinterpret_cast<const char*>(value),
                           static_cast<std::size_t>(size));
    }
};

class Connection {
    sqlite3* db_ = nullptr;
    std::chrono::steady_clock::time_point readDeadline_{};
    bool (*readCancelled_)(void*) noexcept=nullptr;
    void* readCancelContext_=nullptr;
    static int ReadDeadline(void* context) noexcept {
        auto* self=static_cast<Connection*>(context);
        return (std::chrono::steady_clock::now()>=self->readDeadline_||
                (self->readCancelled_&&self->readCancelled_(self->readCancelContext_)))?1:0;
    }
public:
    enum class OpenMode { Existing, Create, ReadOnly };
    enum class JournalMode { Delete, Wal };
    // FULL is the durable default. NORMAL is explicitly selected only for
    // rebuildable WAL caches; standalone staging and recovery stay FULL.
    enum class SyncMode { Normal=1, Full=2 };
    // Opt-in exact schema preflight for clean baseline owners. Check before
    // configuring a writable journal; never adopt an existing blank file.
    struct ExpectedSchema { int applicationId; int version; bool verify = true; };
    explicit Connection(const std::string& utf8Path, OpenMode mode,
                        std::optional<ExpectedSchema> expected = std::nullopt,
                        JournalMode journalMode = JournalMode::Delete,
                        SyncMode syncMode = SyncMode::Full) {
        if(syncMode==SyncMode::Normal&&journalMode!=JournalMode::Wal)
            throw Error(SQLITE_MISUSE,"NORMAL synchronization requires WAL");
        // Classified databases must be regular files (or genuinely absent).
        // A dangling symlink is not absence; SQLite must not follow it and
        // initialize an unintended target. Inspect recovery sidecars too.
        bool mayInitialize=false;
        if(expected){
            const auto path=std::filesystem::u8path(utf8Path);
            const auto regularOrMissing=[](const std::filesystem::path& p){
                std::error_code ec;const auto status=std::filesystem::symlink_status(p,ec);
                if(ec==std::errc::no_such_file_or_directory)return false;
                if(ec)throw Error(SQLITE_CANTOPEN,"Cannot inspect classified database path");
                if(status.type()==std::filesystem::file_type::not_found)return false;
                if(!std::filesystem::is_regular_file(status))
                    throw Error(SQLITE_CANTOPEN,"Classified database path is not a regular file");
                return true;
            };
            const bool exists=regularOrMissing(path);
            mayInitialize=mode==OpenMode::Create&&!exists;
            for(const auto* suffix:{"-wal","-shm","-journal"}){
                auto sidecar=path;sidecar+=suffix;
                if(regularOrMissing(sidecar)&&!exists)
                    throw Error(SQLITE_NOTADB,"Existing database recovery sidecar retained; archive manually");
            }
        }
        const int flags = SQLITE_OPEN_NOMUTEX |
            (mode == OpenMode::ReadOnly ? SQLITE_OPEN_READONLY : SQLITE_OPEN_READWRITE) |
            (mode == OpenMode::Create ? SQLITE_OPEN_CREATE : 0);
        const int rc = sqlite3_open_v2(utf8Path.c_str(), &db_, flags, nullptr);
        try {
            Check(db_, rc, "open");
            Check(db_, sqlite3_extended_result_codes(db_, 1), "extended errors");
            Check(db_, sqlite3_busy_timeout(db_, 1500), "busy timeout");
            Check(db_, sqlite3_db_config(db_, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr),
                  "defensive mode");
            Exec("PRAGMA foreign_keys=ON; PRAGMA trusted_schema=OFF;");
            if (Scalar("PRAGMA foreign_keys") != 1)
                throw Error(SQLITE_ERROR, "Foreign key enforcement unavailable");
            if (expected) {
                if (expected->applicationId <= 0 || expected->version <= 0)
                    throw Error(SQLITE_MISUSE, "Invalid expected database schema");
                const auto id = Scalar("PRAGMA application_id");
                const auto version = Scalar("PRAGMA user_version");
                if (id == expected->applicationId && version == expected->version) {
                    if (expected->verify) Verify();
                } else if (!(mayInitialize && id == 0 && version == 0 &&
                             Scalar("SELECT count(*) FROM sqlite_schema") == 0)) {
                    throw Error(SQLITE_NOTADB,
                        "Unexpected database identity or schema version; archive/reset manually. Existing database retained.");
                }
            }
            if (mode == OpenMode::ReadOnly) {
                Exec("PRAGMA query_only=ON");
                return;
            }
            // Configure only after exact identity preflight. Unconverted
            // owners retain DELETE; Rev 1 owners opt into WAL independently.
            Exec("PRAGMA locking_mode=NORMAL");
            {
                auto journal = Prepare(journalMode == JournalMode::Wal ?
                    "PRAGMA journal_mode=WAL" : "PRAGMA journal_mode=DELETE");
                const char* wanted = journalMode == JournalMode::Wal ? "wal" : "delete";
                if (!journal.Step() || (journal.Text(0) != wanted &&
                    !(utf8Path==":memory:" && journalMode==JournalMode::Delete && journal.Text(0)=="memory")))
                    throw Error(SQLITE_ERROR, "Requested journal mode unavailable");
            }
            Exec(syncMode==SyncMode::Normal?"PRAGMA synchronous=NORMAL":"PRAGMA synchronous=FULL");
            if (Scalar("PRAGMA synchronous") != static_cast<int>(syncMode))
                throw Error(SQLITE_ERROR, "Requested synchronization unavailable");
        } catch (...) {
            sqlite3_close_v2(db_);
            db_ = nullptr;
            throw;
        }
    }
    ~Connection() { sqlite3_close_v2(db_); }
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    Connection(Connection&&) = delete;
    Connection& operator=(Connection&&) = delete;

    // Optional connection-local observation hook. Callbacks must be noexcept,
    // must not reenter SQLite, and are invalidation signals, not commit proof.
    using RowChangeHook=void(*)(void*,int,const char*,const char*,sqlite3_int64);
    void ObserveRowChanges(RowChangeHook callback,void* context=nullptr) {
        sqlite3_update_hook(db_,callback,context);
    }
    // Only explicitly opted-in untrusted read-only connections use this budget.
    // It is installed before schema inspection/integrity checks. The caller
    // owns the private staged file; no write/attach operations are authorized.
    void BoundUntrustedRead(std::chrono::seconds duration,bool (*cancelled)(void*) noexcept=nullptr,void* context=nullptr) {
        if(sqlite3_db_readonly(db_,"main")!=1||duration.count()<=0)
            throw Error(SQLITE_MISUSE,"Read-only validation budget required");
        sqlite3_limit(db_,SQLITE_LIMIT_LENGTH,16*1024*1024);
        sqlite3_limit(db_,SQLITE_LIMIT_SQL_LENGTH,128*1024);
        sqlite3_limit(db_,SQLITE_LIMIT_COLUMN,128);
        sqlite3_limit(db_,SQLITE_LIMIT_EXPR_DEPTH,64);
        sqlite3_limit(db_,SQLITE_LIMIT_ATTACHED,0);
        readDeadline_=std::chrono::steady_clock::now()+duration;
        readCancelled_=cancelled;readCancelContext_=context;
        sqlite3_progress_handler(db_,1000,ReadDeadline,this);
    }
    Statement Prepare(const char* sql) { return Statement(db_, sql); }
    void Exec(const char* sql) {
        char* error = nullptr;
        const int rc = sqlite3_exec(db_, sql, nullptr, nullptr, &error);
        if (rc != SQLITE_OK) {
            try {
                std::string message = error ? error : sqlite3_errmsg(db_);
                sqlite3_free(error);
                error = nullptr;
                throw Error(rc, "SQL: " + message);
            } catch (...) {
                sqlite3_free(error);
                throw;
            }
        }
        sqlite3_free(error);
    }
    std::int64_t Scalar(const char* sql) {
        auto query = Prepare(sql);
        if (!query.Step() || query.IsNull(0))
            throw Error(SQLITE_ERROR, "Missing scalar result");
        const auto result = query.Integer(0);
        if (query.Step()) throw Error(SQLITE_ERROR, "Multiple scalar results");
        return result;
    }
    void Verify() {
        auto check = Prepare("PRAGMA integrity_check");
        if (!check.Step() || check.Text(0) != "ok" || check.Step())
            throw Error(SQLITE_CORRUPT, "Database integrity check failed");
        auto foreign = Prepare("PRAGMA foreign_key_check");
        if (foreign.Step())
            throw Error(SQLITE_CONSTRAINT_FOREIGNKEY, "Database foreign key check failed");
    }
    // Commands must finish their transaction and reset/finalize all active
    // statements before publication or checkpoint. A swallowed rollback
    // failure must not leave an apparently successful reusable connection.
    void RequireIdle(){
        if(!sqlite3_get_autocommit(db_))
            throw Error(SQLITE_MISUSE,"Repository command left an open transaction");
        for(auto* statement=sqlite3_next_stmt(db_,nullptr);statement;statement=sqlite3_next_stmt(db_,statement))
            if(sqlite3_stmt_busy(statement))
                throw Error(SQLITE_MISUSE,"Repository command left an active statement");
    }
    // Never delete or copy WAL sidecars by hand. A busy reader can pin
    // committed frames; report incomplete checkpoint and keep them intact.
    bool Checkpoint() {
        RequireIdle();
        int frames=0,done=0;
        const int rc=sqlite3_wal_checkpoint_v2(db_,"main",SQLITE_CHECKPOINT_TRUNCATE,&frames,&done);
        if((rc&0xff)==SQLITE_BUSY)return false;
        Check(db_,rc,"WAL checkpoint");
        return frames==done;
    }
    // The caller owns an unpublished, fresh destination. Publish the backup
    // only after successful verification; never overwrite the active file.
    void BackupTo(Connection& destination) {
        if (&destination == this ||
            destination.Scalar("SELECT count(*) FROM sqlite_schema") != 0)
            throw Error(SQLITE_MISUSE, "Backup requires a distinct empty destination");
        auto* backup = sqlite3_backup_init(destination.db_, "main", db_, "main");
        if (!backup) {
            const int rc = sqlite3_errcode(destination.db_);
            throw Error(rc == SQLITE_OK ? SQLITE_ERROR : rc, "Cannot initialize backup");
        }
        const int step = sqlite3_backup_step(backup, -1);
        const int finish = sqlite3_backup_finish(backup);
        if (step != SQLITE_DONE) Check(destination.db_, step, "backup step");
        Check(destination.db_, finish, "backup finish");
        destination.Verify();
    }
};

class Transaction {
    Connection& db_;
    bool active_ = true;
public:
    enum class Mode { Write, Read };
    explicit Transaction(Connection& db,Mode mode=Mode::Write) : db_(db) {
        db_.Exec(mode==Mode::Write?"BEGIN IMMEDIATE":"BEGIN");
    }
    ~Transaction() {
        if (active_) {
            try { db_.Exec("ROLLBACK"); } catch (...) {}
        }
    }
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;
    void Commit() {
        if (!active_) throw Error(SQLITE_MISUSE, "Transaction already committed");
        db_.Exec("COMMIT");
        active_ = false;
    }
};

// Each migration callback owns exactly one schema transition. Application ID
// prevents an unrelated or uninitialized nonempty DB from being adopted.
template<class Upgrade>
void Migrate(Connection& db, int applicationId, int target, Upgrade upgrade) {
    if (applicationId <= 0 || target <= 0)
        throw Error(SQLITE_MISUSE, "Invalid schema identity/version");
    Transaction tx(db);
    const auto id = db.Scalar("PRAGMA application_id");
    auto version = db.Scalar("PRAGMA user_version");
    if (version < 0 || version > target ||
        (id != applicationId && (id != 0 || version != 0 ||
           db.Scalar("SELECT count(*) FROM sqlite_schema") != 0)))
        throw Error(SQLITE_NOTADB, "Unexpected database identity or schema version");
    if (id == 0)
        db.Exec(("PRAGMA application_id=" + std::to_string(applicationId)).c_str());
    while (version < target) {
        upgrade(db, static_cast<int>(version + 1));
        ++version;
        db.Exec(("PRAGMA user_version=" + std::to_string(version)).c_str());
    }
    db.Verify();
    tx.Commit();
}

} // namespace AlterEgo::Database
