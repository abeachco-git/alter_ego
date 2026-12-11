#include "Database.h"

namespace AlterEgo::Database {
void Check(sqlite3* db, int rc, const char* operation) {
if (rc != SQLITE_OK)
    throw Error(rc, std::string(operation) + ": " +
        (db ? sqlite3_errmsg(db) : sqlite3_errstr(rc)));
}

Statement::Statement(sqlite3* db, const char* sql) : db_(db) {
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

Statement::~Statement() { sqlite3_finalize(stmt_); }

void Statement::Bind(int index, std::int64_t value) {
    Check(db_, sqlite3_bind_int64(stmt_, index, value), "bind integer");Mark(index);
}

void Statement::Bind(int index, const std::string& value) {
    if (value.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        throw Error(SQLITE_TOOBIG, "Text binding exceeds size limit");
    Check(db_, sqlite3_bind_text(stmt_, index, value.data(),
        static_cast<int>(value.size()), SQLITE_TRANSIENT), "bind text");Mark(index);
}

void Statement::BindReal(int index,double value) {
    Check(db_, sqlite3_bind_double(stmt_,index,value), "bind real");Mark(index);
}

double Statement::Real(int column) const {return sqlite3_column_double(stmt_,column);}

void Statement::BindNull(int index) {
    Check(db_, sqlite3_bind_null(stmt_, index), "bind null");Mark(index);
}

bool Statement::Step() {
    if(std::find(bound_.begin(),bound_.end(),false)!=bound_.end())throw Error(SQLITE_MISUSE,"Missing SQL parameter binding");
    const int rc = sqlite3_step(stmt_);
    if (rc == SQLITE_ROW) return true;
    if (rc == SQLITE_DONE) return false;
    Check(db_, rc, "step");
    return false;
}

void Statement::Execute() {
    if (Step()) throw Error(SQLITE_MISUSE, "Expected no result rows");
}

void Statement::Reset() {
    Check(db_, sqlite3_reset(stmt_), "reset");
    Check(db_, sqlite3_clear_bindings(stmt_), "clear bindings");
    std::fill(bound_.begin(),bound_.end(),false);
}

bool Statement::IsNull(int column) const {
    return sqlite3_column_type(stmt_, column) == SQLITE_NULL;
}

std::int64_t Statement::Integer(int column) const {
    return sqlite3_column_int64(stmt_, column);
}

std::string Statement::Text(int column) const {
    const auto* value = sqlite3_column_text(stmt_, column);
    const int size = sqlite3_column_bytes(stmt_, column);
    if (!value) {
        if (!IsNull(column)) throw Error(SQLITE_NOMEM, "Read text");
        return {};
    }
    return std::string(reinterpret_cast<const char*>(value),
                       static_cast<std::size_t>(size));
}

int Connection::ReadDeadline(void* context) noexcept {
    auto* self=static_cast<Connection*>(context);
    return (std::chrono::steady_clock::now()>=self->readDeadline_||
            (self->readCancelled_&&self->readCancelled_(self->readCancelContext_)))?1:0;
}

Connection::Connection(const std::string& utf8Path, OpenMode mode,
                    std::optional<ExpectedSchema> expected,
                    JournalMode journalMode,
                    SyncMode syncMode) {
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
    try {
        {
            Timing::Span timing(Timing::reopening?"SQLite connection reopening":"SQLite connection construction");
            const int rc = sqlite3_open_v2(utf8Path.c_str(), &db_, flags, nullptr);
            Check(db_, rc, "open");
        }
        Check(db_, sqlite3_extended_result_codes(db_, 1), "extended errors");
        Check(db_, sqlite3_busy_timeout(db_, 1500), "busy timeout");
        Check(db_, sqlite3_db_config(db_, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr),
              "defensive mode");
        Exec("PRAGMA foreign_keys=ON; PRAGMA trusted_schema=OFF;");
        if (Scalar("PRAGMA foreign_keys") != 1)
            throw Error(SQLITE_ERROR, "Foreign key enforcement unavailable");
        if (expected) {
            Timing::Span timing("schema and compatibility validation");
            if (expected->applicationId <= 0 || expected->version <= 0 ||
                expected->minimumWritableVersion<0 || expected->minimumWritableVersion>expected->version)
                throw Error(SQLITE_MISUSE, "Invalid expected database schema");
            const auto id = Scalar("PRAGMA application_id");
            const auto version = Scalar("PRAGMA user_version");
            const bool predecessor=mode!=OpenMode::ReadOnly&&expected->minimumWritableVersion>0&&
                version>=expected->minimumWritableVersion&&version<expected->version;
            if (id == expected->applicationId && (version == expected->version||predecessor)) {
                if (expected->validateLayout) expected->validateLayout(*this);
                if (expected->verify) Verify();
            } else if (!(mayInitialize && id == 0 && version == 0 &&
                         Scalar("SELECT count(*) FROM sqlite_schema") == 0)) {
                throw Error(SQLITE_NOTADB,
                    "Unexpected database identity or schema version; archive/reset manually. Existing database retained.");
            }
        }
        Timing::Span configuration("SQLite connection configuration");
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

Connection::~Connection() { sqlite3_close_v2(db_); }

void Connection::ObserveRowChanges(RowChangeHook callback,void* context) {
    sqlite3_update_hook(db_,callback,context);
}

void Connection::BoundUntrustedRead(std::chrono::seconds duration,bool (*cancelled)(void*) noexcept,void* context) {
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

Statement Connection::Prepare(const char* sql) { return Statement(db_, sql); }

void Connection::Exec(const char* sql) {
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

std::int64_t Connection::Scalar(const char* sql) {
    auto query = Prepare(sql);
    if (!query.Step() || query.IsNull(0))
        throw Error(SQLITE_ERROR, "Missing scalar result");
    const auto result = query.Integer(0);
    if (query.Step()) throw Error(SQLITE_ERROR, "Multiple scalar results");
    return result;
}

void Connection::Verify() {
    auto check = Prepare("PRAGMA integrity_check");
    if (!check.Step() || check.Text(0) != "ok" || check.Step())
        throw Error(SQLITE_CORRUPT, "Database integrity check failed");
    auto foreign = Prepare("PRAGMA foreign_key_check");
    if (foreign.Step())
        throw Error(SQLITE_CONSTRAINT_FOREIGNKEY, "Database foreign key check failed");
}

void Connection::RequireIdle(){
    if(!sqlite3_get_autocommit(db_))
        throw Error(SQLITE_MISUSE,"Repository command left an open transaction");
    for(auto* statement=sqlite3_next_stmt(db_,nullptr);statement;statement=sqlite3_next_stmt(db_,statement))
        if(sqlite3_stmt_busy(statement))
            throw Error(SQLITE_MISUSE,"Repository command left an active statement");
}

bool Connection::Checkpoint() {
    RequireIdle();
    int frames=0,done=0;
    const int rc=sqlite3_wal_checkpoint_v2(db_,"main",SQLITE_CHECKPOINT_TRUNCATE,&frames,&done);
    if((rc&0xff)==SQLITE_BUSY)return false;
    Check(db_,rc,"WAL checkpoint");
    return frames==done;
}

void Connection::BackupTo(Connection& destination) {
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

Transaction::Transaction(Connection& db,Mode mode) : db_(db) {
    db_.Exec(mode==Mode::Write?"BEGIN IMMEDIATE":"BEGIN");
}

Transaction::~Transaction() {
    if (active_) {
        try { db_.Exec("ROLLBACK"); } catch (...) {}
    }
}

void Transaction::Commit() {
    if (!active_) throw Error(SQLITE_MISUSE, "Transaction already committed");
    db_.Exec("COMMIT");
    active_ = false;
}
}
