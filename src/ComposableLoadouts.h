#pragma once
#include "CharacterProvenance.h"
#include "ComponentNameOrigin.h"
#include "UntrustedInput.h"
#include "EquipmentChoiceCore.h"
#include "InfusionTotalsCore.h"
#include "ChatLink.h"
#include "SkillEditTypes.h"
#include "ProfessionMetadataTypes.h"
// Alter Ego v3 composable Loadout model.
//
// This is a pure, platform-independent data layer. Build templates, physical
// equipment, and functional upgrade requirements are different concerns.
// The existing SavedBuild representation remains a compatibility view.
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cctype>
#include <limits>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <type_traits>
#include <vector>

namespace AlterEgo { namespace Composable {

using Json = nlohmann::json;
constexpr int kVersion = 3;
constexpr const char* kFormat = "alter_ego_component_graph";
inline constexpr const char* kStancesLabel = "Stances";

const std::array<std::string, 12>& Kinds();
inline bool IsKind(const std::string& kind) {
    return std::find(Kinds().begin(), Kinds().end(), kind) != Kinds().end();
}
inline bool Fail(std::string& error, const std::string& what) {
    error = what;
    return false;
}

struct Component {
    std::string id, name;
    Json data = Json::object();
    NameOrigin nameOrigin=NameOrigin::Unknown;
};
bool DecodeNameOrigin(const Json& record,NameOrigin& result);
void EncodeNameOrigin(Json& record,NameOrigin value);
struct Loadout {
    std::string id;
    Json metadata = Json::object(); // Existing name, notes, modes, provenance, etc.
    std::map<std::string, std::string> refs; // Stable component IDs by category.
    std::string fashion_id;          // Optional reference to FashionLibrary::Look::id.
    std::string equipment_set_id;    // Linked set owns only its included categories.
};
struct EquipmentSet {
    std::string id, name;
    std::map<std::string, std::string> refs;
};
struct Document {
    std::map<std::string, std::vector<Component>> components;
    std::vector<Loadout> loadouts;
    std::vector<EquipmentSet> equipment_sets;
};
// Companion kinds have an intrinsic profession. Skills carry their own typed
// profession when known; legacy unqualified payloads remain readable.
inline std::string CompanionProfession(const std::string& kind) {
    return kind=="pets"?"Ranger":kind=="legends"?"Revenant":"";
}
inline const char* CompanionField(const std::string& kind) {
    return kind=="pets"?"pets":kind=="legends"?"legend_codes":"";
}
inline bool IsCompanionKind(const std::string& kind) {
    return !CompanionProfession(kind).empty();
}
inline bool KindApplies(const std::string& kind,const std::string& profession) {
    return (kind!="skills"||profession!="Revenant")&&(!IsCompanionKind(kind)||CompanionProfession(kind)==profession);
}
inline bool IsOptionalKind(const std::string& kind) {
    return kind=="aquatic"||IsCompanionKind(kind);
}
inline bool IncludeSplitKind(const std::string& kind,const Json& data,const std::string& profession) {
    return KindApplies(kind,profession)&&(!IsOptionalKind(kind)||!data.empty()||
        (kind=="legends"&&profession=="Revenant"));
}
inline bool IsEquipmentKind(const std::string& kind) {
    return IsKind(kind) && kind != "base_build" && kind != "skills" && !IsCompanionKind(kind);
}
inline EquipmentSet* FindEquipmentSet(Document& doc,const std::string& id) {
    for(auto& set:doc.equipment_sets) if(set.id==id)return &set;
    return nullptr;
}
inline const EquipmentSet* FindEquipmentSet(const Document& doc,const std::string& id) {
    for(const auto& set:doc.equipment_sets) if(set.id==id)return &set;
    return nullptr;
}

inline bool SetOwns(const Document& doc,const Loadout& loadout,const std::string& kind) {
    const auto* set=FindEquipmentSet(doc,loadout.equipment_set_id);
    return set&&set->refs.count(kind);
}
// Expand only at projection/edit boundaries; never persist this map.
std::map<std::string,std::string> EffectiveRefs(const Document& doc,const Loadout& loadout);
std::vector<std::string> EffectiveComponentUsers(const Document& doc,const std::string& kind,const std::string& id);
inline std::vector<std::string> EquipmentSetUsers(const Document& doc,const std::string& id) {
    std::vector<std::string> users;
    for(const auto& l:doc.loadouts)if(l.equipment_set_id==id)users.push_back(l.id);
    return users;
}
const Component* Find(const Document& doc, const std::string& kind,
                              const std::string& id);
Component* Find(Document& doc, const std::string& kind,
                       const std::string& id);
inline Loadout* FindLoadout(Document& doc, const std::string& id) {
    for (auto& item : doc.loadouts) if (item.id == id) return &item;
    return nullptr;
}
inline const Loadout* FindLoadout(const Document& doc, const std::string& id) {
    for (const auto& loadout : doc.loadouts) if (loadout.id == id) return &loadout;
    return nullptr;
}


// Explicit record duplication preserves the native graph rather than projecting
// through the portable format (which intentionally omits some references).
bool DuplicateLoadout(Document& doc,const std::string& sourceId,const std::string& newId,
                             const std::string& name,int64_t created,std::string& error);
inline bool RenameLoadout(Document& doc,const std::string& id,const std::string& name,std::string& error){
    auto* l=FindLoadout(doc,id);
    if(!l||name.find_first_not_of(" \t\r\n")==std::string::npos)return Fail(error,"Invalid Loadout or name.");
    l->metadata["name"]=name;return true;
}
// IDs and displayed names are the reviewed detachment consequences.
std::map<std::string,std::string> FashionUsers(const Document& doc,const std::string& id);
// Skills profession is native component identity, not another flat build field.
std::string StoredSkillsProfession(const Json& data);
inline bool ValidSkillsProfession(const Json& data) {
    return !data.contains("profession")||!StoredSkillsProfession(data).empty();
}
// Absent means unknown; zero is an explicitly qualified core build.
std::optional<uint32_t> StoredSkillsElite(const Json& data);
inline bool SkillOwnershipField(const std::string& key){
    return key=="profession"||key=="skills_elite_id";
}
inline bool ValidSkillsIdentity(const Json& data){
    return ValidSkillsProfession(data)&&(!data.contains("skills_elite_id")||
        (StoredSkillsElite(data).has_value()&&!StoredSkillsProfession(data).empty()));
}
struct SkillProfessionEvidence {
    std::string profession;
    bool conflict=false, incomplete=false;
};
SkillProfessionEvidence SkillsOwnerEvidence(const Document& doc,const std::string& id);
inline std::string VerifiedSkillsProfession(const Document& doc,const std::string& id) {
    return SkillsOwnerEvidence(doc,id).profession;
}
using SkillProfessionLookup=std::function<std::optional<std::vector<std::string>>(uint32_t)>;
SkillProfessionEvidence InferSkillsProfession(const Json& data,const SkillProfessionLookup& lookup,
    const std::string& expected={});
bool RepairSkillsProfessions(Document& doc,const SkillProfessionLookup& lookup);
inline Json SkillSelectionPayload(Json data) {
    data.erase("profession");data.erase("skills_elite_id");return data;
}
bool PreserveSkillsProfession(const Json& prior,Json& draft,std::string& error);
// External imports require an explicit canonical profession, not a complete
// build or available public metadata. Do not apply this policy to live capture
// or to reading existing native records.
inline bool ValidateImportedProfession(const std::string& profession,std::string& error) {
    return ProfessionMetadata::Code(profession)!=0 ||
        Fail(error,"Imported Base Build requires a recognized profession.");
}
inline bool ValidateImportedBaseProfession(const Json& data,std::string& error) {
    if(!data.is_object()||!data.contains("profession")||!data.at("profession").is_string())
        return Fail(error,"Imported Base Build requires a recognized profession.");
    return ValidateImportedProfession(data.at("profession").get_ref<const std::string&>(),error);
}
bool ValidateImportedBaseProfessions(const Document& doc,std::string& error);

bool Validate(const Document& doc, std::string& error);

// Derive the mode from exact typed stored data without changing old payloads.
struct InfusionPresence { bool totals=false, slots=false; };
InfusionPresence InfusionPayloadPresence(const Json& data);
inline InfusionMode InfusionPayloadMode(const Json& data) {
    const auto flags=InfusionPayloadPresence(data);return ResolveInfusionMode(flags.totals,flags.slots);
}
InfusionMode InfusionReferenceMode(const Document& doc,const std::map<std::string,std::string>& refs);
// New conflicts caused by shared edits/references are prohibited. Existing
// legacy mixed records may still be read, renamed, imported, or duplicated;
// their data is never discarded just to satisfy a new invariant.
bool ValidateNoNewInfusionConflicts(const Document& before,const Document& after,std::string& error);

// Cache-independent edit admission. The adapter supplies positive cached
// eligibility; no lookup occurs for unchanged historical selections.
using SkillEliteContextLookup=std::function<std::optional<uint32_t>(const std::string&,const std::array<uint32_t,3>&)>;
using SkillEliteRequirementLookup=std::function<std::optional<uint32_t>(const std::string&,uint32_t)>;
inline std::optional<uint32_t> BaseElite(const Json& base,const SkillEliteContextLookup& lookup){
    return lookup?lookup(base.value("profession",std::string()),SkillEdit::ContextSpecializations(base)):std::nullopt;
}
// Current recorded capture/reuse must not certify merely matching flat
// bars. For Revenant, compare exact ordered wire contexts in environments
// with positive typed or raw palette evidence; an absent bar is irrelevant.
bool RecordedRevenantContextsMatch(const Json& skills,const Json& aBase,const Json& aLegends,
    const Json& bBase,const Json& bLegends);
inline const Component* DirectComponent(const Document& doc,const Loadout& owner,const std::string& kind){
    const auto ref=owner.refs.find(kind);
    return ref==owner.refs.end()?nullptr:Find(doc,kind,ref->second);
}
inline Json RecordedLegendCodes(const Document& doc,const Loadout& owner){
    const auto* legends=DirectComponent(doc,owner,"legends");
    return legends?legends->data.value("legend_codes",Json::array()):Json::array();
}
// A current-format merge has no metadata adapter. It can still avoid
// combining distinct recorded Revenant owner contexts without changing
// either imported payload or repairing historical records.
bool RecordedRevenantOwnerGraphsMatch(const Document& left,const Document& right,
    const Component& a,const Component& b);
bool HasRecordedStanceSkills(const Json& data);
inline bool HasContextualStanceConfiguration(const Json& data){
    return HasRecordedStanceSkills(data)||data.contains("rev_stance_archive")||data.contains("rev_unresolved");
}
bool CurrentStancesReuseAllowed(const Document& doc,const Component& candidate,const Json& base);
bool CurrentSkillsReuseAllowed(const Document& doc,const Component& candidate,const Json& base,
    const Json&,const SkillEliteContextLookup& context);
inline void QualifySkillsFromBase(Json& skills,const Json& base,const SkillEliteContextLookup& lookup){
    if(!StoredSkillsElite(skills)&&!StoredSkillsProfession(skills).empty())
        if(const auto elite=BaseElite(base,lookup))skills["skills_elite_id"]=*elite;
}
// Consistent owners establish even core-only bars. Unused bars require
// complete metadata and a positive elite-only skill; core skills alone
// cannot distinguish core from elite ownership.
bool RepairSkillsSpecializations(Document& doc,const SkillEliteContextLookup& context,
    const SkillEliteRequirementLookup& requirement);
// Compare the final ownership graph. Same-bar reference replacements still
// require qualified ownership; unchanged old anomalies remain inspectable.
bool ValidateEditedSkillsOwnership(const Document& before,const Document& after,
    const SkillEliteContextLookup& context,std::string& error);
using OrdinarySkillAdmission=std::function<SkillEdit::ContextVerdict(const std::string&,const char*,std::optional<uint32_t>,bool,uint32_t)>;
bool ValidateOrdinarySkillTransition(const Json& before,const Json& after,
    const std::string& profession,std::optional<uint32_t> elite,bool requalify,
    const OrdinarySkillAdmission& allowed,std::string& error,const Json* sourceEvidence=nullptr);
// Validate the final graph, not intermediate reference selections. A private
// Base Build/Skills replacement may be staged together. Every existing owner
// is checked, including other Loadouts affected by a shared payload edit.
// Exact unchanged evidence (including old anomalies) survives unrelated saves.
bool ValidateEditedOrdinarySkills(const Document& before,const Document& after,
    const SkillEliteContextLookup& context,const OrdinarySkillAdmission& allowed,std::string& error,
    const Json* sourceEvidence=nullptr);

// Manual Revenant transactions may retain/copy recorded Skills but cannot
// synthesize arbitrary selections or wire palette evidence.
using LegendCanonical=std::function<uint32_t(uint32_t)>;
using LegendEliteContextLookup=std::function<SkillEdit::EliteContext(const std::array<uint32_t,3>&)>;
bool ValidateEditedRevenantContext(const Document& before,const Document& after,
    const LegendEliteContextLookup& context,const LegendCanonical& canonical,std::string& error,
    const SkillEdit::StanceUtilityResolver& resolve={},const SkillEdit::StanceUtilityReverse& reverse={});

// New saved reference choices share the same destination-context predicate
// as source staging. Existing historical references remain inspectable.
bool StancesReferenceAllowed(const Document& doc,const Component& stance,const Json& base,
    const LegendEliteContextLookup& context,const LegendCanonical& canonical);
// A selected Stances reference is a real source, not the old Loadout's
// payload. Qualify the assignment independently before replaying any edits.
// Only the selected owner's two references may differ in this transient
// baseline; all components and other owners remain the durable originals.
struct StagedRevenantReference {
    std::string owner,base,stances;
    std::optional<std::array<uint32_t,3>> specs;
    Json Token()const{
        if(owner.empty())return Json();
        Json token={{"owner",owner},{"base",base},{"stances",stances}};
        if(specs)token["specs"]=*specs;
        return token;
    }
};
StagedRevenantReference StagedRevenantSource(const Document& doc,const std::string& ownerId,
    const std::map<std::string,std::string>& refs,const std::optional<SkillEdit::StanceReferenceContext>& selection=std::nullopt);
bool QualifyStagedRevenantReference(const Document& before,const StagedRevenantReference& source,
    Document& staged,const LegendEliteContextLookup& context,const LegendCanonical& canonical,std::string& error,
    const SkillEdit::StanceUtilityResolver& resolve={},const SkillEdit::StanceUtilityReverse& reverse={});
bool ValidateEditedRevenantWithStagedReference(const Document& before,const Document& after,
    const StagedRevenantReference& source,const LegendEliteContextLookup& context,const LegendCanonical& canonical,
    std::string& error,const SkillEdit::StanceUtilityResolver& resolve={},const SkillEdit::StanceUtilityReverse& reverse={});

// Slot groups are based on current SavedBuild serialization, not player
// preferences. Unknown future slots remain in trinkets for round-trip safety.
std::string SlotKind(const std::string& slot);
std::string UpgradeKind(const std::string& key);
const std::map<std::string, std::string>& RootOwnership();

// Flat legacy formats may explicitly store the unused profession's pair
// (usually zeroes). Preserve those exact fields in Base Build for round-trip,
// without creating an inapplicable component or treating them as selections.
std::string RootFieldOwner(const std::string& field,const Json& root);
// A legacy SavedBuild is split without discarding unknown root/slot fields.
// Per-slot upgrades retain their exact physical position for inspection and
// export; comparisons use independently derived functional requirements.
std::map<std::string, Json> Split(const Json& old,const SkillEliteContextLookup& context={});
Json Metadata(const Json& old);
// Names describe reusable contents, not the source Loadout.
struct ComponentNameLookup {
    using Text=std::function<std::string(const std::string&,uint32_t)>;
    using Infusion=std::function<std::optional<InfusionSummary>(uint32_t)>;
    Text text;
    Infusion infusion;
    ComponentNameLookup()=default;
    ComponentNameLookup(Text names,Infusion summaries):text(std::move(names)),infusion(std::move(summaries)){}
    template<class F,std::enable_if_t<!std::is_same_v<std::decay_t<F>,ComponentNameLookup>&&
        std::is_invocable_r_v<std::string,F,const std::string&,uint32_t>,int> =0>
    ComponentNameLookup(F&& names):text(std::forward<F>(names)){}
    explicit operator bool()const{return bool(text);}
    std::string operator()(const std::string& category,uint32_t id)const{return text?text(category,id):std::string{};}
};
std::string SuggestComponentName(const std::string& kind, const Json& data,
                                        const ComponentNameLookup& lookup = {},bool* missing=nullptr);

const Component* ExactReusableComponent(const Document& doc, const std::string& kind,
                                               const Json& data);
// Normalize only valid numeric utility IDs, preserving unknown/malformed
// payloads and multiplicity. This is never an exact storage key.
Json NormalizeUtilityBar(Json bar);
// Compare only transformations that cannot change equipment compatibility.
// Utility order and complete rune permutations are functionally interchangeable.
// Preserve unknown fields, exact IDs, and physical weapon/infusion capacity.
Json ReuseKey(const std::string& kind, Json data);
const Component* ReusableForLoadout(const Document& doc, const std::string& kind,
                                          const Json& data, const std::string& profession,
                                          const Json* base=nullptr,const Json& legends=Json::array(),
                                          const SkillEliteContextLookup& context={});
std::string ComponentNameKey(std::string name);
bool ComponentNameAvailable(const Document& doc, const std::string& kind,
                                   const std::string& name, const std::string& exceptId = {});
std::string UniqueComponentName(const Document& doc, const std::string& kind,
                                       const std::string& proposed,const std::string& exceptId={});

// Only a known generation action creates automatic provenance. Existing
// saved names are never classified from their spelling or placeholder suffix.
bool ApplyGeneratedName(const Document& doc,const std::string& kind,Component& part,
    const ComponentNameLookup& lookup={},bool pendingOnly=false);
Component GeneratedComponent(const Document& doc,const std::string& kind,const std::string& id,
    const Json& data,const ComponentNameLookup& lookup={});
// Run only at a safe library transaction/startup boundary. The lookup is
// cache-only; no request, waiting, or render-time maintenance is introduced.
bool RepairPendingNames(Document& doc,const ComponentNameLookup& lookup);
bool RepairAutomaticBaseBuildNames(Document& doc,const ComponentNameLookup& lookup);
bool RepairAutomaticInfusionNames(Document& doc,const ComponentNameLookup& lookup);
void RefreshEditedAutomaticNames(const Document& before,Document& after,const ComponentNameLookup& lookup);
bool SplitLegacy(const Json& legacy, Document& output, std::string& error);

// Compose the complete legacy view, including exact positions of runes,
// sigils and infusions. No item identifiers or imported partials are invented.
bool Resolve(const Document& doc, const Loadout& loadout,
                    Json& legacy, std::string& error);

// A prospective edit affects the same canonical resolved Build projection
// without changing references, exact identity, or committing another component.
inline bool IsRevenantContextKind(const std::string& kind){
    return kind=="base_build"||kind=="skills"||kind=="legends";
}
bool ProjectComponentContext(const Document& doc,const Loadout& owner,
    const std::string& kind,const Json& candidate,Json& projection,std::string& error);
bool ValidateCurrentCompanionOwnership(const Document& doc,std::string& error);
bool ToLegacy(const Document& doc, Json& legacy, std::string& error);
Json ToJson(const Document& doc);
// Portable graphs are current-format interchange, not database migrations.
bool ValidateCurrentAquaticOwnership(const Document& doc,std::string& error);
bool FromJson(const Json& input, Document& output, std::string& error);

// A portable, single-component interchange format. The original upstream
// monolithic Build format remains the compatibility interface; this v3-only
// format never uses an existing component ID as its import identity.
constexpr const char* kComponentFormat = "alter_ego_loadout_component";
constexpr int kComponentVersion = 2;
inline Json ExportComponent(const std::string& kind, const Component& component) {
    Json packet={{"format", kComponentFormat}, {"version", kComponentVersion},
                {"kind", kind}, {"name", component.name}, {"data", component.data}};
    EncodeNameOrigin(packet,component.nameOrigin);return packet;
}
// Validate only fields understood by upstream SavedBuild. Extension fields
// remain intentionally unrestricted/lossless. This prevents malformed pasted
// JSON from entering native ImGui editors or unsigned GW2 ID conversions.
inline bool NonNegativeInteger(const Json& value) {
    if (value.is_number_unsigned()) return value.get<uint64_t>() <= std::numeric_limits<uint32_t>::max();
    return value.is_number_integer() &&
           value.get<int64_t>() >= 0 && value.get<int64_t>() <= std::numeric_limits<uint32_t>::max();
}
// SQLite returns signed integers even for valid unsigned GW2 item IDs.
inline bool ReadItemId(const Json& value,uint32_t& id) {
    if(!NonNegativeInteger(value))return false;
    id=value.get<uint32_t>();return true;
}
// Project only representable IDs. The native graph retains partial and
// foreign arrays exactly; a typed UI view never wraps a foreign ID.
inline std::array<uint32_t,4> ProjectCompanionSlots(const Json& value,uint32_t maximum) {
    return SkillEdit::JsonCompanionSlots(value,maximum).values;
}
inline bool HasCompanionSelection(const std::array<uint32_t,4>& slots) {
    return std::any_of(slots.begin(),slots.end(),[](uint32_t id){return id!=0;});
}
// Positive selections and explicitly qualified API empties may replace
// saved positions; legacy zeros, gaps and unresolved observations cannot
// clear them. Keep trailing fields and reject newly introduced duplicates.
bool MergeCapturedCompanion(const std::string& kind,const Json& previous,
                                   const Json& captured,Json& result,std::string& error,uint8_t explicitEmpties=0);
bool ValidPortableGearField(const std::string& field, const Json& value);
bool ValidatePortablePayload(const std::string& kind,
                                    const Json& data, std::string& error);

bool ImportComponent(const Json& input, std::string& kind,
                            Component& component, std::string& error);

// Single-Loadout portable interchange. Embedded components have no library
// identity; importing always creates new independent component IDs, preventing
// accidental edits to an unrelated existing shared component.
constexpr const char* kPortableLoadoutFormat = "alter_ego_portable_loadout";
constexpr int kPortableLoadoutVersion = 4;
bool ExportPortableLoadout(const Document& doc, const std::string& id,
                                  Json& packet, std::string& error);

// Transactional mutation utilities, shared by the future UI and the
// compatibility adapter. Existing component updates are intentionally shared.
bool Transaction(Document& doc,
    const std::function<bool(Document&,std::string&)>& operation, std::string& error);
bool ImportPortableLoadout(Document& doc, const Json& packet,
                                  const std::string& newId, std::string& error,
                                  const SkillEliteContextLookup& context={});

std::string ProfessionOf(const Document& doc, const Loadout& loadout);

bool AssignCompatible(const Document& doc, const Loadout& target,
                             const std::string& kind, const std::string& id,
                             std::string& error);

bool Assign(Document& doc, const std::string& loadoutId,
                   const std::string& kind, const std::string& id,
                   std::string& error);
bool BaseProfessionEditAllowed(const Document& doc,const std::string& id,
        const Json& previous,const Json& draft,std::string& error);
bool UpdateShared(Document& doc, const std::string& kind,
                         const std::string& id, const Json& data,
                         std::string& error);
// A captured skill bar is profession-specific. Verify stored identity and ALL current users before
// replacing an existing shared component from live character data.
bool CaptureProfessionCompatible(const Document& doc,
                                         const std::string& kind,
                                         const std::string& id,
                                         const std::string& profession,
                                         std::string& error);

// Live data is authoritative. Only the *destination* saved owner is
// checked here; do not query catalog eligibility for reported skill IDs.
// Exact third-spec identity also works when public specialization metadata
// is unavailable. Verified equivalent core contexts can share ordinary Skills.
bool CapturedOwnerContextMatches(const Json& captureBase,const Json& savedBase,
    const SkillEliteContextLookup& context={});
bool ValidateCapturedSkillsReplacement(const Document& doc,const std::string& id,const Json& captured,
    const Json& captureBase,const SkillEliteContextLookup& context,std::string& error);
bool ValidateCapturedStancesReplacement(const Document& doc,const std::string& id,
    const Json& captured,const Json& replacement,const Json& captureBase,std::string& error);

// A live character snapshot may not know third-party/custom component fields.
// Replace recorded fields, but retain only *unknown* root/gear extensions.
// Known equipment or upgrade fields omitted by a new capture are intentionally
// removed; they must not masquerade as current installed items.
Json ReplaceCapturedFieldsPreservingExtensions(const Json& previous,
                                                      const Json& captured);

// Retire old evidence on changed typed slots and confirmed clears. A
// captured unresolved API role is positive evidence, not an omission:
// replace only its physical row with the new qualified evidence.
void MergeCapturedRevenantSkillEvidence(const Json& previous,Json& replacement,
    uint8_t landEmpty,uint8_t waterEmpty,
    const std::optional<RevenantActivePaletteEvidence>& captured=std::nullopt);

// Rename and edit together, with one validation/commit. A failure cannot
// leave the component's name and payload at different revisions.
bool UpdateSharedNamed(Document& doc, const std::string& kind,
                              const std::string& id, const std::string& name,
                              const Json& data, std::string& error);
bool CopyForLoadout(Document& doc, const std::string& loadoutId,
                          const std::string& kind, const std::string& id,
                          const std::string& name, std::string& error);
// Copy & Edit is a single, cancellable action. The UI prepares the draft
// without changing the original graph, and only this transaction creates the
// new component and switches the one Loadout's reference.
bool CopyEditedForLoadout(Document& doc, const std::string& loadoutId,
                                 const std::string& kind, const std::string& newId,
                                 const std::string& name, const Json& editedData,
                                 std::string& error,
                                 const std::string& expectedSourceId = {});

bool LinkFashion(Document& doc, const std::string& loadoutId,
                        const std::string& fashionId, std::string& error);
bool RemoveLoadout(Document& doc, const std::string& id, std::string& error);
bool RemoveUnreferenced(Document& doc, const std::vector<std::pair<std::string,std::string>>& targets, std::string& error);
bool RemoveUnreferenced(Document& doc, const std::string& kind,
                              const std::string& id, std::string& error);

// Selective backup import. Replace retains the full imported graph; Merge
// retains existing Loadout IDs, imports new ones, and remaps colliding component
// IDs so an imported item cannot overwrite a user's existing shared component.
bool Merge(const Document& current, const Document& incoming,
                  bool replace, Document& output,
                  size_t& added, size_t& skipped, std::string& error,
                  size_t* setsAdded=nullptr,size_t* setsSkipped=nullptr);

} } // namespace AlterEgo::Composable
