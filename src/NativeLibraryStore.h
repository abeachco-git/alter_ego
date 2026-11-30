#pragma once
#include "NativeLibrary.h"
#include "RepositoryWorker.h"
#include "StoragePaths.h"
#include <filesystem>
#include <mutex>

namespace AlterEgo::NativeLibrary {

using Paths = Storage::Paths;

// One runtime service owns a committed snapshot and persistent, thread-affine
// repository. Only explicit open/edit/backup commands wait for the owner;
// rendering reads the published in-memory graph. No SQL on the calling thread.
// The service lock serializes commands and publication, not database transactions.
class Store {
public:
    ~Store(){Close();}
    bool Open(const std::string& directory,std::string& error);
    bool Read(Snapshot& snapshot,std::string& error);
    bool Commit(const Snapshot& before,Snapshot after,std::string& error);
    bool Backup(const std::string& destination,std::string& error);
    bool Close(std::string* error=nullptr);
private:
    bool CloseUnlocked(std::string* error);
    std::mutex mutex_;
    std::unique_ptr<Database::RepositoryWorker<Repository>> worker_;
    std::string directory_;
    Snapshot snapshot_;
    bool loaded_=false;
};

Store& RuntimeStore();

// Only legacy imports/migration call this function: consolidate identical
// newly split records without removing any intentionally retained native IDs.
bool SplitLegacyExact(const Composable::Json& legacy,Composable::Document& output,
                      std::string& error);

} // namespace AlterEgo::NativeLibrary
