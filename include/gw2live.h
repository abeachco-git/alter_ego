#ifndef GW2LIVE_H
#define GW2LIVE_H
#include <stdint.h>
#ifdef _WIN32
#define GWL_CALL __cdecl
#ifdef GWL_BUILD
#define GWL_EXPORT __declspec(dllexport)
#else
#define GWL_EXPORT
#endif
#else
#define GWL_CALL
#define GWL_EXPORT __attribute__((visibility("default")))
#endif
#ifdef __cplusplus
extern "C" {
#endif
#define GWL_ABI_MAJOR 1u
#define GWL_ABI_MINOR 0u
#define GWL_CAP_BENIGN_ECHO UINT64_C(1)
typedef uint32_t GWL_Status;
#define GWL_OK 0u
#define GWL_INVALID_ARGUMENT 1u
#define GWL_INCOMPATIBLE_ABI 2u
#define GWL_BUSY 3u
#define GWL_STALE_SESSION 4u
#define GWL_STOPPING 5u
#define GWL_EXHAUSTED 6u
typedef struct GWL_Info {
    uint32_t size, product_major, product_minor, product_patch;
    uint64_t capabilities;
    char commit[41];
    uint8_t reserved[7];
} GWL_Info;
typedef GWL_Status (GWL_CALL *GWL_Initialize)(uint32_t*);
typedef GWL_Status (GWL_CALL *GWL_Echo)(uint32_t,uint64_t,uint64_t*);
typedef GWL_Status (GWL_CALL *GWL_Shutdown)(uint32_t);
typedef struct GWL_Api {
    uint32_t size, abi_major, abi_minor, reserved;
    GWL_Info info;
    GWL_Initialize initialize;
    GWL_Echo echo;
    GWL_Shutdown shutdown;
} GWL_Api;
/* ABI 1.1 is separately negotiated. GWL_Api remains the exact 1.0 prefix.
 * Public values are never raw game pointers, native IDs, or research fields.
 * A capability bit and its typed function(s) are present together. */
#define GWL_ABI_OBSERVATION_MINOR 1u
#define GWL_CAP_BUILD             (UINT64_C(1)<<1)
#define GWL_CAP_EQUIPMENT         (UINT64_C(1)<<2)
#define GWL_CAP_INVENTORY         (UINT64_C(1)<<3)
#define GWL_CAP_SHARED_INVENTORY  (UINT64_C(1)<<4)
#define GWL_CAP_BANK              (UINT64_C(1)<<5)
#define GWL_CAP_MATERIALS         (UINT64_C(1)<<6)
#define GWL_CAP_COLLECTIONS       (UINT64_C(1)<<7)
#define GWL_CAP_WALLET            (UINT64_C(1)<<8)
#define GWL_CAP_VAULT             (UINT64_C(1)<<9)
#define GWL_CAP_RANGER_PETS       (UINT64_C(1)<<10)
#define GWL_CAP_FAST_LOAD         (UINT64_C(1)<<11)
#define GWL_CAP_KNOWN_V1_1        ((UINT64_C(1)<<12)-1)
#define GWL_UNAVAILABLE 7u
#define GWL_INELIGIBLE 8u
#define GWL_CONTEXT_CHANGED 9u
#define GWL_INCOMPATIBLE_LAYOUT 10u
#define GWL_CAPACITY 11u
#define GWL_PARTIAL 12u
#define GWL_NOT_CONFIRMED 13u
/* ABI 1.2 only: independently established shared static layout failure. */
#define GWL_INCOMPATIBLE_SHARED_LAYOUT 14u

#define GWL_NAME_BYTES 128u
#define GWL_MAX_TEMPLATES 16u
#define GWL_MAX_ITEMS 4096u
#define GWL_MAX_COLLECTION_ROWS 8192u
#define GWL_MAX_CURRENCIES 512u
#define GWL_MAX_OBJECTIVES 512u
#define GWL_MAX_PETS 512u
#define GWL_MAX_ROSTER 256u

/* Generations are opaque host fences; name/map/profession/race are
 * independently corroborated where required. No credentials cross the ABI. */
typedef struct GWL_Context {
    uint32_t size, map_id, profession, race;
    uint64_t session_generation, account_generation, character_generation, credential_generation;
    char character[GWL_NAME_BYTES];
} GWL_Context;
typedef struct GWL_Request {
    uint32_t size, reserved;
    uint64_t request_id;
    GWL_Context context;
} GWL_Request;

/* On OK or PARTIAL, count is the actual number of initialized rows.
 * Complete means complete for the documented domain and scope, not the
 * entire account. A capacity failure never returns truncated rows.
 * On other statuses caller output is unchanged. */
typedef struct GWL_Result {
    uint32_t size, count, duration_us, reserved;
    uint64_t request_id;
    GWL_Context context;
} GWL_Result;
#define GWL_VALUE_UNKNOWN 0u
#define GWL_VALUE_KNOWN 1u
typedef struct GWL_U32 { uint32_t state, value; } GWL_U32;
typedef struct GWL_U64 { uint32_t state, reserved; uint64_t value; } GWL_U64;
#define GWL_SLOT_UNKNOWN 0u
#define GWL_SLOT_EMPTY 1u
#define GWL_SLOT_OCCUPIED 2u
/* Template indices are zero-based, independent of active selection.
 * An unavailable row is not an unused template. */
typedef struct GWL_BuildRow {
    uint32_t index, reserved;
    GWL_U32 active, skills[5], specializations[3], traits[3][3];
} GWL_BuildRow;
/* Public equipment slots. Never expose an unqualified native slot index. */
#define GWL_EQUIP_HELM_AQUATIC 1u
#define GWL_EQUIP_BACK 2u
#define GWL_EQUIP_COAT 3u
#define GWL_EQUIP_BOOTS 4u
#define GWL_EQUIP_GLOVES 5u
#define GWL_EQUIP_HELM 6u
#define GWL_EQUIP_LEGGINGS 7u
#define GWL_EQUIP_SHOULDERS 8u
#define GWL_EQUIP_ACCESSORY_1 9u
#define GWL_EQUIP_ACCESSORY_2 10u
#define GWL_EQUIP_RING_1 11u
#define GWL_EQUIP_RING_2 12u
#define GWL_EQUIP_AMULET 13u
#define GWL_EQUIP_WEAPON_A_MAIN 14u
#define GWL_EQUIP_WEAPON_A_OFF 15u
#define GWL_EQUIP_WEAPON_B_MAIN 16u
#define GWL_EQUIP_WEAPON_B_OFF 17u
#define GWL_EQUIP_WEAPON_AQUATIC_A 18u
#define GWL_EQUIP_WEAPON_AQUATIC_B 19u
#define GWL_EQUIP_RELIC 20u
#define GWL_MAX_EQUIPMENT_ROWS (GWL_MAX_TEMPLATES*20u)
typedef struct GWL_EquipmentRow {
    uint32_t template_index, slot, state, reserved;
    GWL_U32 active, item_id, stat_id, skin_id, upgrades[2], infusions[3];
} GWL_EquipmentRow;
#define GWL_ITEM_POSITION 1u
#define GWL_BAG_POSITION 2u
typedef struct GWL_ItemRow {
    uint32_t kind, container, position, state;
    GWL_U32 item_id, quantity, bag_capacity;
} GWL_ItemRow;
typedef struct GWL_MaterialRow { uint32_t item_id, reserved; GWL_U64 quantity; } GWL_MaterialRow;
typedef struct GWL_CollectionRow {
    uint32_t collection_id, position;
    GWL_U32 item_id, owned;
} GWL_CollectionRow;
typedef struct GWL_WalletRow { uint32_t currency_id, reserved; GWL_U64 balance; } GWL_WalletRow;
#define GWL_VAULT_DAILY 1u
#define GWL_VAULT_WEEKLY 2u
#define GWL_VAULT_SPECIAL 3u
/* Verified host objective coordinates for a single current API period.
 * Exact matches anchor the group and period. Additional objective IDs may
 * be returned for that same anchored group, with known status and target. */
typedef struct GWL_VaultExpected {
    uint32_t group, objective_id, required, reserved;
    uint64_t reset_unix_ms;
} GWL_VaultExpected;
typedef struct GWL_VaultRow {
    uint32_t group, objective_id;
    GWL_U32 required, progress, claimed;
    /* Observed group end in UTC Unix milliseconds; unknown is not current.
     * Host must reconcile the period and objective against verified API data.
     * This pre-release Vault row was never advertised by the earlier ABI. */
    GWL_U64 period_end_unix_ms;
} GWL_VaultRow;
#define GWL_PET_ROSTER 1u
#define GWL_PET_EQUIPPED 2u
typedef struct GWL_PetRow {
    uint32_t kind, position;
    GWL_U32 pet_id, unlocked;
} GWL_PetRow;
typedef struct GWL_RosterRow {
    char character[GWL_NAME_BYTES];
    uint64_t selection_id;
} GWL_RosterRow;
/* Selection ID is provider-issued and scoped to a fresh roster/request.
 * The host must present and confirm the exact selected character. */
typedef struct GWL_LoadRequest {
    GWL_Request request;
    uint64_t roster_request_id, selection_id;
    char target[GWL_NAME_BYTES];
} GWL_LoadRequest;
typedef struct GWL_LoadReceipt {
    uint32_t size, reserved;
    uint64_t request_id;
} GWL_LoadReceipt;
/* All read calls have the same ownership and bounded extent contract,
 * with domain-specific row types. No generic data or execution channel. */
typedef GWL_Status (GWL_CALL *GWL_ReadBuild)(uint32_t,const GWL_Request*,GWL_Result*,GWL_BuildRow*,uint32_t);
typedef GWL_Status (GWL_CALL *GWL_ReadEquipment)(uint32_t,const GWL_Request*,GWL_Result*,GWL_EquipmentRow*,uint32_t);
typedef GWL_Status (GWL_CALL *GWL_ReadItems)(uint32_t,const GWL_Request*,GWL_Result*,GWL_ItemRow*,uint32_t);
typedef GWL_Status (GWL_CALL *GWL_ReadMaterials)(uint32_t,const GWL_Request*,GWL_Result*,GWL_MaterialRow*,uint32_t);
typedef GWL_Status (GWL_CALL *GWL_ReadCollections)(uint32_t,const GWL_Request*,GWL_Result*,GWL_CollectionRow*,uint32_t);
typedef GWL_Status (GWL_CALL *GWL_ReadWallet)(uint32_t,const GWL_Request*,GWL_Result*,GWL_WalletRow*,uint32_t);
typedef GWL_Status (GWL_CALL *GWL_ReadVault)(uint32_t,const GWL_Request*,const GWL_VaultExpected*,uint32_t,GWL_Result*,GWL_VaultRow*,uint32_t);
typedef GWL_Status (GWL_CALL *GWL_ReadPets)(uint32_t,const GWL_Request*,GWL_Result*,GWL_PetRow*,uint32_t);
typedef GWL_Status (GWL_CALL *GWL_ReadRoster)(uint32_t,const GWL_Request*,GWL_Result*,GWL_RosterRow*,uint32_t);
typedef GWL_Status (GWL_CALL *GWL_FastLoad)(uint32_t,const GWL_LoadRequest*,GWL_LoadReceipt*);
typedef struct GWL_ApiV1_1 {
    GWL_Api base;
    GWL_ReadBuild read_build;
    GWL_ReadEquipment read_equipment;
    GWL_ReadItems read_inventory, read_shared_inventory, read_bank;
    GWL_ReadMaterials read_materials;
    GWL_ReadCollections read_collections;
    GWL_ReadWallet read_wallet;
    GWL_ReadVault read_vault;
    GWL_ReadPets read_pets;
    GWL_ReadRoster read_load_roster;
    GWL_FastLoad fast_load;
} GWL_ApiV1_1;
/* ABI 1.2: explicit configuration scope. The 1.1 prefix is unchanged
 * in size/layout; its unscoped build/equipment pointers MUST be null in 1.2.
 * All other operations keep their 1.1 signatures and semantics.
 * No implicit fallback to an all-template operation is allowed. */
#define GWL_ABI_SCOPED_MINOR 2u
typedef uint32_t GWL_ConfigurationScope;
#define GWL_CONFIGURATION_ACTIVE 1u
#define GWL_CONFIGURATION_ALL 2u
typedef GWL_Status (GWL_CALL *GWL_ReadScopedBuild)(uint32_t,const GWL_Request*,GWL_ConfigurationScope,GWL_Result*,GWL_BuildRow*,uint32_t);
typedef GWL_Status (GWL_CALL *GWL_ReadScopedEquipment)(uint32_t,const GWL_Request*,GWL_ConfigurationScope,GWL_Result*,GWL_EquipmentRow*,uint32_t);
typedef struct GWL_ApiV1_2 {
    GWL_ApiV1_1 observation;
    GWL_ReadScopedBuild read_scoped_build;
    GWL_ReadScopedEquipment read_scoped_equipment;
} GWL_ApiV1_2;
/* Staged ABI 1.3 appearance extension. The 1.2 equipment row and table
 * are unchanged. In 1.3, equipment has exactly one scoped read operation:
 * the extended row below replaces read_scoped_equipment. Discovery and
 * manifest admission remain disabled until end-to-end qualification.
 * Applicability is independent of observed dye identity. ID 1 denotes
 * the public Dye Remover identity, NOT proof of a usable channel. A
 * known applicable channel with ID 1 is explicitly default/unset.
 * Unavailable observations use UNKNOWN and zero, not a known zero ID.
 * Independently established inapplicable channels carry no dye ID.
 * The four positions are ordered; duplicates and gaps are meaningful. */
#define GWL_ABI_APPEARANCE_MINOR 3u
#define GWL_CAP_EQUIPMENT_DYES (UINT64_C(1)<<12)
#define GWL_DYE_CHANNELS 4u
#define GWL_DYE_APPLICABILITY_UNKNOWN 0u
#define GWL_DYE_APPLICABLE 1u
#define GWL_DYE_INAPPLICABLE 2u
#define GWL_DYE_REMOVER_ID 1u
typedef struct GWL_DyeChannel {
    GWL_U32 dye_id;
    uint32_t applicability, reserved;
} GWL_DyeChannel;
typedef struct GWL_EquipmentAppearanceRow {
    GWL_EquipmentRow equipment;
    GWL_DyeChannel dyes[GWL_DYE_CHANNELS];
} GWL_EquipmentAppearanceRow;
typedef GWL_Status (GWL_CALL *GWL_ReadScopedAppearance)(uint32_t,const GWL_Request*,GWL_ConfigurationScope,GWL_Result*,GWL_EquipmentAppearanceRow*,uint32_t);
typedef struct GWL_ApiV1_3 {
    GWL_ApiV1_2 scoped;
    GWL_ReadScopedAppearance read_scoped_appearance;
} GWL_ApiV1_3;
/* ABI 1.4: separate read-only roster location, with no selection IDs.
 * Missing rows, unknown map information, and rejected map observations
 * are distinct. A known map is positive public map identity, not an
 * instance identifier or permission to load a character. */
#define GWL_ABI_LOCATION_MINOR 4u
#define GWL_CAP_CHARACTER_LOCATION (UINT64_C(1)<<13)
#define GWL_LOCATION_UNKNOWN 0u
#define GWL_LOCATION_KNOWN 1u
#define GWL_LOCATION_INVALID 2u
typedef struct GWL_LocationRow {
    char character[GWL_NAME_BYTES];
    uint32_t state,map_id;
} GWL_LocationRow;
typedef GWL_Status (GWL_CALL *GWL_ReadLocations)(uint32_t,const GWL_Request*,GWL_Result*,GWL_LocationRow*,uint32_t);
typedef struct GWL_ApiV1_4 {
    GWL_ApiV1_3 appearance;
    GWL_ReadLocations read_locations;
} GWL_ApiV1_4;
/* Staged ABI 1.5: extended configured selections and item-instance evidence.
 * All older table and row layouts remain unchanged. New bits independently
 * qualify field families/domains. A host uses the extended operation instead
 * of the corresponding prefix operation for a demand, never both.
 * Unimplemented extensions are not advertised. */
#define GWL_ABI_EXTENDED_MINOR 5u
#define GWL_CAP_AQUATIC_SKILLS       (UINT64_C(1)<<14)
#define GWL_CAP_RANGER_SELECTIONS    (UINT64_C(1)<<15)
#define GWL_CAP_RANGER_OWNERSHIP     (UINT64_C(1)<<16)
#define GWL_CAP_REVENANT_LEGENDS     (UINT64_C(1)<<17)
#define GWL_CAP_EQUIPMENT_BINDING    (UINT64_C(1)<<18)
#define GWL_CAP_INVENTORY_BINDING    (UINT64_C(1)<<19)
#define GWL_CAP_SHARED_BINDING       (UINT64_C(1)<<20)
#define GWL_CAP_BANK_BINDING         (UINT64_C(1)<<21)
#define GWL_CAP_EQUIPMENT_SOCKETS    (UINT64_C(1)<<22)
#define GWL_CAP_EXTENDED_BUILD (GWL_CAP_AQUATIC_SKILLS|GWL_CAP_RANGER_SELECTIONS|GWL_CAP_REVENANT_LEGENDS)
#define GWL_CAP_EXTENDED_FIELDS (GWL_CAP_EXTENDED_BUILD|GWL_CAP_RANGER_OWNERSHIP|GWL_CAP_EQUIPMENT_BINDING|GWL_CAP_INVENTORY_BINDING|GWL_CAP_SHARED_BINDING|GWL_CAP_BANK_BINDING|GWL_CAP_EQUIPMENT_SOCKETS)
#define GWL_APPLICABILITY_UNKNOWN 0u
#define GWL_APPLICABLE 1u
#define GWL_INAPPLICABLE 2u
/* Each ID is UNKNOWN, known zero (explicitly unselected), or known positive
 * public identity. Applicable groups may have missing individual fields.
 * Unknown/inapplicable groups contain only unknown IDs. */
typedef struct GWL_AquaticSkills {
    uint32_t applicability, reserved;
    GWL_U32 skills[5]; /* heal, three ordered utilities, elite */
} GWL_AquaticSkills;
typedef struct GWL_RangerSelections {
    uint32_t applicability, reserved;
    GWL_U32 pets[4]; /* terrestrial 1/2, aquatic 1/2 */
} GWL_RangerSelections;
typedef struct GWL_LegendSelection {
    GWL_U32 legend_id; /* public build-link legend code, never native token */
    GWL_U32 active; /* independent activation evidence, not inferred from order */
    GWL_U32 skills[5]; /* associated heal, ordered utilities, elite, if qualified */
} GWL_LegendSelection;
typedef struct GWL_LegendPair {
    uint32_t applicability, reserved;
    GWL_LegendSelection legends[2]; /* observed pair order, not immutable identity */
} GWL_LegendPair;
typedef struct GWL_ExtendedBuildRow {
    GWL_BuildRow build;
    GWL_AquaticSkills aquatic;
    GWL_RangerSelections ranger;
    GWL_LegendPair terrestrial_legends, aquatic_legends;
} GWL_ExtendedBuildRow;
/* Current binding predicates are independent instance observations. Policy
 * values are independent definition observations. Known policy zero is NONE.
 * A known character-bound instance can have an unavailable owner. A known
 * non-character-bound instance has an inapplicable owner, not an empty name. */
#define GWL_BIND_POLICY_NONE 0u
#define GWL_BIND_POLICY_ACCOUNT 1u
#define GWL_BIND_POLICY_CHARACTER 2u
#define GWL_OWNER_UNKNOWN 0u
#define GWL_OWNER_KNOWN 1u
#define GWL_OWNER_INAPPLICABLE 2u
typedef struct GWL_ItemBinding {
    GWL_U32 account_bound, character_bound;
    GWL_U32 acquire_policy, use_policy;
    uint32_t owner_state, reserved;
    char bound_character[GWL_NAME_BYTES];
} GWL_ItemBinding;
/* Applicability is independent from component identity. Known zero in a
 * base component position says no installed component was observed there;
 * only APPLICABLE plus known zero establishes an unused actual socket.
 * INAPPLICABLE cannot carry a positive ID. UNKNOWN does not assert capacity.
 * Order corresponds exactly to the two upgrades and three infusions in
 * GWL_EquipmentRow, including enrichment positions when qualified. */
typedef struct GWL_EquipmentSockets {
    uint32_t upgrades[2], infusions[3], reserved;
} GWL_EquipmentSockets;
typedef struct GWL_ExtendedEquipmentRow {
    GWL_EquipmentAppearanceRow appearance;
    GWL_ItemBinding binding;
    GWL_EquipmentSockets sockets;
} GWL_ExtendedEquipmentRow;
typedef struct GWL_BoundItemRow {
    GWL_ItemRow item;
    GWL_ItemBinding binding;
} GWL_BoundItemRow;
/* The extended pet operation uses the existing row layout, with stricter
 * semantics: roster rows are keyed by positive public pet ID (position=0),
 * unlocked known 0/1 or unknown; equipped rows have semantic positions 0..3,
 * known zero/positive or unknown pet ID, and no unlocked assertion.
 * Neither kind represents summoned pets. Omitted IDs never imply unowned. */
typedef GWL_Status (GWL_CALL *GWL_ReadExtendedBuild)(uint32_t,const GWL_Request*,GWL_ConfigurationScope,GWL_Result*,GWL_ExtendedBuildRow*,uint32_t);
typedef GWL_Status (GWL_CALL *GWL_ReadExtendedEquipment)(uint32_t,const GWL_Request*,GWL_ConfigurationScope,GWL_Result*,GWL_ExtendedEquipmentRow*,uint32_t);
typedef GWL_Status (GWL_CALL *GWL_ReadBoundItems)(uint32_t,const GWL_Request*,GWL_Result*,GWL_BoundItemRow*,uint32_t);
typedef struct GWL_ApiV1_5 {
    GWL_ApiV1_4 location;
    GWL_ReadExtendedBuild read_extended_build;
    GWL_ReadPets read_extended_pets;
    GWL_ReadExtendedEquipment read_extended_equipment;
    GWL_ReadBoundItems read_bound_inventory, read_bound_shared_inventory, read_bound_bank;
} GWL_ApiV1_5;
/* Independent Vault acquisition preserves the previously shared 1.5 prefix.
 * A group summary (objective_id=0) precedes its objective rows. Membership
 * describes the observed collection, NOT account entitlement or chest state.
 * COMPLETE requires a current period and independently established complete
 * membership; a zero objective_count is valid only under that same proof.
 * PARTIAL rows do not establish removal of omitted objectives. UNKNOWN has
 * no objective rows. All timestamps are observed UTC end times, not guessed
 * reset schedules. A missing period is not authority to replace current data. */
#define GWL_ABI_INDEPENDENT_VAULT_MINOR 6u
#define GWL_CAP_INDEPENDENT_VAULT (UINT64_C(1)<<23)
#define GWL_VAULT_MEMBERSHIP_UNKNOWN 0u
#define GWL_VAULT_MEMBERSHIP_PARTIAL 1u
#define GWL_VAULT_MEMBERSHIP_COMPLETE 2u
#define GWL_MAX_VAULT_OBSERVATIONS (GWL_MAX_OBJECTIVES+3u)
typedef struct GWL_VaultObservation {
    uint32_t group, objective_id, membership, objective_count;
    GWL_U64 period_end_unix_ms;
    GWL_U32 required, progress, completed, claimed;
} GWL_VaultObservation;
typedef GWL_Status (GWL_CALL *GWL_ReadIndependentVault)(uint32_t,const GWL_Request*,GWL_Result*,GWL_VaultObservation*,uint32_t);
typedef struct GWL_ApiV1_6 {
    GWL_ApiV1_5 extended;
    GWL_ReadIndependentVault read_independent_vault;
} GWL_ApiV1_6;
/* ABI 1.7: occupied equipment instance equivalence within one result.
 * Known positive groups identify the same observed instance; distinct groups
 * identify distinct instances. Groups are neither native IDs nor persistent
 * identifiers, and do not establish Armory provenance. */
#define GWL_ABI_EQUIPMENT_INSTANCES_MINOR 7u
#define GWL_CAP_EQUIPMENT_INSTANCES (UINT64_C(1)<<24)
typedef struct GWL_EquipmentInstanceRow {
    GWL_ExtendedEquipmentRow equipment;
    GWL_U32 instance_group;
} GWL_EquipmentInstanceRow;
typedef GWL_Status (GWL_CALL *GWL_ReadEquipmentInstances)(uint32_t,const GWL_Request*,GWL_ConfigurationScope,GWL_Result*,GWL_EquipmentInstanceRow*,uint32_t);
typedef struct GWL_ApiV1_7 {
    GWL_ApiV1_6 vault;
    GWL_ReadEquipmentInstances read_equipment_instances;
} GWL_ApiV1_7;
/* ABI 1.8: one bounded achievement definition/member page. Query category 0
 * selects the global definition index; positive IDs select current native
 * category membership (not UI visibility or entitlement). Positions are
 * implicit: start + row index. Position state uses GWL_SLOT_*: EMPTY is a
 * successfully read null definition reference, not uncompleted achievement;
 * UNKNOWN is unresolved/unreadable. Only OCCUPIED carries an achievement ID.
 * Progress is observed accumulated credit, not the displayed current tier.
 * Completed means the qualified final target is met, not reward claim,
 * repeat exhaustion, or visibility.
 * The bitfield reports observed zero-based credit indices; definition_extent
 * is not necessarily its length or the UI checklist length. Do not truncate
 * words to extent or infer completion of an omitted position. Rotation is
 * an observed sequence token, not a reset deadline or persistent period ID.
 * GWL_OK means complete identified/empty positional coverage for this page alone.
 * Optional absent progress does not downgrade identified membership.
 * Pages are distinct observations, not an atomic whole-account snapshot. */
#define GWL_ABI_ACHIEVEMENTS_MINOR 8u
#define GWL_CAP_ACHIEVEMENTS (UINT64_C(1)<<25)
#define GWL_MAX_ACHIEVEMENT_PAGE 64u
#define GWL_MAX_ACHIEVEMENT_WORDS 64u
typedef struct GWL_AchievementQuery {
    uint32_t size, category_id, start, limit;
} GWL_AchievementQuery;
typedef struct GWL_AchievementRow {
    uint32_t position_state, reserved;
    GWL_U32 achievement_id, required, progress, completed, definition_extent, objective_word_count;
    uint32_t objective_bits[GWL_MAX_ACHIEVEMENT_WORDS];
} GWL_AchievementRow;
typedef struct GWL_AchievementPage {
    uint32_t size, category_id, start, total, count, reserved;
    GWL_U32 rotation;
    GWL_AchievementRow rows[GWL_MAX_ACHIEVEMENT_PAGE];
} GWL_AchievementPage;
/* Result.count is one page, including a qualified zero-row page.
 * page_bytes is writable capacity; no caller storage changes on failure. */
typedef GWL_Status (GWL_CALL *GWL_ReadAchievements)(uint32_t,const GWL_Request*,const GWL_AchievementQuery*,GWL_Result*,GWL_AchievementPage*,uint32_t);
typedef struct GWL_ApiV1_8 {
    GWL_ApiV1_7 instances;
    GWL_ReadAchievements read_achievements;
} GWL_ApiV1_8;
/* ABI 1.9: account Legendary Armory unlocked quantities, not equipment use.
 * OK establishes complete identified membership of an initialized map;
 * PARTIAL establishes only returned members. Quantity is independent:
 * unknown is not zero. Empty/uninitialized membership is not yet qualified. */
#define GWL_ABI_ARMORY_MINOR 9u
#define GWL_CAP_LEGENDARY_ARMORY (UINT64_C(1)<<26)
#define GWL_MAX_ARMORY_ROWS 4096u
typedef struct GWL_ArmoryRow {
    uint32_t item_id,reserved;
    GWL_U32 unlocked;
} GWL_ArmoryRow;
typedef GWL_Status (GWL_CALL *GWL_ReadArmory)(uint32_t,const GWL_Request*,GWL_Result*,GWL_ArmoryRow*,uint32_t);
typedef struct GWL_ApiV1_9 {
    GWL_ApiV1_8 achievements;
    GWL_ReadArmory read_armory;
} GWL_ApiV1_9;
typedef GWL_Status (GWL_CALL *GWL_Discover)(uint32_t,uint32_t,uint32_t,GWL_Api*);
GWL_EXPORT GWL_Status GWL_CALL GW2Live_GetInterface(uint32_t major,uint32_t minor,uint32_t capacity,GWL_Api* output);
#ifdef __cplusplus
}
#endif
#endif
