#include "ComposableReadProjection.h"
#include "ComposableLoadouts.h"
#include "GW2API.h"
#include "SkillEditTypes.h"
#include <map>
#include <utility>
namespace AlterEgo::LibraryView {
namespace {
    std::map<std::pair<std::string,std::string>,int> ComponentUsageIndex;
    std::map<std::pair<std::string,std::string>,std::vector<std::string>> ComponentEffectiveLoadouts;
    std::map<std::string,AlterEgo::Composable::SkillProfessionEvidence> ComponentSkillOwners;
    AlterEgo::Composable::Document ComponentReferenceGraph;
    bool ComponentReferenceGraphValid=false;
    uint64_t ComponentProjectionGeneration=0;
}
// Revision-scoped derived read projection, not a persistent owner.
// Reuse the graph already parsed for usage/ownership indexes to qualify
// reference candidates against exactly the same saved graph as commit.

const ComponentJson& ComponentUISnapshot(bool renew) {
    static ComponentJson cached = ComponentJson::object();
    static uint64_t previousRevision = 0;
    const uint64_t revision = AlterEgo::GW2API::GetBuildLibraryRevision();
    if (renew || revision != previousRevision || !cached.contains("loadouts")) {
        ComponentJson latest;
        if (AlterEgo::GW2API::GetComposableLoadouts(latest))
            cached = std::move(latest);
        else cached = ComponentJson::object();
        ComponentUsageIndex.clear();ComponentEffectiveLoadouts.clear();
        ComponentReferenceGraph={};std::string error;
        ComponentSkillOwners.clear();
        ComponentReferenceGraphValid=AlterEgo::Composable::FromJson(cached,ComponentReferenceGraph,error);
        if(ComponentReferenceGraphValid){
            const auto& graph=ComponentReferenceGraph;
            for(const auto& l:graph.loadouts)for(const auto& [kind,id]:AlterEgo::Composable::EffectiveRefs(graph,l))
                ComponentEffectiveLoadouts[{kind,id}].push_back(l.id);
            const auto group=graph.components.find("skills");
            if(group!=graph.components.end())for(const auto& part:group->second)
                ComponentSkillOwners[part.id]=AlterEgo::Composable::SkillsOwnerEvidence(graph,part.id);
        }else ComponentReferenceGraph={};
        if (cached.contains("loadouts")) for (const auto& l : cached.at("loadouts"))
            if (l.contains("refs") && l.at("refs").is_object())
                for (auto ref=l.at("refs").begin(); ref!=l.at("refs").end(); ++ref)
                    if(ref.value().is_string()) ++ComponentUsageIndex[{ref.key(),ref.value().get<std::string>()}];
        if(cached.contains("equipment_sets"))for(const auto& set:cached.at("equipment_sets"))
            for(auto ref=set.at("refs").begin();ref!=set.at("refs").end();++ref)
                ++ComponentUsageIndex[{ref.key(),ref.value().get<std::string>()}];
        previousRevision = revision;
        ++ComponentProjectionGeneration;
    }
    return cached;
}

int ComponentUIUsage(const ComponentJson& doc, const std::string& kind,
                             const std::string& id) {
    (void)doc;
    const auto it=ComponentUsageIndex.find({kind,id});
    return it==ComponentUsageIndex.end()?0:it->second;
}
const std::vector<std::string>& ComponentUIEffectiveLoadoutIds(const std::string& kind,const std::string& id) {
    static const std::vector<std::string> empty;
    const auto it=ComponentEffectiveLoadouts.find({kind,id});
    return it==ComponentEffectiveLoadouts.end()?empty:it->second;
}
int ComponentUIEffectiveLoadoutCount(const std::string& kind,const std::string& id) {
    return static_cast<int>(ComponentUIEffectiveLoadoutIds(kind,id).size());
}
std::string ComponentUIProfession(const std::string& kind,const ComponentJson& data,const std::string& id){
    if(AlterEgo::Composable::IsCompanionKind(kind))return AlterEgo::Composable::CompanionProfession(kind);
    if(kind=="base_build")return data.value("profession",std::string());
    if(kind!="skills")return {};
    const auto stored=AlterEgo::Composable::StoredSkillsProfession(data);
    if(!stored.empty())return stored;
    const auto it=ComponentSkillOwners.find(id);
    return it==ComponentSkillOwners.end()?std::string{}:it->second.profession;
}

const Composable::SkillProfessionEvidence* ComponentSkillOwner(const std::string& id){
    const auto it=ComponentSkillOwners.find(id);
    return it==ComponentSkillOwners.end()?nullptr:&it->second;
}
const Composable::Document& ComponentGraph(){return ComponentReferenceGraph;}
bool ComponentGraphValid(){return ComponentReferenceGraphValid;}
uint64_t ComponentProjectionRevision(){return ComponentProjectionGeneration;}
const ComponentJson* ComponentUIFind(const ComponentJson& doc,
                                            const std::string& kind,
                                            const std::string& id) {
    if (!doc.contains("components") || !doc["components"].is_object()) return nullptr;
    auto collection = doc["components"].find(kind);
    if (collection == doc["components"].end() || !collection->is_array())
        return nullptr;
    for (const auto& item : *collection)
        if (item.is_object() && item.value("id", std::string()) == id) return &item;
    return nullptr;
}

std::vector<std::array<uint32_t,3>> ComponentStanceOwnerSpecs(const std::string& kind,const std::string& id,const std::optional<std::string>& privateOwner){
    std::vector<std::array<uint32_t,3>> out;
    if(kind!="legends"||id.empty())return out;
    const auto& doc=ComponentUISnapshot(false);
    if(!doc.contains("loadouts"))return out;
    for(const auto& owner:doc.at("loadouts")){
        if(privateOwner&&owner.value("id",std::string())!=*privateOwner)continue;
        const auto refs=owner.value("refs",ComponentJson::object());
        if(refs.value(kind,std::string())!=id)continue;
        const auto* base=ComponentUIFind(doc,"base_build",refs.value("base_build",std::string()));
        out.push_back(base?AlterEgo::SkillEdit::ContextSpecializations(base->at("data")):std::array<uint32_t,3>{});
    }
    return out;
}

}
