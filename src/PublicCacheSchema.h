#pragma once
#include "Database.h"
#include "ConnectionOwner.h"
#include "StoragePaths.h"
#include <mutex>
#include <atomic>
#include <string_view>
namespace AlterEgo::Cache {
// Public reference owner. Locally learned aliases, Wiki failure evidence and
// attempt watermarks are LOCAL ONLY, never part of a distributable seed.
// A later seed validator must positively allowlist tables, fields and datasets;
// the runtime schema is not a distribution allowlist.
inline constexpr int kPublicApplicationId=Storage::Rev1::PublicApplicationId;
inline constexpr int kPublicSchemaVersion=Storage::Rev1::SchemaVersion;
inline void CreatePublicCacheSchema(Database::Connection& db,int version){
    if(version!=kPublicSchemaVersion)throw Database::Error(SQLITE_ERROR,"Unknown public cache schema");
    db.Exec(R"SQL(
CREATE TABLE reference_freshness(dataset TEXT PRIMARY KEY, saved_at INTEGER NOT NULL) STRICT;
-- Local operational diagnostics, never part of distributable reference data.
CREATE TABLE public_catalog_failures(dataset TEXT PRIMARY KEY CHECK(dataset IN ('public_item_discovery','public_upgrades')),
    attempted_us INTEGER NOT NULL CHECK(attempted_us>0), stage INTEGER NOT NULL CHECK(stage BETWEEN 1 AND 7),
    batch_first_id INTEGER CHECK(batch_first_id BETWEEN 1 AND 4294967295),
    CHECK((stage IN (3,4))=(batch_first_id IS NOT NULL))) STRICT;
CREATE TABLE achievement_names(id INTEGER PRIMARY KEY, name TEXT NOT NULL) STRICT;
CREATE TABLE achievement_definitions(id INTEGER PRIMARY KEY, name TEXT NOT NULL,
    description TEXT NOT NULL, requirement TEXT NOT NULL, icon_url TEXT NOT NULL,
    type TEXT NOT NULL, max_count INTEGER NOT NULL, total_ap INTEGER NOT NULL,
    locked_text TEXT, point_cap INTEGER CHECK(point_cap>=-1),
    tiers_known INTEGER NOT NULL DEFAULT 0 CHECK(tiers_known IN (0,1)),
    rewards_known INTEGER NOT NULL DEFAULT 0 CHECK(rewards_known IN (0,1)),
    bits_state INTEGER NOT NULL DEFAULT 0 CHECK(bits_state IN (0,1,2))) STRICT;
CREATE TABLE achievement_tiers(id INTEGER NOT NULL REFERENCES achievement_definitions(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL CHECK(ordinal>=0), required_count INTEGER NOT NULL CHECK(required_count>=0),
    points INTEGER NOT NULL CHECK(points>=0), PRIMARY KEY(id,ordinal)) STRICT;
CREATE TABLE achievement_rewards(id INTEGER NOT NULL REFERENCES achievement_definitions(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL CHECK(ordinal>=0), type TEXT NOT NULL CHECK(length(type)>0),
    reward_id INTEGER CHECK(reward_id BETWEEN 1 AND 4294967295), quantity INTEGER CHECK(quantity>=0),
    region TEXT, PRIMARY KEY(id,ordinal)) STRICT;
CREATE TABLE achievement_definition_flags(id INTEGER NOT NULL REFERENCES achievement_definitions(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL, flag TEXT NOT NULL, PRIMARY KEY(id,ordinal)) STRICT;
CREATE TABLE achievement_prerequisites(id INTEGER NOT NULL REFERENCES achievement_definitions(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL, prerequisite INTEGER NOT NULL, PRIMARY KEY(id,ordinal)) STRICT;
CREATE TABLE achievement_bits(id INTEGER NOT NULL REFERENCES achievement_definitions(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL CHECK(ordinal>=0), type TEXT CHECK(length(type)>0), item_id INTEGER CHECK(item_id BETWEEN 0 AND 4294967295),
    text TEXT, present_mask INTEGER NOT NULL CHECK(present_mask BETWEEN 0 AND 7),
    CHECK(type IS NULL OR (present_mask & 1)<>0),
    CHECK(item_id IS NULL OR (present_mask & 2)<>0),
    CHECK(text IS NULL OR (present_mask & 4)<>0), PRIMARY KEY(id,ordinal)) STRICT;
CREATE TABLE achievement_groups(id TEXT PRIMARY KEY, ordinal INTEGER NOT NULL,
    name TEXT NOT NULL, description TEXT NOT NULL, display_order INTEGER NOT NULL) STRICT;
CREATE TABLE achievement_categories(id INTEGER PRIMARY KEY, name TEXT NOT NULL, description TEXT NOT NULL,
    display_order INTEGER NOT NULL, icon_url TEXT NOT NULL) STRICT;
CREATE TABLE achievement_group_categories(group_id TEXT NOT NULL REFERENCES achievement_groups(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL, category_id INTEGER NOT NULL, PRIMARY KEY(group_id,ordinal)) STRICT;
CREATE TABLE achievement_category_members(category_id INTEGER NOT NULL REFERENCES achievement_categories(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL, achievement_id INTEGER NOT NULL, PRIMARY KEY(category_id,ordinal)) STRICT;
CREATE TABLE skins(id INTEGER PRIMARY KEY, name TEXT NOT NULL, type TEXT NOT NULL,
    subtype TEXT NOT NULL DEFAULT '', weight_class TEXT NOT NULL, rarity TEXT NOT NULL,
    icon TEXT NOT NULL, dye_slot_count INTEGER,
    catalog INTEGER NOT NULL DEFAULT 0 CHECK(catalog IN (0,1)),
    fashion INTEGER NOT NULL DEFAULT 0 CHECK(fashion IN (0,1)),
    common_verified_at INTEGER NOT NULL DEFAULT 0 CHECK(common_verified_at>=0),
    catalog_verified_at INTEGER NOT NULL DEFAULT 0 CHECK(catalog_verified_at>=0),
    dye_verified_at INTEGER NOT NULL DEFAULT 0 CHECK(dye_verified_at>=0)) STRICT;
CREATE TABLE skin_flags(skin_id INTEGER NOT NULL REFERENCES skins(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL, value TEXT NOT NULL, PRIMARY KEY(skin_id,ordinal)) STRICT;
CREATE TABLE skin_restrictions(skin_id INTEGER NOT NULL REFERENCES skins(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL, value TEXT NOT NULL, PRIMARY KEY(skin_id,ordinal)) STRICT;
CREATE TABLE skin_dye_materials(skin_id INTEGER NOT NULL REFERENCES skins(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL, value TEXT NOT NULL, PRIMARY KEY(skin_id,ordinal)) STRICT;
-- Source dye IDs may be unstable; these are observations, not defaults
-- inferred for appearance rendering. Each field retains its own watermark.
CREATE TABLE skin_extra_snapshots(skin_id INTEGER NOT NULL REFERENCES skins(id) ON DELETE CASCADE,
    field TEXT NOT NULL CHECK(field IN ('description','damage_type','default_dyes','dye_overrides')),
    observed_at INTEGER NOT NULL CHECK(observed_at>=0), text_value TEXT,
    CHECK((field IN ('description','damage_type') AND text_value IS NOT NULL) OR
          (field IN ('default_dyes','dye_overrides') AND text_value IS NULL)),
    PRIMARY KEY(skin_id,field)) STRICT;
CREATE TABLE skin_dye_layouts(skin_id INTEGER NOT NULL,field TEXT NOT NULL CHECK(field IN ('default_dyes','dye_overrides')),
    variant TEXT NOT NULL CHECK(length(variant)<=64), PRIMARY KEY(skin_id,field,variant),
    FOREIGN KEY(skin_id,field) REFERENCES skin_extra_snapshots(skin_id,field) ON DELETE CASCADE) STRICT;
CREATE TABLE skin_dye_slots(skin_id INTEGER NOT NULL,field TEXT NOT NULL,variant TEXT NOT NULL,
    ordinal INTEGER NOT NULL CHECK(ordinal BETWEEN 0 AND 3), usable INTEGER NOT NULL CHECK(usable IN (0,1)),
    color_id INTEGER CHECK(color_id BETWEEN 0 AND 4294967295), material TEXT,
    CHECK(usable=1 OR (color_id IS NULL AND material IS NULL)),
    PRIMARY KEY(skin_id,field,variant,ordinal),
    FOREIGN KEY(skin_id,field,variant) REFERENCES skin_dye_layouts(skin_id,field,variant) ON DELETE CASCADE) STRICT;
CREATE TABLE commerce_skin_items(skin_id INTEGER NOT NULL, item_id INTEGER NOT NULL,
    ordinal INTEGER NOT NULL, PRIMARY KEY(skin_id,item_id), UNIQUE(skin_id,ordinal)) STRICT;
CREATE TABLE commerce_vendor_prices(skin_id INTEGER PRIMARY KEY, copper INTEGER NOT NULL) STRICT;
CREATE TABLE reference_metadata_snapshots(dataset TEXT PRIMARY KEY, captured_at INTEGER NOT NULL CHECK(captured_at>=0)) STRICT;
CREATE TABLE reference_specializations(id INTEGER PRIMARY KEY CHECK(id BETWEEN 0 AND 4294967295),
    "name" TEXT NOT NULL,
    "icon" TEXT NOT NULL,
    "background" TEXT NOT NULL,
    "profession" TEXT NOT NULL,
    "profession_icon" TEXT NOT NULL,
    "profession_icon_big" TEXT NOT NULL,
    "elite" INTEGER NOT NULL CHECK("elite" IN (0,1)),
    weapon_trait INTEGER CHECK(weapon_trait BETWEEN 0 AND 4294967295),
    weapon_trait_known INTEGER NOT NULL CHECK(weapon_trait_known IN (0,1)),
    CHECK(weapon_trait IS NULL OR weapon_trait_known=1)) STRICT;
CREATE TABLE reference_specializations_minor_traits(id INTEGER NOT NULL REFERENCES reference_specializations(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL, value INTEGER NOT NULL, PRIMARY KEY(id,ordinal)) STRICT;
CREATE TABLE reference_specializations_major_traits(id INTEGER NOT NULL REFERENCES reference_specializations(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL, value INTEGER NOT NULL, PRIMARY KEY(id,ordinal)) STRICT;
CREATE TABLE reference_traits(id INTEGER PRIMARY KEY CHECK(id BETWEEN 0 AND 4294967295),
    "name" TEXT NOT NULL,
    "icon" TEXT NOT NULL,
    "description" TEXT NOT NULL,
    "tier" INTEGER NOT NULL,
    "order" INTEGER NOT NULL,
    "slot" TEXT NOT NULL,
    "facts" TEXT,
    optional_metadata TEXT) STRICT;
CREATE TABLE reference_skills(id INTEGER PRIMARY KEY CHECK(id BETWEEN 0 AND 4294967295),
    "name" TEXT NOT NULL,
    "icon" TEXT NOT NULL,
    "description" TEXT NOT NULL,
    "type" TEXT NOT NULL,
    "specialization" INTEGER NOT NULL,
    "facts" TEXT,
    no_underwater INTEGER CHECK(no_underwater IN (0,1)),
    optional_metadata TEXT) STRICT;
CREATE TABLE reference_skills_professions(id INTEGER NOT NULL REFERENCES reference_skills(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL, value TEXT NOT NULL, PRIMARY KEY(id,ordinal)) STRICT;
CREATE TABLE reference_itemstats(id INTEGER PRIMARY KEY CHECK(id BETWEEN 0 AND 4294967295),
    "name" TEXT NOT NULL,
    formula_kind INTEGER NOT NULL DEFAULT 0 CHECK(formula_kind IN (0,1,2))) STRICT;
CREATE TABLE reference_itemstats_attributes(id INTEGER NOT NULL REFERENCES reference_itemstats(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL CHECK(ordinal>=0), value TEXT NOT NULL,
    multiplier REAL CHECK(abs(multiplier)<=1000000000),
    offset_value REAL CHECK(abs(offset_value)<=1000000000),
    present_mask INTEGER NOT NULL DEFAULT 0 CHECK(present_mask BETWEEN 0 AND 3),
    CHECK(multiplier IS NULL OR (present_mask & 1)<>0),
    CHECK(offset_value IS NULL OR (present_mask & 2)<>0), PRIMARY KEY(id,ordinal), UNIQUE(id,value)) STRICT;
CREATE TABLE reference_dyes(id INTEGER PRIMARY KEY CHECK(id BETWEEN 0 AND 4294967295),
    "name" TEXT NOT NULL,
    base_r INTEGER NOT NULL,
    base_g INTEGER NOT NULL,
    base_b INTEGER NOT NULL,
    cloth_r INTEGER NOT NULL,
    cloth_g INTEGER NOT NULL,
    cloth_b INTEGER NOT NULL,
    leather_r INTEGER NOT NULL,
    leather_g INTEGER NOT NULL,
    leather_b INTEGER NOT NULL,
    metal_r INTEGER NOT NULL,
    metal_g INTEGER NOT NULL,
    metal_b INTEGER NOT NULL,
    item_id INTEGER CHECK(item_id BETWEEN 0 AND 4294967295),
    categories_known INTEGER NOT NULL DEFAULT 0 CHECK(categories_known IN (0,1)),
    materials_known INTEGER NOT NULL DEFAULT 0 CHECK(materials_known IN (0,1))) STRICT;
CREATE TABLE reference_dye_categories(id INTEGER NOT NULL REFERENCES reference_dyes(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL CHECK(ordinal>=0), value TEXT NOT NULL, PRIMARY KEY(id,ordinal)) STRICT;
CREATE TABLE reference_dye_materials(id INTEGER NOT NULL REFERENCES reference_dyes(id) ON DELETE CASCADE,
    material TEXT NOT NULL CHECK(material IN ('cloth','leather','metal','fur')),
    brightness REAL,contrast REAL,hue REAL,saturation REAL,lightness REAL,
    r INTEGER CHECK(r BETWEEN 0 AND 255),g INTEGER CHECK(g BETWEEN 0 AND 255),b INTEGER CHECK(b BETWEEN 0 AND 255),
    CHECK((r IS NULL AND g IS NULL AND b IS NULL) OR (r IS NOT NULL AND g IS NOT NULL AND b IS NOT NULL)),
    PRIMARY KEY(id,material)) STRICT;
CREATE TABLE reference_items(id INTEGER PRIMARY KEY CHECK(id BETWEEN 1 AND 4294967295),
    name TEXT NOT NULL DEFAULT '', icon TEXT NOT NULL DEFAULT '', rarity TEXT NOT NULL DEFAULT '',
    type TEXT NOT NULL DEFAULT '', description TEXT NOT NULL DEFAULT '', chat_link TEXT NOT NULL DEFAULT '',
    default_skin INTEGER NOT NULL DEFAULT 0, details TEXT,
    complete INTEGER NOT NULL DEFAULT 0 CHECK(complete IN (0,1)),
    verified_at INTEGER NOT NULL DEFAULT 0 CHECK(verified_at>=0),
    optional_metadata TEXT,
    partial_name_us INTEGER CHECK(partial_name_us IS NULL OR (partial_name_us>=0 AND complete=0))) STRICT;
CREATE TABLE item_name_aliases(name TEXT PRIMARY KEY CHECK(length(name)>0),
    item_id INTEGER NOT NULL REFERENCES reference_items(id)) STRICT;
CREATE TABLE commerce_item_name_ids(item_id INTEGER PRIMARY KEY REFERENCES reference_items(id)) STRICT;
CREATE TABLE wiki_cache_state(kind TEXT PRIMARY KEY CHECK(kind IN ('metadata','failures'))) STRICT;
CREATE TABLE wiki_skin_metadata(skin_id INTEGER PRIMARY KEY CHECK(skin_id BETWEEN 1 AND 4294967295),
    acquisition TEXT NOT NULL, collection TEXT NOT NULL, set_name TEXT NOT NULL,
    vendor_name TEXT NOT NULL, vendor_location TEXT NOT NULL, vendor_waypoint TEXT NOT NULL,
    vendor_cost TEXT NOT NULL, vendor_cost_keys TEXT NOT NULL) STRICT;
-- Local-only validated image provenance; never include in public seeds.
CREATE TABLE wiki_preview_sources(skin_id INTEGER PRIMARY KEY CHECK(skin_id BETWEEN 1 AND 4294967295),
    file TEXT NOT NULL, url TEXT NOT NULL, page TEXT NOT NULL, revision TEXT NOT NULL,
    verified_at INTEGER NOT NULL CHECK(verified_at>0), selection_version INTEGER NOT NULL CHECK(selection_version BETWEEN 1 AND 2147483647)) STRICT;
CREATE TABLE wiki_skin_failures(skin_id INTEGER PRIMARY KEY CHECK(skin_id BETWEEN 1 AND 4294967295),
    failed_at INTEGER NOT NULL CHECK(failed_at>=0)) STRICT;
CREATE TABLE wiki_currency_failures(currency TEXT PRIMARY KEY CHECK(length(currency)>0),
    failed_at INTEGER NOT NULL CHECK(failed_at>=0)) STRICT;
CREATE TABLE native_currencies(id INTEGER PRIMARY KEY,name TEXT NOT NULL,description TEXT NOT NULL,sort_order INTEGER NOT NULL,
    icon TEXT NOT NULL DEFAULT '',
    icon_known INTEGER NOT NULL DEFAULT 0 CHECK(icon_known IN (0,1))) STRICT;
CREATE TABLE native_item_flags(item_id INTEGER PRIMARY KEY,account_bound INTEGER NOT NULL,soulbound INTEGER NOT NULL,bind_on_use INTEGER NOT NULL) STRICT;
CREATE TABLE public_item_index(id INTEGER PRIMARY KEY CHECK(id BETWEEN 1 AND 4294967295)) STRICT;
CREATE TABLE public_upgrade_items(id INTEGER PRIMARY KEY REFERENCES reference_items(id) ON DELETE CASCADE,
    kind TEXT NOT NULL CHECK(kind IN ('Rune','Sigil','Relic','Infusion','Enrichment'))) STRICT;
CREATE TABLE public_vault_objectives(id INTEGER PRIMARY KEY CHECK(id BETWEEN 1 AND 4294967295),
    title TEXT NOT NULL, track TEXT NOT NULL, acclaim INTEGER NOT NULL CHECK(acclaim>=0)) STRICT;
CREATE TABLE public_pets(id INTEGER PRIMARY KEY CHECK(id BETWEEN 1 AND 255),
    name TEXT NOT NULL, icon TEXT NOT NULL,
    description TEXT,
    skills_known INTEGER NOT NULL DEFAULT 0 CHECK(skills_known IN (0,1))) STRICT;
CREATE TABLE public_legends(code INTEGER PRIMARY KEY CHECK(code BETWEEN 1 AND 255),
    api_id TEXT NOT NULL UNIQUE CHECK(length(api_id)>0), swap_skill INTEGER NOT NULL CHECK(swap_skill>0),
    name TEXT NOT NULL, icon TEXT NOT NULL,
    heal INTEGER CHECK(heal BETWEEN 0 AND 4294967295),
    elite INTEGER CHECK(elite BETWEEN 0 AND 4294967295),
    utilities_known INTEGER NOT NULL DEFAULT 0 CHECK(utilities_known IN (0,1))) STRICT;
CREATE TABLE wiki_special_event(singleton INTEGER PRIMARY KEY CHECK(singleton=1),
    success INTEGER NOT NULL CHECK(success>=0), attempt INTEGER NOT NULL CHECK(attempt>=0),
    body TEXT NOT NULL CHECK(length(CAST(body AS BLOB))<=4194304),
    CHECK((success=0 AND body='') OR (success>0 AND length(body)>0))) STRICT;
CREATE TABLE wiki_event_starts(label TEXT NOT NULL CHECK(length(label)>0),
    minute INTEGER NOT NULL CHECK(minute BETWEEN 0 AND 1439), PRIMARY KEY(label,minute)) STRICT;
CREATE TABLE wiki_event_snapshot(singleton INTEGER PRIMARY KEY CHECK(singleton=1),
    embedded INTEGER NOT NULL CHECK(embedded IN (0,1))) STRICT;
CREATE TABLE wiki_skin_freshness(skin_id INTEGER PRIMARY KEY CHECK(skin_id BETWEEN 1 AND 4294967295),
    success INTEGER NOT NULL CHECK(success>=0), attempt INTEGER NOT NULL CHECK(attempt>=0)) STRICT;
CREATE TABLE public_vault_season(
    singleton INTEGER PRIMARY KEY CHECK(singleton=1),
    verified_at INTEGER NOT NULL CHECK(verified_at>0),
    season_end INTEGER NOT NULL CHECK(season_end>verified_at)
) STRICT;
CREATE TABLE public_reference_failures(dataset TEXT NOT NULL CHECK(dataset IN ('items','skills','traits','specializations')),
    id INTEGER NOT NULL CHECK(id BETWEEN 1 AND 4294967295), failed_us INTEGER NOT NULL CHECK(failed_us>0),
    PRIMARY KEY(dataset,id)) STRICT;
CREATE TABLE reference_record_watermarks(dataset TEXT NOT NULL,
    id INTEGER NOT NULL CHECK(id BETWEEN 0 AND 4294967295),
    request_at INTEGER NOT NULL CHECK(request_at>0), PRIMARY KEY(dataset,id)) STRICT;
CREATE TABLE public_professions(id TEXT PRIMARY KEY,code INTEGER NOT NULL CHECK(code BETWEEN 1 AND 9),name TEXT NOT NULL,icon TEXT NOT NULL,icon_big TEXT NOT NULL,schema_version TEXT NOT NULL) STRICT;
CREATE TABLE public_profession_extra_snapshots(profession TEXT NOT NULL REFERENCES public_professions(id) ON DELETE CASCADE,
    field TEXT NOT NULL CHECK(field IN ('training','flags','skills')), observed_at INTEGER NOT NULL CHECK(observed_at>0),
    PRIMARY KEY(profession,field)) STRICT;
CREATE TABLE public_profession_training(profession TEXT NOT NULL REFERENCES public_professions(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL CHECK(ordinal>=0), training_id INTEGER NOT NULL CHECK(training_id BETWEEN 0 AND 4294967295),
    category TEXT NOT NULL, name TEXT NOT NULL, track_known INTEGER NOT NULL CHECK(track_known IN (0,1)), PRIMARY KEY(profession,ordinal)) STRICT;
CREATE TABLE public_profession_training_steps(profession TEXT NOT NULL,training_ordinal INTEGER NOT NULL,
    ordinal INTEGER NOT NULL CHECK(ordinal>=0), cost INTEGER NOT NULL CHECK(cost BETWEEN 0 AND 4294967295),
    type TEXT NOT NULL, skill_id INTEGER CHECK(skill_id BETWEEN 0 AND 4294967295),trait_id INTEGER CHECK(trait_id BETWEEN 0 AND 4294967295),
    PRIMARY KEY(profession,training_ordinal,ordinal),
    FOREIGN KEY(profession,training_ordinal) REFERENCES public_profession_training(profession,ordinal) ON DELETE CASCADE) STRICT;
CREATE TABLE public_profession_flags(profession TEXT NOT NULL REFERENCES public_professions(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL CHECK(ordinal>=0),flag TEXT NOT NULL,PRIMARY KEY(profession,ordinal)) STRICT;
CREATE TABLE public_profession_skills(profession TEXT NOT NULL REFERENCES public_professions(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL CHECK(ordinal>=0),skill_id INTEGER NOT NULL CHECK(skill_id BETWEEN 0 AND 4294967295),
    slot TEXT,type TEXT,source TEXT,PRIMARY KEY(profession,ordinal)) STRICT;
CREATE TABLE public_profession_specs(profession TEXT NOT NULL REFERENCES public_professions(id) ON DELETE CASCADE,ordinal INTEGER NOT NULL,spec INTEGER NOT NULL CHECK(spec BETWEEN 1 AND 4294967295),PRIMARY KEY(profession,ordinal),UNIQUE(profession,spec)) STRICT;
CREATE TABLE public_profession_palettes(profession TEXT NOT NULL REFERENCES public_professions(id) ON DELETE CASCADE,ordinal INTEGER NOT NULL,palette INTEGER NOT NULL CHECK(palette BETWEEN 0 AND 65535),skill INTEGER NOT NULL CHECK(skill BETWEEN 1 AND 4294967295),PRIMARY KEY(profession,ordinal)) STRICT;
CREATE TABLE public_profession_weapons(profession TEXT NOT NULL REFERENCES public_professions(id) ON DELETE CASCADE,weapon TEXT NOT NULL,specialization INTEGER NOT NULL CHECK(specialization BETWEEN 0 AND 4294967295),PRIMARY KEY(profession,weapon)) STRICT;
CREATE TABLE public_profession_weapon_flags(profession TEXT NOT NULL,weapon TEXT NOT NULL,ordinal INTEGER NOT NULL,flag TEXT NOT NULL,PRIMARY KEY(profession,weapon,ordinal),FOREIGN KEY(profession,weapon) REFERENCES public_profession_weapons(profession,weapon) ON DELETE CASCADE) STRICT;
CREATE TABLE public_profession_weapon_skills(profession TEXT NOT NULL,weapon TEXT NOT NULL,ordinal INTEGER NOT NULL,skill INTEGER NOT NULL CHECK(skill BETWEEN 1 AND 4294967295),slot TEXT NOT NULL,offhand TEXT NOT NULL,attunement TEXT NOT NULL,PRIMARY KEY(profession,weapon,ordinal),FOREIGN KEY(profession,weapon) REFERENCES public_profession_weapons(profession,weapon) ON DELETE CASCADE) STRICT;
CREATE TABLE public_pet_skills(pet_id INTEGER NOT NULL REFERENCES public_pets(id) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL CHECK(ordinal>=0),skill_id INTEGER NOT NULL CHECK(skill_id BETWEEN 1 AND 4294967295),
    PRIMARY KEY(pet_id,ordinal)) STRICT;
CREATE TABLE public_legend_utilities(code INTEGER NOT NULL REFERENCES public_legends(code) ON DELETE CASCADE,
    ordinal INTEGER NOT NULL CHECK(ordinal>=0),skill_id INTEGER NOT NULL CHECK(skill_id BETWEEN 1 AND 4294967295),
    PRIMARY KEY(code,ordinal)) STRICT;
CREATE TABLE public_additional_snapshots(dataset TEXT PRIMARY KEY CHECK(dataset IN ('mount_types','mount_skins','gliders','minis','outfits','titles','novelties','jadebots','skiffs','finishers','mailcarriers','emotes','home_nodes','home_cats','homestead_glyphs','dailycrafting','homestead_decorations','materials','masteries','recipes')),observed_us INTEGER NOT NULL CHECK(observed_us>0),complete INTEGER NOT NULL) STRICT;
CREATE TABLE public_additional_definitions(dataset TEXT NOT NULL REFERENCES public_additional_snapshots ON DELETE CASCADE,id TEXT NOT NULL CHECK(length(id) BETWEEN 1 AND 128),observed_us INTEGER NOT NULL,PRIMARY KEY(dataset,id)) STRICT;
CREATE TABLE public_additional_values(dataset TEXT NOT NULL,id TEXT NOT NULL,
    field TEXT NOT NULL CHECK(field IN ('name','description','icon','order','mount','guid','mount_guid','default_skin','item_id','skills','skins','dye_slots','unlock_items','default_dyes','achievement','achievements','slot','unlock_item','unlock_details','unlock','ap_required','flags','commands','hint','max_count','categories','items','region','requirement','background','levels','levels.name','levels.description','levels.instruction','levels.icon','levels.point_cost','levels.exp_cost','type','output_item_id','output_item_count','output_upgrade_id','time_to_craft_ms','disciplines','min_rating','ingredients','ingredients.type','ingredients.id','ingredients.count','guild_ingredients','guild_ingredients.upgrade_id','guild_ingredients.count','chat_link')),
    ordinal INTEGER NOT NULL CHECK(ordinal BETWEEN -1 AND 4095),kind TEXT NOT NULL CHECK(kind IN ('null','text','number','array','pair','object')),
    number_value INTEGER CHECK(number_value BETWEEN 0 AND 4294967295),text_value TEXT CHECK(length(text_value)<=8192),present_mask INTEGER NOT NULL CHECK(present_mask BETWEEN 0 AND 3),
    CHECK((kind='null' AND number_value IS NULL AND text_value IS NULL AND present_mask=0)
       OR (kind='text' AND number_value IS NULL AND text_value IS NOT NULL AND present_mask=0)
       OR (kind='number' AND number_value IS NOT NULL AND text_value IS NULL AND present_mask=0)
       OR (kind='array' AND ordinal=-1 AND number_value BETWEEN 0 AND 4096 AND number_value IS NOT NULL AND text_value IS NULL AND present_mask=0)
       OR (kind='pair' AND ordinal>=0 AND ((present_mask&1)<>0 OR number_value IS NULL) AND ((present_mask&2)<>0 OR text_value IS NULL))
       OR (kind='object' AND ordinal>=0 AND number_value IS NULL AND text_value IS NULL AND present_mask=0)),
    PRIMARY KEY(dataset,id,field,ordinal),FOREIGN KEY(dataset,id) REFERENCES public_additional_definitions ON DELETE CASCADE) STRICT;
CREATE INDEX achievement_name_search ON achievement_names(name COLLATE NOCASE);
CREATE INDEX achievement_member_lookup ON achievement_category_members(achievement_id);
CREATE INDEX skin_categories ON skins(type,subtype,weight_class);
CREATE INDEX commerce_item_skins ON commerce_skin_items(item_id);
CREATE INDEX reference_items_name ON reference_items(name);
)SQL");
}
inline std::mutex& PublicCacheMutex(){Database::RequireOutsideRepository();static std::mutex mutex;return mutex;}
// Session-local invalidation token, NOT a verified retrieval watermark.
// All runtime catalog mutation and inventory publication share PublicCacheMutex.
// Rollback or reopening may conservatively invalidate; neither authorizes new
// metadata. No persistent counter, per-row SQL or remote requests are needed.
inline std::atomic<uint64_t>& InventoryPublicEpoch(){
    static std::atomic<uint64_t> epoch{1};return epoch;
}
inline uint64_t InventoryPublicGeneration(){return InventoryPublicEpoch().load();}
inline void InventoryPublicChanged(void*,int,const char* database,const char* table,sqlite3_int64) noexcept {
    if(!database||!table||std::string_view(database)!="main")return;
    const std::string_view name(table);
    if(name=="reference_items"||name=="native_item_flags"||name=="native_currencies"||name=="public_additional_definitions")
        ++InventoryPublicEpoch();
}
class PublicCacheConnection final : public Database::Connection {
public:
    explicit PublicCacheConnection(const std::string& path,OpenMode mode)
        :Database::Connection(path,mode,ExpectedSchema{kPublicApplicationId,kPublicSchemaVersion},JournalMode::Wal,SyncMode::Normal){
        if(Scalar("PRAGMA application_id")==0)
            Database::Migrate(*this,kPublicApplicationId,kPublicSchemaVersion,CreatePublicCacheSchema);
        if(mode!=OpenMode::ReadOnly){
            ObserveRowChanges(InventoryPublicChanged);
            ++InventoryPublicEpoch(); // new owner may reference different committed contents
        }
    }
};
// Runtime SQL shares the same owner for all public reference consumers.
// Direct connections remain available for startup maintenance and offline tools.
inline Database::ConnectionOwner<PublicCacheConnection>& PublicCacheOwner(){
    static Database::ConnectionOwner<PublicCacheConnection> owner;return owner;
}
template<class Fn> auto WithPublicCache(const std::filesystem::path& path,
    Database::Connection::OpenMode mode,Fn fn){
    return PublicCacheOwner().Call(path,mode,std::move(fn));
}
} // namespace AlterEgo::Cache
