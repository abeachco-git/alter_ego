#pragma once
#include <algorithm>
#include <cstdint>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>
#include <nlohmann/json.hpp>
#include "PublicSourceRows.h"
#include "HttpClient.h"
#include <optional>
#include <chrono>
#include "RefreshPrimitives.h"

namespace AlterEgo::AchievementNames {
using Json = nlohmann::json;
inline constexpr int64_t RefreshInterval = 86400;
inline constexpr int64_t RetryInterval = 300;
inline constexpr size_t BatchSize = 200;
// A neutral admission or cancellation never replaces qualified retry evidence.
// In a mixed retrieval, an independently established failure survives a neutral batch.
struct RetrievalEvidence {
    bool failed=false;
    bool RetainCoverage(bool neutral,bool complete) const noexcept {return neutral&&!complete&&!failed;}
    void Unqualified(const Skinventory::HttpResponse& reply) noexcept {
        failed|=reply.HasFailureEvidence();
    }
};
inline void ApplyNameIndexOutcome(std::string& priorError,int64_t& retryAt,const std::string& error,bool neutral,int64_t now){
    if(neutral)return;
    priorError=error;retryAt=error.empty()?0:now+RetryInterval;
}
// The browser's existing daily-reset check and strict five-minute local
// admission pacing share one policy. Pacing is not a retrieval failure.
inline RefreshEngine::Eligibility GroupEligibility(bool available,int64_t success,int64_t resetEpoch,
        int64_t now,std::chrono::steady_clock::time_point lastAttempt,std::chrono::steady_clock::time_point steadyNow){
    namespace F=RefreshEngine;
    constexpr int64_t day=86400;
    const bool stale=!available||success<resetEpoch;
    // Existing admission compares the observation to the latest reset;
    // even a future observation must wait until the reset strictly exceeds it.
    const auto nextReset=stale?now:F::AddSeconds(success-(success-resetEpoch)%day,day);
    F::Eligibility result=stale?F::Eligibility{F::WaitReason::Due,now,true}:
        F::Eligibility{F::WaitReason::Current,nextReset,false};
    if(lastAttempt!=std::chrono::steady_clock::time_point{}&&steadyNow-lastAttempt<=std::chrono::minutes(5)){
        const auto remaining=std::chrono::minutes(5)-(steadyNow-lastAttempt);
        const auto seconds=std::chrono::duration_cast<std::chrono::seconds>(remaining).count()+1;
        result=F::PaceDeferred(result,F::AddSeconds(now,seconds),now);
    }
    return result;
}
inline constexpr int64_t DefinitionFreshness = 30LL*86400;
inline bool DefinitionFresh(int64_t requestMicroseconds,int64_t nowSeconds){
    const auto seconds=requestMicroseconds/1000000;
    return seconds>0&&seconds<=nowSeconds&&nowSeconds-seconds<DefinitionFreshness;
}
struct CategoryDemand {
    std::string account;
    uint64_t credentialGeneration=0,revision=0,catalogRevision=0;
    uint32_t category=0;
    bool automatic=true;
    bool Matches(const std::string& currentAccount,uint64_t currentCredential,uint64_t currentRevision,
                 uint64_t currentCatalog,uint32_t currentCategory)const{
        return !account.empty()&&account==currentAccount&&credentialGeneration==currentCredential&&
            revision==currentRevision&&catalogRevision==currentCatalog&&category!=0&&category==currentCategory;
    }
};

inline uint32_t Id(const Json& value) {
    if (!value.is_number_integer()) throw std::runtime_error("Invalid achievement ID");
    if (!value.is_number_unsigned() && value.get<int64_t>() <= 0)
        throw std::runtime_error("Invalid achievement ID");
    const auto id = value.get<uint64_t>();
    if (!id || id > std::numeric_limits<uint32_t>::max())
        throw std::runtime_error("Invalid achievement ID");
    return static_cast<uint32_t>(id);
}

inline std::vector<uint32_t> ParseIds(const Json& response) {
    if (!response.is_array() || response.empty() || response.size()>250000)
        throw std::runtime_error("Empty or invalid achievement list");
    // An index is a set of identities. Identical repeats add no new evidence.
    std::set<uint32_t> ids;
    for (const auto& item : response)ids.insert(Id(item));
    return {ids.begin(), ids.end()};
}

// Exact ID coverage is distinct from eligibility for a name search.
// Only call ObserveCommittedName with a qualified, committed observation.
template<class NameMap>
void ObserveCommittedName(NameMap& known,uint32_t id,const std::string& name){
    if(id)known.insert_or_assign(id,name);
}
inline bool SearchableName(const std::string& name){return !name.empty();}
inline std::string DisplayName(uint32_t id,const std::string& name){
    return SearchableName(name)?name:"Achievement #"+std::to_string(id);
}

template<class NameMap>
std::vector<uint32_t> Plan(const std::vector<uint32_t>& ids, const NameMap& known, bool full) {
    std::vector<uint32_t> result;
    for (auto id : ids) {
        const auto it = known.find(id);
        if (full || it == known.end()) result.push_back(id);
    }
    return result;
}

inline void ValidateBatch(const std::vector<uint32_t>& requested, const Json& response) {
    if (!response.is_array() || response.size() != requested.size())
        throw std::runtime_error("Incomplete achievement batch");
    std::set<uint32_t> expected(requested.begin(), requested.end());
    if (expected.size() != requested.size()) throw std::runtime_error("Duplicate request ID");
    for (const auto& row : response) {
        if (!row.is_object() || !expected.erase(Id(row.at("id"))) ||
            !row.at("name").is_string())
            throw std::runtime_error("Invalid achievement definition");
    }
    if (!expected.empty()) throw std::runtime_error("Missing achievement IDs");
}

// Validate both complete public catalogs before replacing a working projection.
// Categories can legitimately be ungrouped and membership can overlap.
inline void ValidateGroupCatalog(const Json& groups, const Json& categories,bool complete=true) {
    if (!groups.is_array() || !categories.is_array() || (complete&&(groups.empty()||categories.empty())))
        throw std::runtime_error("Incomplete achievement group/category catalog");
    std::set<uint32_t> categoryIds;
    for (const auto& category : categories) {
        if (!category.is_object() || !categoryIds.insert(Id(category.at("id"))).second ||
            !category.at("name").is_string() ||
            !category.at("achievements").is_array())
            throw std::runtime_error("Invalid achievement category");
        std::set<uint32_t> members;
        for (const auto& id : category.at("achievements"))
            if (!members.insert(Id(id)).second) throw std::runtime_error("Duplicate achievement membership");
    }
    std::set<std::string> groupIds;
    for (const auto& group : groups) {
        const auto id = group.at("id").get<std::string>();
        if (id.empty() || !groupIds.insert(id).second ||
            !group.at("name").is_string() ||
            !group.at("categories").is_array())
            throw std::runtime_error("Invalid achievement group");
        std::set<uint32_t> members;
        for (const auto& value : group.at("categories")) {
            const auto categoryId = Id(value);
            if ((complete&&!categoryIds.count(categoryId)) || !members.insert(categoryId).second)
                throw std::runtime_error("Missing or duplicate group membership");
        }
    }
}
// Canonical durable projection of the currently requested (unversioned)
// API group/category schemas. Keep presentation overrides out of persistence.
inline Json ProjectGroupCatalog(const Json& groups,const Json& categories,bool complete=true){
    ValidateGroupCatalog(groups,categories,complete);
    Json groupRows=Json::array(),categoryRows=Json::object();
    for(const auto& row:groups)
        groupRows.push_back({{"id",row.at("id")},{"name",row.at("name")},
            {"description",row.value("description",std::string{})},{"order",row.value("order",0)},
            {"categories",row.at("categories")}});
    std::stable_sort(groupRows.begin(),groupRows.end(),[](const Json& a,const Json& b){return a.at("order").get<int>()<b.at("order").get<int>();});
    for(const auto& row:categories){
        const auto id=Id(row.at("id"));
        categoryRows[std::to_string(id)]={{"id",id},{"name",row.at("name")},
            {"description",row.value("description",std::string{})},{"order",row.value("order",0)},
            {"icon_url",row.value("icon",std::string{})},{"achievements",row.at("achievements")}};
    }
    return {{"groups",std::move(groupRows)},{"categories",std::move(categoryRows)}};
}
// A missing category definition is not evidence that its source membership
// was removed. Keep the exact reported IDs; readers can ignore unknown targets.
inline std::string GroupId(const Json& value){auto id=value.get<std::string>();if(id.empty()||id.size()>128)throw std::runtime_error("Invalid group ID");return id;}
template<class T,class Identify>
std::optional<std::set<T>> GroupIndex(const Json& raw,Identify identify){
    if(!raw.is_array()||raw.empty()||raw.size()>250000)return std::nullopt;
    try{std::set<T> ids;for(const auto& v:raw)ids.insert(identify(v));return ids;}catch(const std::exception&){return std::nullopt;}
}
struct GroupObservation{Json projection,groupIds,categoryIds,observedGroups,observedCategories;bool complete=false,groupsQualified=false,categoriesQualified=false,sourceComplete=false,membershipInvalid=false;};
inline PublicSource::Normalized NormalizeGroupRows(const std::optional<std::set<std::string>>& index,const Json& groups){
    return PublicSource::Normalize("achievement groups",index?&*index:nullptr,groups.is_array()?groups:Json::array(),GroupId,[](const Json& row){
        (void)ProjectGroupCatalog(Json::array({row}),Json::array(),false);return row;});
}
inline PublicSource::Normalized NormalizeCategoryRows(const std::optional<std::set<uint32_t>>& index,const Json& categories){
    return PublicSource::Normalize("achievement categories",index?&*index:nullptr,categories.is_array()?categories:Json::array(),Id,[](const Json& row){
        (void)ProjectGroupCatalog(Json::array(),Json::array({row}),false);return row;});
}
inline GroupObservation QualifyGroupCatalog(const std::optional<std::set<std::string>>& gi,const std::optional<std::set<uint32_t>>& ci,
    const PublicSource::Normalized& g,const PublicSource::Normalized& c,bool stable=true){
    GroupObservation out;
    out.groupIds=gi?Json(*gi):Json(nullptr);out.categoryIds=ci?Json(*ci):Json(nullptr);
    out.observedGroups=Json::array();out.observedCategories=Json::array();
    for(const auto& row:g.rows)out.observedGroups.push_back(row.at("id"));
    for(const auto& row:c.rows)out.observedCategories.push_back(row.at("id"));
    out.groupsQualified=g.complete;out.categoriesQualified=c.complete;
    const bool exact=gi&&ci&&g.complete&&c.complete;
    if(exact)try{ValidateGroupCatalog(g.rows,c.rows);}catch(const std::exception&){out.membershipInvalid=true;}
    out.sourceComplete=exact&&!out.membershipInvalid;
    out.complete=stable&&out.sourceComplete;
    out.projection=ProjectGroupCatalog(g.rows,c.rows,out.complete);
    return out;
}
inline GroupObservation NormalizeGroupCatalog(const Json& groupIndex,const Json& groups,const Json& categoryIndex,const Json& categories,bool stable=true){
    const auto gi=GroupIndex<std::string>(groupIndex,GroupId);
    const auto ci=GroupIndex<uint32_t>(categoryIndex,Id);
    return QualifyGroupCatalog(gi,ci,NormalizeGroupRows(gi,groups),NormalizeCategoryRows(ci,categories),stable);
}
// Canonical merge for incomplete observations. Seed admission keeps already
// present local records; a runtime observation replaces only its valid rows.
inline Json MergeGroupProjection(const Json& prior,const Json& incoming,bool localWins){
    auto out=prior;
    auto& groups=out.at("groups");auto& categories=out.at("categories");
    for(const auto& row:incoming.at("groups")){
        auto it=std::find_if(groups.begin(),groups.end(),[&](const Json& old){return old.at("id")==row.at("id");});
        if(it==groups.end())groups.push_back(row);else if(!localWins)*it=row;
    }
    for(const auto& [id,row]:incoming.at("categories").items())
        if(!localWins||!categories.contains(id))categories[id]=row;
    std::stable_sort(groups.begin(),groups.end(),[](const Json& a,const Json& b){return a.at("order").get<int>()<b.at("order").get<int>();});
    return out;
}
// Compare ids=all against the independently returned public ID list.
template<class IdType>
inline void ValidateCatalogIdentities(const Json& ids, const Json& rows) {
    if (!ids.is_array() || ids.empty() || !rows.is_array() || ids.size()!=rows.size())
        throw std::runtime_error("Incomplete catalog ID coverage");
    std::set<IdType> expected;
    const auto read=[](const Json& value)->IdType {
        if constexpr (std::is_same_v<IdType,uint32_t>) return Id(value);
        else {
            auto id=value.get<std::string>();
            if(id.empty()) throw std::runtime_error("Empty catalog ID");
            return id;
        }
    };
    for(const auto& id:ids) if(!expected.insert(read(id)).second) throw std::runtime_error("Duplicate catalog ID");
    for(const auto& row:rows) if(!expected.erase(read(row.at("id")))) throw std::runtime_error("Unexpected catalog ID");
    if(!expected.empty()) throw std::runtime_error("Missing catalog IDs");
}

inline bool Due(int64_t verifiedAt, int64_t now, int64_t retryAt, bool automatic) {
    if (now < retryAt) return false;
    // First catalog initialization is lazy on entry, not an automatic startup scan.
    if (verifiedAt <= 0) return true;
    return automatic && (now < verifiedAt || now - verifiedAt >= RefreshInterval);
}
} // namespace AlterEgo::AchievementNames
