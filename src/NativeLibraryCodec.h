#pragma once
// Internal relational adapter; only operations required by the canonical
// library repository are exposed. Payload fields and SQL binding helpers
// remain private to the compiled codec.
#include <nlohmann/json_fwd.hpp>
#include <cstddef>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>
namespace AlterEgo::Database {class Connection;class Statement;}
namespace AlterEgo::Composable {struct Component;struct Loadout;}
namespace AlterEgo::Fashion {struct Look;}
namespace AlterEgo::NativeLibrary::Codec {
using Json=nlohmann::json;
using Database::Connection;
using Database::Statement;
using Value=std::variant<std::string,std::int64_t,std::nullptr_t>;
using Keys=std::vector<Value>;
inline std::int64_t Number(size_t n) { return static_cast<std::int64_t>(n); }
void BindKeys(Statement& q,const Keys& keys);
void Run(Connection& db,const std::string& sql,const Keys& keys);
std::string LoadoutMetadataColumns();
void WritePayload(Connection& db,const std::string& kind,const Composable::Component& c);
Json ReadPayload(Connection& db,const std::string& kind,const std::string& id);
void WriteLoadout(Connection& db,const Composable::Loadout& l,size_t ordinal);
Composable::Loadout ReadLoadout(Connection& db,Statement& q);
void WriteFashion(Connection& db,const Fashion::Look& l,size_t ordinal);
Fashion::Look ReadFashion(Connection& db,Statement& q);
}
