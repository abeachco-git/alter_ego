#include <set>
#pragma once

#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <mutex>
#include <functional>
#include <memory>
#include <optional>
#include <nlohmann/json.hpp>
#include "nexus/Nexus.h"
#include "CharacterBuildTypes.h"
#include "CharacterScopes.h"
#include "ComponentNameOrigin.h"
#include "CharacterProvenance.h"
#include "RefreshStatusCore.h"
#include "ProfessionMetadataTypes.h"
#include "ChatLink.h"
#include "SkillEditTypes.h"
#include "ReferenceExtras.h"
#include "PublicReferenceTypes.h"

namespace AlterEgo {

    namespace Composable { struct Document; struct StagedRevenantReference; }
    namespace RefreshEngine { struct IdBatch; }
    namespace PublicCatalog { class DatasetAttempt; }

    class GW2API {
    public:
        // --- Nexus integration ---
        static void Initialize(AddonAPI_t* api);
        static void Shutdown();

        // Data path helper
        static std::string GetDataDirectory();

        // --- native API integration ---
        static AccountStatus GetAccountStatus();
        static void SyncAllCharacters(uint64_t epoch,RefreshStatus::Receipt receipt);
        static void RequestCharacterList(const std::string& account={},RefreshStatus::Receipt receipt={}); // Verify roster identities in the requested account scope
        static void RequestCharacterRefreshAddresses(const std::vector<CharacterIdentity::Address>& addresses,
            CharacterScopes::Mask demand=CharacterScopes::All,bool refreshCrafting=true,RefreshStatus::Receipt receipt={});
        static void RequestCharacterActivityRefresh(const std::string& account,const std::string& name,CharacterScopes::Mask demand,bool manual=false);
        static void RequestCharacterActivityRefreshAddresses(const std::vector<CharacterIdentity::Address>& addresses,
            CharacterScopes::Mask demand=CharacterScopes::All);

        // native API cached queries (synchronous, from native API in-memory cache)
        static void QuerySkinUnlocks(const std::vector<uint32_t>& skin_ids);

        // --- Multi-account ---
        static uint32_t GetAccountCount();               // Number of configured accounts (0 = unknown)
        static std::vector<AccountInfo> GetAccounts(bool includeCharacters=true);
        static std::string GetCurrentAccountName(); // Account for the logged-in character
        static bool IsCurrentCharacter(const std::string& account,const std::string& name);
        static uint64_t ActiveCharacterRevision();
        static void SetCurrentAccountFromCharacter(const std::string& charName); // Map character to account
        static bool IsMultiAccount();                    // account_count > 1
        static bool HasAccountsData();                   // true if accounts have been queried
        static std::string GetAccountForCharacter(const std::string& charName);

        // --- Fetch state ---
        static FetchStatus GetFetchStatus();
        struct RosterRefreshInspection { FetchStatus status=FetchStatus::Idle; std::string message; };
        static RosterRefreshInspection InspectRosterRefresh();
        struct CharacterRefreshInspection { bool busy=false; RefreshStatus::CharacterWork work; std::string message; };
        static CharacterRefreshInspection InspectCharacterRefresh(const std::string& account,const std::string& name,uint64_t generation);
        static std::string GetCurrentFetchCharName();

        // --- Query ---
        static uint64_t GetCharacterDataRevision();
        static uint64_t GetBuildLibraryRevision();

        // Character access
        static std::shared_ptr<const std::vector<Character>> GetCharacters();
        static std::shared_ptr<const std::vector<Character>> GetCharactersWithRevision(uint64_t& revision);
        static std::vector<std::string> GetPendingCharNames();
        // Cache adoption already committed on disk; discard only affected in-memory rows.
        static void DiscardIdentityCache(const std::string& account,const std::set<std::string>& names,bool all=false);
        // Caller holds the account gate after verified identity/cache adoption.
        static bool PublishDiscoveredCore(const std::string& account,const std::string& name,
            const nlohmann::json& core,int64_t verifiedAt);

        // Skin unlock status (from native API cache)
        static bool IsSkinUnlocked(uint32_t skin_id);  // true if unlocked, false if unknown/locked
        static bool HasSkinUnlockData(uint32_t skin_id); // true if we've queried this skin
        static void MarkSkinUnlocked(uint32_t skin_id);  // mark a skin as unlocked (e.g. from Events: Alerts)

        // Item/Skin/Spec/Trait/Skill/Color caches (public endpoints, fetched directly)
        static std::shared_ptr<const ItemInfo> GetItemInfo(uint32_t item_id);
        static uint32_t FindItemIdByName(const std::string& name); // searches item cache + name cache
        // Local complete item definitions only. Keep duplicate names as
        // separate IDs, with no network demand or name-to-ID inference.
        static std::vector<std::pair<std::string,uint32_t>> SearchKnownEquipment(const std::string& query,
            const std::string& slot,const std::string& profession,const std::string& weapon);
        static std::vector<std::pair<std::string, uint32_t>> SearchKnownInfusions(
            const std::string& query, size_t maxResults = 100, bool enrichment = false);
        static void CacheItemNameId(const std::string& name, uint32_t id); // add to persistent name→ID cache
        static bool LoadItemNameCache();
        static bool SaveItemNameCache();
        static std::shared_ptr<const SkinInfo> GetSkinInfo(uint32_t skin_id);
        static std::shared_ptr<const SpecializationInfo> GetSpecInfo(uint32_t spec_id);
        // Cache-only publication signal for specialization-name search fields.
        static uint64_t GetSpecializationNameRevision();
        static std::shared_ptr<const TraitInfo> GetTraitInfo(uint32_t trait_id);
        static std::shared_ptr<const SkillInfo> GetSkillInfo(uint32_t skill_id);
        static std::optional<std::vector<std::string>> CachedSkillProfessions(uint32_t id) {
            const auto skill=GetSkillInfo(id);
            if(!skill)return std::nullopt;
            return skill->professions;
        }
        static std::shared_ptr<const DyeColor> GetDyeColor(int color_id);
        static std::vector<std::shared_ptr<const DyeColor>> GetDyeCatalogSnapshot();
        static std::shared_ptr<const ItemStatInfo> GetItemStatInfo(uint32_t stat_id);
        static std::unordered_map<uint32_t, std::shared_ptr<const ItemStatInfo>> GetAllItemStats();
        static bool FetchAllItemStatsAsync(bool manual=false);
        static void AdoptPublicItems(const nlohmann::json& rows,bool recordAliases=false);
        static std::shared_ptr<const ProfessionInfo> GetProfessionInfo(const std::string& profession);
        static void FetchProfessionInfoAsync(const std::string& profession,bool manual=false);
        static void RefreshProfessionMetadataAsync();
        static std::string ProfessionMetadataStatus();
        static std::shared_ptr<const std::map<std::string, ProfessionWeaponData>> GetProfessionWeapons(const std::string& profession);

        // Fetch detail data on-demand (direct HTTP — no auth needed)
        static void FetchItemDetails(const std::vector<uint32_t>& item_ids, bool forceRefetch = false); // synchronous
        static void FetchItemDetailsAsync(const std::vector<uint32_t>& item_ids, bool forceRefetch = false);
        // Visible fallback: retrieve missing definitions only, not age revalidation.
        static void FetchMissingItemDetailsAsync(const std::vector<uint32_t>& item_ids);
        // Worker-only shared item consumers. Catalog batches require exact raw
        // coverage; Inventory may retain verified partial metadata.
        static void EnrichInventoryItems(const std::vector<uint32_t>& ids,bool manual);
        static nlohmann::json AcquireCatalogItemBatch(const std::vector<uint32_t>& ids,bool incremental,std::map<uint32_t,int64_t>& stamps,std::map<uint32_t,int64_t>* attempts=nullptr);
        static void FetchSkinDetailsAsync(const std::vector<uint32_t>& skin_ids);
        static void RetryFailedPublicMetadataAsync();
        static void FetchSpecDetailsAsync(const std::vector<uint32_t>& spec_ids);
        static void FetchTraitDetailsAsync(const std::vector<uint32_t>& trait_ids);
        static void FetchSkillDetailsAsync(const std::vector<uint32_t>& skill_ids, bool requireEnvironmentMetadata=false);
        // Worker-only complete legend enrichment; joins the existing skill owner.
        static nlohmann::json AcquireLegendSwapSkills(const std::vector<uint32_t>& skillIds,bool manual,PublicCatalog::DatasetAttempt* attempt=nullptr);
        static void FetchItemStatDetailsAsync(const std::vector<uint32_t>& stat_ids);
        static bool FetchDyeColorsAsync(bool manual=false);

        // Persistence
        static bool LoadCharacterData();
        static bool SaveCharacterData(const std::string& account = {}, const std::string& name = {},
            const Character* replacement=nullptr,const std::string& legacyAccount={},const std::function<bool()>& current={},
            CharacterScopes::Mask verifiedScopes=CharacterScopes::All);

        // Reference-data caches (items, skins, specs, traits, skills,
        // itemstats, dye colors). Persisted to disk so a refreshed character's
        // gear/builds can render instantly on next launch without re-hitting
        // the GW2 API. Loaded at startup; saved after each batch fetch.
        static bool LoadReferenceCaches();
        static void AdoptCommittedSkins(const nlohmann::json& rows);
        static void AdoptReferenceObservations(int dataset,const nlohmann::json& rows,int64_t stamp=0);

        // --- Build Library ---
        static const std::vector<SavedBuild>& GetSavedBuilds();
        // Inserts the build into the library, grouping by profession so newly
        // imported builds appear under their profession's existing section
        // instead of being appended as a new one. Returns the insertion index,
        // or -1 if persistence failed.
        static int AddSavedBuild(SavedBuild build,const std::string& setId={},const std::string& newSetName={},const std::set<std::string>& kinds={});
        static bool RemoveSavedBuild(const std::string& id,uint64_t expectedRevision=0);
        static bool RenameSavedLoadout(const std::string& id,const std::string& name,uint64_t expectedRevision);
        static bool DuplicateSavedLoadout(const std::string& id,const std::string& name,uint64_t expectedRevision,std::string* savedId);
        static bool SetSavedBuildGameModes(const std::string& id, const std::vector<GameMode>& modes);
        // Move a whole profession block, or an individual build within its own group.
        static bool ReorderSavedBuildGroup(const std::string& movedProfession,
                                           const std::string& targetProfession,
                                           bool after);
        static bool ReorderSavedBuildInGroup(const std::string& movedId,
                                             const std::string& targetId,
                                             bool after);
        static bool LoadBuildLibrary(std::string* deferredAlert=nullptr);
        // Native component commands. SavedBuild is a resolved presentation/edit value.
        // Kinds: base_build, skills, weapons, armor, trinkets, runes,
        // sigils, infusions, relic. IDs are stable and names are independent.
        static bool GetComposableLoadouts(nlohmann::json& snapshot);
        // Narrow, revision-qualified presentation facts from the authoritative typed graph.
        static bool GetLoadoutComponentSources(const std::string& id,uint64_t revision,
            std::map<std::string,std::pair<std::string,std::string>>& sources);
        static bool AssignLoadoutComponent(const std::string& loadoutId,
                                           const std::string& kind,
                                           const std::string& componentId);
    static bool CopyEditedLoadoutComponent(const std::string& loadoutId,
        const std::string& kind, const std::string& sourceComponentId,
        const std::string& name, const nlohmann::json& data,uint64_t expectedRevision=0,
        Composable::NameOrigin nameOrigin=Composable::NameOrigin::Manual,const nlohmann::json* reviewedBaseStances=nullptr);
        static bool ReuseEditedLoadoutComponent(const std::string& loadoutId,
            const std::string& kind, const std::string& sourceId,
            const std::string& candidateId, const nlohmann::json& draft,
            uint64_t expectedRevision,const nlohmann::json* reviewedBaseStances=nullptr);
    static bool EditAndRenameLoadoutComponent(const std::string& kind,
        const std::string& componentId, const std::string& name,
        const nlohmann::json& data,uint64_t expectedRevision=0,
        Composable::NameOrigin nameOrigin=Composable::NameOrigin::Manual,const nlohmann::json* reviewedBaseStances=nullptr);
        static bool SetLoadoutFashion(const std::string& loadoutId,
                                      const std::string& fashionId);
        static bool CreateLoadoutComponent(const std::string& kind,
                                           const std::string& name,
                                           const nlohmann::json& data,
                                           std::string* savedId = nullptr,
                                           bool reuseExact = false, const std::string& profession = {},
                                           Composable::NameOrigin nameOrigin=Composable::NameOrigin::Unknown,
                                           bool generateName=false,bool validateSkillEdit=true,const nlohmann::json& captureContext={});
        static bool DuplicateLoadoutComponent(const std::string& kind,
                                              const std::string& componentId,
                                              const std::string& name,std::string* savedId=nullptr,uint64_t expectedRevision=0);
        static bool RenameLoadoutComponent(const std::string& kind,
                                           const std::string& componentId,
                                           const std::string& name,uint64_t expectedRevision=0,
                                           Composable::NameOrigin nameOrigin=Composable::NameOrigin::Manual);
        static bool DeleteUnusedLoadoutComponent(const std::string& kind,
                                                 const std::string& componentId,uint64_t expectedRevision=0);
        static bool DeleteUnusedLoadoutComponents(const std::vector<std::pair<std::string,std::string>>& targets,
                                                  uint64_t expectedRevision);
        // Capture an independent component from live or imported SavedBuild
        // data, without creating a new Loadout or mutating existing ones.
        static std::string SuggestLibraryComponentName(const std::string& kind,
                                                         const nlohmann::json& data,bool requestMissing=false);
        static void RepairPendingLibraryNames();
        static bool SaveCapturedLoadoutComponent(const SavedBuild& capture,
                                                  const std::string& kind,
                                                  const std::string& name,
                                                  std::string* savedId = nullptr,
                                                  bool reuseExact = true);
    static bool SaveCapturedEquipmentSet(const SavedBuild& capture,const std::string& name,std::string* savedId,const std::set<std::string>& kinds={});
    static bool ApplyEquipmentSet(const std::string& loadoutId,const std::string& setId);
    static bool DetachEquipmentSet(const std::string& loadoutId);
    static bool SaveLoadoutAsEquipmentSet(const std::string& loadoutId,const std::string& name,std::string* savedId,const std::set<std::string>& kinds={},std::optional<uint64_t> expectedRevision=std::nullopt);
    static bool DuplicateEquipmentSet(const std::string& setId,const std::string& name,std::string* savedId,uint64_t expectedRevision=0);
    static bool CreateEquipmentSet(const std::string& name,const std::map<std::string,std::string>& refs,uint64_t revision,std::string* savedId);
        static bool SaveEquipmentSetDraft(const std::string& id,const std::string& name,const std::map<std::string,std::string>& refs,uint64_t revision);
    static bool SaveLoadoutReferenceDraft(const std::string& id,const std::string& setId,const std::string& fashionId,const std::map<std::string,std::string>& refs,uint64_t revision);
    static bool AssignEquipmentSetComponent(const std::string& setId,const std::string& kind,const std::string& componentId,uint64_t revision);
    static std::vector<std::pair<std::string,std::string>> FindCapturedEquipmentSets(const SavedBuild& capture);
    static bool RenameEquipmentSet(const std::string& setId,const std::string& name,uint64_t expectedRevision=0);
    static bool RemoveEquipmentSet(const std::string& setId,uint64_t expectedRevision=0);
    static bool ReplaceCapturedLoadoutComponent(const SavedBuild& capture,
        const std::string& kind, const std::string& componentId,std::string* editError=nullptr);
    static bool ImportPortableLoadout(const nlohmann::json& packet);
        static bool ImportPortableComponent(const nlohmann::json& packet,std::string* savedId=nullptr);



        // --- Build editor support ---
        // Encode a SavedBuild's definition (traits/skills/pets/legends/weapons) to a GW2 chat link.
        static std::string EncodeSavedBuildToChatLink(const SavedBuild& b,std::string* failure=nullptr);
        // Cache-only exact trait identity to native tier position; saved imports opt into retained wire choices.
        static std::optional<int> ResolveBuildTraitChoice(uint32_t specId,int tier,int traitId,bool allowImportedChoice=false);
        // List of specialization IDs (core + elite) for a profession, from /v2/professions.
        static std::vector<uint32_t> GetProfessionSpecIds(const std::string& profession);
        // All slottable skill IDs for a profession (from the palette map). Empty until
        // FetchProfessionPaletteAsync has run for that profession.
        static std::vector<uint32_t> GetProfessionSkillIds(const std::string& profession);
        // Ranger pet catalog refresh.
        static void FetchPetsAsync();
        // Revenant legend catalog refresh.
        static void FetchLegendsAsync();
        // Make an in-memory blank build (id assigned on AddSavedBuild).
        static SavedBuild CreateBlankBuild(const std::string& profession, GameMode mode);
        // Overwrite a saved build's definition fields (specs/skills/pets/legends/weapons/
        // profession) and regenerate its chat_link, leaving name/notes/gear intact, then save.
        static bool SaveEditedLoadout(const SavedBuild& draft, uint64_t expectedRevision = 0);
        // Compare editable native fields with the same serializer used by persistence.
        static nlohmann::json EditorBuildSnapshot(const SavedBuild& draft);
        static bool RebaseLoadoutDraft(SavedBuild& draft,const std::string& oldSet,const std::string& oldFashion,
            const std::map<std::string,std::string>& oldRefs,const std::string& newSet,const std::string& newFashion,
            const std::map<std::string,std::string>& newRefs,uint64_t revision,std::string& error,
            const std::map<std::string,std::string>& oldInherited={},const std::map<std::string,std::string>& newInherited={},
            unsigned* clearedSkills=nullptr,SkillEdit::DraftSkillPruning* automaticPruning=nullptr);
        // Cache-only, evidence-qualified context; no catalog demand here.
        static std::optional<std::string> QualifiedEliteContext(const std::string& profession,const std::array<uint32_t,3>& specs);
        static std::optional<uint32_t> QualifiedEliteId(const std::string& profession,const std::array<uint32_t,3>& specs);
        static unsigned ReconcileDraftSkillSpecialization(SavedBuild& draft,std::optional<uint32_t> previous,bool explicitReferenceChange=false,
            SkillEdit::DraftSkillPruning* automaticPruning=nullptr);
        static unsigned ResolvePendingDraftSkillPruning(SavedBuild& draft,SkillEdit::DraftSkillPruning& automaticPruning);
        static std::optional<std::string> RevenantEliteContext(const std::array<uint32_t,3>& specs);
        static std::vector<std::string> RevenantContextWarnings(const nlohmann::json& raw);
        static bool ReviewUnifiedLoadout(const SavedBuild& draft,const std::string& setId,const std::string& fashionId,
            const std::map<std::string,std::string>& refs,uint64_t revision,nlohmann::json& review,std::string& error,bool includeAll=false,
            const std::map<std::string,std::string>& inherited={},nlohmann::json* reviewedSkillPlan=nullptr);
        static bool SaveUnifiedLoadout(const SavedBuild& draft,const std::string& setId,const std::string& fashionId,
            const std::map<std::string,std::string>& refs,const std::set<std::string>& sharedKinds,uint64_t revision,
            const std::map<std::string,std::string>& inherited={},const std::set<std::string>& sharedReferences={},
            const nlohmann::json& recordedSource={},const std::map<std::string,std::string>& recordedSourceRefs={},std::string* editError=nullptr,
            const nlohmann::json* reviewedSkillPlan=nullptr);
        static bool ConsolidateLoadoutComponent(const std::string& kind, const std::string& source, const std::string& survivor, uint64_t expectedRevision);

        // --- Palette ID mapping ---
        static uint32_t GetSkillIdFromPalette(const std::string& profession, uint16_t palette_id);
        static uint32_t ResolveRevenantPalette(uint16_t palette,uint32_t legend,int environment,int slot);
        // Positive edit qualification; unlike read-only display, unknown
        // aquatic eligibility is not sufficient for a new utility order.
        static uint32_t ResolveEditableRevenantPalette(uint16_t palette,uint32_t legend,int environment,int slot);
        static uint16_t ResolveRevenantSkillPalette(uint32_t skill,uint32_t legend,int environment,int slot);
        static uint32_t ResolveContextualRevenantPalette(uint16_t palette,const LegendPaletteContext& context,int environment,int slot);
        static uint16_t ResolveContextualRevenantSkillPalette(uint32_t skill,const LegendPaletteContext& context,int environment,int slot);
        static bool HasRevenantPalettePair(uint16_t palette,uint32_t skill);
        static bool TransitionDraftStances(SavedBuild& draft,const nlohmann::json& pairs,uint32_t previousThird);
        static bool ReconcileDraftStanceSpecialization(SavedBuild& draft,uint32_t previousThird);
        static SkillEdit::RetrievedSkillProjection ProjectLiveSkills(const BuildTemplate& build,bool aquatic);
        static void CaptureLiveSkills(const BuildTemplate& build,SavedBuild& saved);
        static uint16_t GetPaletteIdFromSkill(const std::string& profession, uint32_t skill_id);
        static bool HasPaletteData(const std::string& profession);
        static void FetchProfessionPaletteAsync(const std::string& profession,bool manual=false);

    private:
        static bool CommitComposableEdit(
            const std::function<bool(Composable::Document&, std::string&)>& edit,bool validateSkillEdit=false,
            const nlohmann::json* sourceEvidence=nullptr,std::string* editError=nullptr,
            const Composable::StagedRevenantReference* stagedStances=nullptr);
        static AddonAPI_t* s_api;
        static FetchStatus s_fetch_status;
        static std::string s_fetch_message;
        static RefreshStatus::CharacterBatch s_character_work;

        // Multi-account state
        static std::string s_active_character;

        static std::vector<Character> s_characters;
        static time_t s_last_updated;

        // Pending character fetch state
        static std::vector<std::string> s_pending_char_names;
        static int s_chars_fetched;
        static int s_chars_total;
        static Character s_current_char;

        // native API cached data

        // Caches (public endpoint data)
        static std::unordered_map<uint32_t, std::shared_ptr<const ItemInfo>> s_item_cache;
        static std::unordered_map<uint32_t, std::shared_ptr<const SkinInfo>> s_skin_cache;
        static std::unordered_map<uint32_t, std::shared_ptr<const SpecializationInfo>> s_spec_cache;
        static std::unordered_map<uint32_t, std::shared_ptr<const TraitInfo>> s_trait_cache;
        static std::unordered_map<uint32_t, std::shared_ptr<const SkillInfo>> s_skill_cache;
        static std::unordered_map<int, std::shared_ptr<const DyeColor>> s_dye_cache;
        static std::unordered_map<uint32_t, std::shared_ptr<const ItemStatInfo>> s_itemstat_cache;

        // Profession info cache
        static std::unordered_map<std::string, std::shared_ptr<const ProfessionInfo>> s_profession_cache;
        static std::unordered_map<std::string, std::shared_ptr<const std::map<std::string, ProfessionWeaponData>>> s_profession_weapons;

        // Ranger pets cache (build editor)


        // Build library
        static std::vector<SavedBuild> s_saved_builds;

        // Persistent name→ID cache (survives restarts, grows organically)
        static std::unordered_map<std::string, uint32_t> s_item_name_id_cache;
        static bool s_item_name_cache_dirty;

        // Palette ID mapping: profession -> (palette_id -> skill_id)
        static std::unordered_map<std::string, std::unordered_map<uint16_t, uint32_t>> s_palette_to_skill;
        static PalettePairs s_revenant_palette_pairs; // published with existing profession snapshot
        static std::unordered_map<std::string, std::unordered_map<uint32_t, uint16_t>> s_skill_to_palette;

        static std::mutex s_mutex;

        // HTTP helpers (for public/unauthenticated endpoints only)
        static std::string HttpGet(const std::string& url,bool* attempted=nullptr);
        static bool EnsureDataDirectory();

        // Batch fetch helpers (public endpoints, synchronous)
        static void FetchSkinDetails(RefreshEngine::IdBatch& claim);
        static void FetchClaimedReferenceDetails(RefreshEngine::IdBatch& claim,const std::vector<uint32_t>& ids,int dataset);
        static void FetchBalanceReferenceAsync(const std::vector<uint32_t>& ids,int dataset,bool requireEnvironmentMetadata=false,bool manual=false);
        static std::vector<uint32_t> BalanceReferenceDemand(const std::vector<uint32_t>& ids,int dataset,bool requireEnvironmentMetadata);
        static void DemandSpecializationTraits(const std::vector<uint32_t>& ids);

        // Parse helpers
        static Character ParseCharacterJson(const nlohmann::json& cj);
        static Character ParseVerifiedCore(const std::string& name,const nlohmann::json& core);
        static EquipmentItem ParseEquipmentItem(const nlohmann::json& item_json);
        static BuildTemplate ParseBuildTemplate(const nlohmann::json& tab_json);

        // Sub-endpoint fetch for current character (phase 0/1/2)
        static void RequestNativeCharacters(const std::vector<std::string>& names,bool listOnly,bool refreshCrafting,const std::string& priority,const std::string& accountOnly={},CharacterScopes::Mask demand=CharacterScopes::All,bool manual=true,
            const std::vector<CharacterIdentity::Address>& expected={},
            const std::set<CharacterActivity::Key>& automaticSeeds={},RefreshStatus::Receipt receipt={},uint64_t syncEpoch=0);
    };

}
