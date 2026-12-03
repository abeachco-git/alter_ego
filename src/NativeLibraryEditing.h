#pragma once
#include "NativeLibrary.h"
#include <unordered_map>

namespace AlterEgo::NativeLibrary {
using Composable::Json;

// Index a single staged snapshot for candidate and usage lookups. Candidate
// equality is verified independently of the fingerprint. The index never
// owns component data or becomes a second source of truth.
class EditIndex {
    const Composable::Document& doc_;
    std::map<std::string,std::unordered_map<std::string,std::vector<std::string>>> hashes_;
    std::map<std::pair<std::string,std::string>,std::vector<std::string>> users_;
public:
    explicit EditIndex(const Composable::Document& doc):doc_(doc) {
        for(const auto& [kind,parts]:doc.components)
            for(const auto& part:parts) hashes_[kind][ExactFingerprint(part.data)].push_back(part.id);
        for(const auto& l:doc.loadouts)
            for(const auto& [kind,id]:l.refs)users_[{kind,id}].push_back(l.id);
        for(const auto& set:doc.equipment_sets)
            for(const auto& [kind,id]:set.refs)users_[{kind,id}].push_back(set.id);
    }
    const std::vector<std::string>& Users(const std::string& kind,const std::string& id)const {
        static const std::vector<std::string> empty;
        auto i=users_.find({kind,id});return i==users_.end()?empty:i->second;
    }
    std::vector<Match> Matches(const std::string& kind,const Json& data,
                              const std::string& profession={},bool requireElite=false)const {
        std::vector<Match> out;
        if(kind=="skills"&&requireElite&&!Composable::StoredSkillsElite(data))return out;
        const auto group=hashes_.find(kind);
        if(group==hashes_.end()||(!profession.empty()&&!Composable::KindApplies(kind,profession)))return out;
        const auto bucket=group->second.find(ExactFingerprint(data));
        if(bucket==group->second.end())return out;
        for(const auto& id:bucket->second) {
            const auto* part=Composable::Find(doc_,kind,id);
            if(!part||!ExactContent(part->data,data))continue;
            const auto& users=Users(kind,id);
            // Do not share profession-sensitive skills across professions.
            if(kind=="skills") {
                const auto declared=Composable::StoredSkillsProfession(data);
                const auto expected=profession.empty()?declared:profession;
                if(expected.empty()||(!declared.empty()&&declared!=expected)||
                   Composable::VerifiedSkillsProfession(doc_,id)!=expected)continue;
            }
            out.push_back({id,part->name,static_cast<std::int64_t>(users.size())});
        }
        return out;
    }
};

// Native callers use the same persisted/legacy ownership evidence.
using Composable::VerifiedSkillsProfession;

// Explicit reuse is not just exact payload equality: every existing Skills
// owner and the proposed owner must have the same current qualified context.
void FilterCurrentLoadoutMatches(const Composable::Document& doc,const Composable::Loadout* owner,
    const std::string& kind,std::vector<Match>& matches,const Composable::SkillEliteContextLookup& context);

// An explicit choice in Copy & Edit changes only one reference. Check
// source identity, exact payload and profession again inside the transaction.
bool ReuseEditedForLoadout(Composable::Document& doc,
    const std::string& loadoutId,const std::string& kind,
    const std::string& source,const std::string& candidate,const Json& draft,
    std::string& error,const Composable::SkillEliteContextLookup& context={});

// Shared Base Build review uses the same exact owner-specific transition
// as commit. The plan is value-only, not a second store.
bool AppendBaseStanceTransition(Json& plan,const std::string& owner,const std::string& source,
    const Json& oldBase,const Json& newBase,const Json& original,
    const Composable::LegendEliteContextLookup& context,const Composable::LegendCanonical& canonical,
    std::string& error);
bool PlanBaseStanceTransitions(const Composable::Document& doc,const std::string& baseId,
    const Json& draft,const std::string& onlyOwner,const std::string& excludeOwner,
    const Composable::LegendEliteContextLookup& context,const Composable::LegendCanonical& canonical,
    Json& plan,std::string& error);
// Keep unaffected owners on the original component. Never overwrite a
// distinct manual edit. One subset copy serves all affected owners.
bool ApplyBaseStanceTransitions(Composable::Document& doc,const Json& plan,std::string& error,
    const Composable::ComponentNameLookup& lookup={});
bool ReviewedBaseStanceTransitions(const Composable::Document& doc,const std::string& baseId,
    const Json& draft,const std::string& onlyOwner,const Composable::LegendEliteContextLookup& context,
    const Composable::LegendCanonical& canonical,const Json* reviewed,Json& plan,std::string& error);

// Review and commit use the same exact-identity and current owner checks.
// A captured record remains inspectable even when it is not reusable.
bool ConsolidationAllowed(const Composable::Document& doc,const std::string& kind,
    const std::string& source,const std::string& survivor,std::string& error,
    const Composable::SkillEliteContextLookup& skillsContext={},
    const Composable::LegendEliteContextLookup& stanceContext={},const Composable::LegendCanonical& canonical={});
// Explicit consolidation only: exact saved payload, never semantic similarity.
bool ConsolidateExact(Composable::Document& doc,const std::string& kind,
    const std::string& source,const std::string& survivor,std::string& error,
    const Composable::SkillEliteContextLookup& skillsContext={},
    const Composable::LegendEliteContextLookup& stanceContext={},const Composable::LegendCanonical& canonical={});

// Overlay only changed fields from a typed aggregate editor. Untouched
// defaults do not erase missing values or unknown imported extensions.
Json PatchDraft(const Json& stored,const Json& baseline,const Json& edited);

// New or edited complete loadout. Preserve unchanged identities; exact
// reuse wins over modifying existing records; shared records are copied.
// Caller owns a disposable transaction draft; no live state is mutated.
bool PutLoadout(Composable::Document& doc,const Json& raw,std::string& error,
                       const Composable::ComponentNameLookup& lookup={},const Composable::SkillEliteContextLookup& context={});
// Save a named collection of references, never a second copy of equipment.
bool PutEquipmentSet(Composable::Document& doc,const std::string& id,
    const std::string& name,const Json& raw,std::string& error,
    const Composable::ComponentNameLookup& lookup={},const std::set<std::string>& kinds={});
bool ApplyEquipmentSet(Composable::Document& doc,const std::string& loadoutId,
    const std::string& setId,std::string& error);
bool DetachEquipmentSet(Composable::Document& doc,const std::string& loadoutId,std::string& error);
bool SaveSetFromLoadout(Composable::Document& doc,const std::string& loadoutId,
    const std::string& newId,const std::string& name,std::string& error,
    const std::set<std::string>& kinds={});
bool AssignSetComponent(Composable::Document& doc,const std::string& setId,
    const std::string& kind,const std::string& id,std::string& error);
bool CreateEquipmentSet(Composable::Document& doc,const std::string& id,const std::string& name,
    const std::map<std::string,std::string>& refs,std::string& error);
// Complete membership changes are atomic: transfer removed categories from
// the ORIGINAL set, then remove direct references for newly included categories.
bool SaveEquipmentSetDraft(Composable::Document& doc,const std::string& setId,
    const std::string& name,const std::map<std::string,std::string>& refs,std::string& error);
// A Loadout reference draft is independent of typed component payload edits.
bool SaveLoadoutReferenceDraft(Composable::Document& doc,const std::string& loadoutId,
    const std::string& setId,const std::string& fashionId,
    const std::map<std::string,std::string>& refs,std::string& error);
// Inherited replacement selections are draft-only. They are never persisted
// as conflicting direct references. A shared replacement changes the set's
// reference, NOT the payload of either component.
bool SaveParentReferenceDraft(Composable::Document& doc,const std::string& loadoutId,
    const std::string& setId,const std::string& fashionId,
    const std::map<std::string,std::string>& refs,
    const std::map<std::string,std::string>& inherited,
    const std::set<std::string>& sharedReferences,std::string& error);
// Replacing a Stances reference may discard only the exact automatic
// Base Build transition, never independently edited configuration. Use the
// same transition planner as shared/private Base Build edits and the dynamic
// root ownership map (ordinary Skills fields belong to Revenant Stances).
bool DiscardAutomaticStanceReplacement(Json& edited,const Json& before,
    const std::array<uint32_t,3>& sourceSpecs,const Composable::LegendEliteContextLookup& context,
    const Composable::LegendCanonical& canonical);
// The typed bar may change only selected positions. Keep the exact raw
// null/omission/zero distinction and unrelated extension fields in both
// persistence and saved graphical projections.
Json OverlayRecordedStanceBar(const Json& raw,const Json& typed);
// A recorded source is evidence for its own staged skill context only.
// Manual context changes or shared propagation require ordinary admission.
// Equipment and metadata-only edits do not invalidate the source evidence.
bool RecordedSourceContextUnchanged(const Json& source,const Json& draft,
    const std::map<std::string,std::string>& sourceRefs,
    const std::map<std::string,std::string>& refs,const std::set<std::string>& sharedKinds);

bool RecordedSourceSkillContextUnchanged(const Json& source,const Json& draft,
    const std::map<std::string,std::string>& sourceRefs,
    const std::map<std::string,std::string>& refs,const std::set<std::string>& sharedKinds);

// Review and commit use exactly the same patch/candidate computation.
// This is a disposable projection of the selected reference graph.
struct UnifiedChange {
    std::string kind,oldId,name;
    Json data;
    std::vector<Match> matches;
    size_t owners=0,loadouts=0,setUsers=0;
};
std::vector<UnifiedChange> UnifiedChanges(const Composable::Document& doc,
    const Composable::Loadout& l,const Json& before,const Json& raw,const Composable::SkillEliteContextLookup& context={},
    bool baseReferenceChanged=false);
// A divergent explicit shared Stances edit can accompany the automatic
// Base Build transition only when all of its owners participate. Qualify
// the final graph using the same admission/replay as the durable write;
// never merge arbitrary fields into the reviewed automatic payload.
bool QualifyCombinedBaseStanceTransitions(const Composable::Document& doc,
    const UnifiedChange& base,const UnifiedChange& stance,const std::string& selected,
    const Json& automatic,const Composable::LegendEliteContextLookup& context,
    const Composable::LegendCanonical& canonical,const SkillEdit::StanceUtilityResolver& resolve,
    const SkillEdit::StanceUtilityReverse& reverse,Json& combined,Composable::Document& projected,std::string& error,
    const Composable::Document* stanceAdmission=nullptr);

// Capture the metadata-sensitive component decision, independently of
// cosmetic labels. A revision guard covers the immutable library graph;
// this token additionally covers cached specialization-driven qualification.
using ContextWarningLookup=std::function<std::vector<std::string>(const Json&)>;
Json UnifiedSkillReviewPlan(const Composable::Document& doc,const std::vector<UnifiedChange>& changes,
    const Json& raw=Json::object(),const ContextWarningLookup& warnings={},
    const Composable::LegendEliteContextLookup& stanceContext={},const Composable::LegendCanonical& canonical={},
    const SkillEdit::StanceUtilityResolver& resolve={},const SkillEdit::StanceUtilityReverse& reverse={},
    const Composable::Document* stanceAdmission=nullptr,const Json& sourceToken=Json());

// Save the edited projection over the selected reference graph. Only changed
// component kinds are touched; absent categories and unknown fields remain
// absent/preserved. Private inherited changes fork a shared set, not its
// untouched components. Shared mutation requires a per-kind explicit choice.
bool PutUnifiedLoadout(Composable::Document& doc,const Json& raw,
    const std::set<std::string>& sharedKinds,std::string& error,
    const Composable::ComponentNameLookup& lookup={},const Composable::SkillEliteContextLookup& context={},bool baseReferenceChanged=false,
    const Json* reviewedSkillPlan=nullptr,const ContextWarningLookup& warnings={},
    const Composable::LegendEliteContextLookup& stanceContext={},const Composable::LegendCanonical& canonical={},
    const SkillEdit::StanceUtilityResolver& resolve={},const SkillEdit::StanceUtilityReverse& reverse={},
    const Composable::Document* stanceAdmission=nullptr,const Json& sourceToken=Json());
std::vector<Match> ExactEquipmentSets(const Composable::Document& doc,const Json& raw);
} // namespace AlterEgo::NativeLibrary
