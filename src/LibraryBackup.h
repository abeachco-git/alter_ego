#pragma once
// Validated, selective backup/restore. No I/O, ZIP codec or migration
// implementations are exposed by this interface.
#include "NativeLibrary.h"
#include <cstddef>
#include <map>
#include <string>
namespace AlterEgo::Backup {
enum Group : unsigned { Builds = 1, Fashion = 2, Other = 4 };
using FileMap=std::map<std::string,std::string>;
struct Package {
    FileMap files;
    unsigned available = 0;
    size_t buildCount = 0, equipmentSetCount = 0;
    size_t fashionCount = 0;
    bool zip = false;
};

struct Plan {
    FileMap writeFiles;
    NativeLibrary::Snapshot before, after;
    bool libraryChanged=false;
    unsigned selected = 0;
    bool replace = false;
    size_t buildAdded = 0, buildSkipped = 0, equipmentSetAdded = 0, equipmentSetSkipped = 0;
    size_t fashionAdded = 0, fashionSkipped = 0, fashionSimilar = 0;
    size_t otherWritten = 0, otherSkipped = 0;
};

bool IsOtherJson(const std::string& name);
bool EndsWithIgnoreCase(std::string value, std::string suffix);
bool UserAsset(const std::string& name);
bool ValidateUserAsset(const std::string& name,const std::string& bytes,std::string& error);
bool SupportedName(const std::string& name);
unsigned GroupForName(const std::string& name);
bool Exists(const std::string& path);
std::string FilePath(const std::string& dir, const std::string& name);
bool ReadExisting(const std::string& dir, const std::string& name,
                         std::string& content, std::string& error);
nlohmann::json Manifest(const FileMap& files, unsigned mask);
bool IsJsonName(const std::string& name);
bool ValidateCollection(const std::string& name, const std::string& bytes,
                               size_t& count, std::string& error);
std::string PortableSession(const std::string& bytes);
std::string PortableSettings(const std::string& bytes);
bool Collect(const std::string& dir, unsigned selected, FileMap& files,
                    std::string& error);
bool ExportDestination(const std::string& dir,const std::string& destination,std::string& error);
bool Export(const std::string& dir, unsigned selected,
                   const std::string& destination, bool asZip, std::string& error);
std::string DetectOtherJsonType(const nlohmann::json& j);
bool ReadPackage(const std::string& source, Package& package, std::string& error);
bool Prepare(const std::string& dir, const Package& package,
                    unsigned selected, bool replace, Plan& plan, std::string& error);
bool WriteAtomic(const std::string& path,const std::string& bytes,std::string& error);
bool Apply(const std::string& dir, const Plan& plan,
                  std::string& recoveryFile, std::string& error);
}
