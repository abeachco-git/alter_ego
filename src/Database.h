#pragma once
// SQLite connection, statement and transaction ownership. No Nexus or UI calls.
// One owning thread per connection; do not share a statement across threads.
// Statements and transactions must be destroyed before their connection.
#include "RepositoryTiming.h"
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

void Check(sqlite3* db, int rc, const char* operation);

class Statement {
    sqlite3* db_;
    sqlite3_stmt* stmt_ = nullptr;
    std::vector<bool> bound_;
    void Mark(int index){bound_.at(static_cast<std::size_t>(index-1))=true;}
public:
    Statement(sqlite3* db, const char* sql);
    ~Statement();
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;
    Statement(Statement&&) = delete;
    Statement& operator=(Statement&&) = delete;

    void Bind(int index, std::int64_t value);
    void Bind(int index, const std::string& value);
    void BindReal(int index,double value);
    double Real(int column) const;
    void BindNull(int index);
    bool Step();
    void Execute();
    void Reset();
    bool IsNull(int column) const;
    std::int64_t Integer(int column) const;
    std::string Text(int column) const;
};

class Connection {
    sqlite3* db_ = nullptr;
    std::chrono::steady_clock::time_point readDeadline_{};
    bool (*readCancelled_)(void*) noexcept=nullptr;
    void* readCancelContext_=nullptr;
    static int ReadDeadline(void* context) noexcept;
public:
    enum class OpenMode { Existing, Create, ReadOnly };
    enum class JournalMode { Delete, Wal };
    // FULL is the durable default. NORMAL is explicitly selected only for
    // rebuildable WAL caches; standalone staging and recovery stay FULL.
    enum class SyncMode { Normal=1, Full=2 };
    // Opt-in exact schema preflight for clean baseline owners. Check before
    // configuring a writable journal; never adopt an existing blank file.
    struct ExpectedSchema {
        int applicationId; int version; bool verify = true;
        void (*validateLayout)(Connection&) = nullptr;
        // Only a specifically migrating owner may admit an older revision.
        // Read-only opens and all existing exact callers remain exact.
        int minimumWritableVersion = 0;
    };
    explicit Connection(const std::string& utf8Path, OpenMode mode,
                        std::optional<ExpectedSchema> expected = std::nullopt,
                        JournalMode journalMode = JournalMode::Delete,
                        SyncMode syncMode = SyncMode::Full);
    ~Connection();
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    Connection(Connection&&) = delete;
    Connection& operator=(Connection&&) = delete;

    // Optional connection-local observation hook. Callbacks must be noexcept,
    // must not reenter SQLite, and are invalidation signals, not commit proof.
    using RowChangeHook=void(*)(void*,int,const char*,const char*,sqlite3_int64);
    void ObserveRowChanges(RowChangeHook callback,void* context=nullptr);
    // Only explicitly opted-in untrusted read-only connections use this budget.
    // It is installed before schema inspection/integrity checks. The caller
    // owns the private staged file; no write/attach operations are authorized.
    void BoundUntrustedRead(std::chrono::seconds duration,bool (*cancelled)(void*) noexcept=nullptr,void* context=nullptr);
    Statement Prepare(const char* sql);
    void Exec(const char* sql);
    std::int64_t Scalar(const char* sql);
    void Verify();
    // Commands must finish their transaction and reset/finalize all active
    // statements before publication or checkpoint. A swallowed rollback
    // failure must not leave an apparently successful reusable connection.
    void RequireIdle();
    // Never delete or copy WAL sidecars by hand. A busy reader can pin
    // committed frames; report incomplete checkpoint and keep them intact.
    bool Checkpoint();
    // The caller owns an unpublished, fresh destination. Publish the backup
    // only after successful verification; never overwrite the active file.
    void BackupTo(Connection& destination);
};

class Transaction {
    Connection& db_;
    bool active_ = true;
public:
    enum class Mode { Write, Read };
    explicit Transaction(Connection& db,Mode mode=Mode::Write);
    ~Transaction();
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;
    void Commit();
};

// Each migration callback owns exactly one schema transition. Application ID
// prevents an unrelated or uninitialized nonempty DB from being adopted.
template<class Upgrade>
void Migrate(Connection& db, int applicationId, int target, Upgrade upgrade) {
    if (applicationId <= 0 || target <= 0)
        throw Error(SQLITE_MISUSE, "Invalid schema identity/version");
    Timing::Span timing("schema creation/migration and verification");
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
