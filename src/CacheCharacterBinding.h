#pragma once
#include "Database.h"
#include "CharacterIdentityRuntime.h"

namespace AlterEgo::Cache {
// Exact cached identity; the caller also owns the current credential gate.
inline bool MatchesCharacterBinding(Database::Connection& db,const CharacterIdentity::Address& a){
    if(!CharacterIdentity::Text(a.account)||!CharacterIdentity::Text(a.name)||
       a.binding.id<=0||a.binding.revision<0||!a.credentialGeneration)return false;
    auto q=db.Prepare("SELECT 1 FROM cache_character_bindings WHERE account=? AND name=? AND local_id=? AND binding_revision=? AND created=? AND profession=? AND race=?");
    q.Bind(1,a.account);q.Bind(2,a.name);q.Bind(3,a.binding.id);q.Bind(4,a.binding.revision);
    q.Bind(5,a.binding.evidence.created);q.Bind(6,a.binding.evidence.profession);q.Bind(7,a.binding.evidence.race);
    return q.Step();
}
}
