#pragma once
#include "CharacterIdentityRuntime.h"
#include "CharacterLoadoutExpectation.h"
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>

namespace AlterEgo::CharacterLoadout {
struct PortableChoice {
    std::string account,name;
    CharacterIdentity::Evidence evidence;
    Choice choice;
    bool HasEvidence()const{return !evidence.created.empty();}
    bool operator<(const PortableChoice& o)const{
        return std::tie(account,name,evidence,choice.mode,choice.id)<std::tie(o.account,o.name,o.evidence,o.choice.mode,o.choice.id);
    }
};
using PortableChoices=std::set<PortableChoice>;
}

namespace AlterEgo::CharacterOrder {
using Ref=CharacterIdentity::Ref;
using RanksByRef=std::map<Ref,int64_t>;
struct PortableRank {
    std::string account,name;
    CharacterIdentity::Evidence evidence;
    int64_t rank=0;
    bool operator<(const PortableRank& o)const{
        return std::tie(account,name,evidence,rank)<std::tie(o.account,o.name,o.evidence,o.rank);
    }
};
using PortableRanks=std::set<PortableRank>;
}

namespace AlterEgo::PetOwnership {
enum class Manual : int { Unknown=0, Owned=1, NotOwned=2 };
enum class Status { Unknown, Observed, Owned, NotOwned };
struct Evidence {
    bool observed=false;
    Manual manual=Manual::Unknown;
    // Transient, exact current Live roster observation. Never serialized
    // into historical positive ownership or the user's manual choice.
    std::optional<bool> live{};
    Status State()const{
        if(live)return *live?Status::Observed:Status::NotOwned;
        if(manual==Manual::Owned)return Status::Owned;
        if(observed)return Status::Observed;
        return manual==Manual::NotOwned?Status::NotOwned:Status::Unknown;
    }
};
using Collection=std::map<uint32_t,Evidence>;

struct PortablePet {
    std::string account,name;
    CharacterIdentity::Evidence identity;
    uint32_t pet=0;
    Evidence ownership;
    bool operator<(const PortablePet& other)const{
        return std::tie(account,name,identity,pet,ownership.observed,ownership.manual)<
            std::tie(other.account,other.name,other.identity,other.pet,other.ownership.observed,other.ownership.manual);
    }
};
using PortablePets=std::set<PortablePet>;
}
