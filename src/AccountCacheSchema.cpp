#include "RuntimeLifetime.h"
#include "AccountCacheSchema.h"
#include "DatabaseLayout.h"

namespace AlterEgo::Cache {
namespace {
void WalletSchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TABLE native_wallet_api_observations(
    account TEXT PRIMARY KEY,scope TEXT NOT NULL DEFAULT 'Wallet' CHECK(scope='Wallet'),
    character TEXT NOT NULL DEFAULT '' CHECK(character=''),observed_us INTEGER NOT NULL CHECK(observed_us>0),
    FOREIGN KEY(account,scope,character) REFERENCES native_inventory_scopes ON DELETE CASCADE
) STRICT;
CREATE TABLE native_wallet_provenance(
    account TEXT NOT NULL,currency_id INTEGER NOT NULL CHECK(currency_id BETWEEN 1 AND 4294967295),
    source TEXT NOT NULL CHECK(source IN ('api','api-legacy','live')),
    observed_us INTEGER NOT NULL CHECK(observed_us>0),
    PRIMARY KEY(account,currency_id),
    FOREIGN KEY(account,currency_id) REFERENCES native_wallet ON DELETE CASCADE
) STRICT;
)SQL");
}
void CanonicalAccountV2(Database::Connection& db,int version){
    CreateAccountCacheSchema(db,version);
    WalletSchema(db);
}
}
void VerifyAccountCacheLayout(Database::Connection& db){
    const auto version=db.Scalar("PRAGMA user_version");
    if(version==1)Database::VerifyLayout<CreateAccountCacheSchema>(db);
    else if(version==Storage::Rev1::AccountCacheSchemaVersion)Database::VerifyLayout<CanonicalAccountV2>(db);
    else throw Database::Error(SQLITE_SCHEMA,"Unsupported private cache revision");
}
void CreateAccountCacheSchema(Database::Connection& db,int version){
    if(version==2){
        // Legacy API completion age is a conservative upper bound, not an
        // exact request timestamp. Unstamped rows remain provenance-unknown.
        Database::VerifyLayout<CreateAccountCacheSchema>(db);
        WalletSchema(db);
        db.Exec(R"SQL(
INSERT INTO native_wallet_api_observations(account,observed_us)
SELECT account,success*1000000+999999 FROM native_inventory_scopes
WHERE scope='Wallet' AND character='' AND success BETWEEN 1 AND 9223372036853;
INSERT INTO native_wallet_provenance(account,currency_id,source,observed_us)
SELECT w.account,w.currency_id,'api-legacy',s.observed_us
FROM native_wallet w JOIN native_wallet_api_observations s USING(account)
WHERE w.currency_id BETWEEN 1 AND 4294967295;
)SQL");
        Database::VerifyLayout<CanonicalAccountV2>(db);
        return;
    }
    if(version!=Storage::Rev1::SchemaVersion)throw Database::Error(SQLITE_ERROR,"Unknown account cache schema");
    db.Exec(R"SQL(
CREATE TABLE achievement_snapshots(
    account TEXT PRIMARY KEY CHECK(length(account)>0),
    fetched_at INTEGER NOT NULL CHECK(fetched_at>=0)
) STRICT;
CREATE TABLE achievement_progress(
    account TEXT NOT NULL REFERENCES achievement_snapshots(account) ON DELETE CASCADE,
    id INTEGER NOT NULL CHECK(id BETWEEN 0 AND 4294967295),
    current_count INTEGER NOT NULL, max_count INTEGER NOT NULL,
    done INTEGER NOT NULL CHECK(done IN (0,1)), repeated INTEGER NOT NULL,
    unlocked INTEGER NOT NULL CHECK(unlocked IN (0,1)),
    PRIMARY KEY(account,id)
) STRICT;
CREATE TABLE achievement_completed_bits(
    account TEXT NOT NULL, achievement_id INTEGER NOT NULL,
    bit INTEGER NOT NULL CHECK(bit BETWEEN 0 AND 4294967295),
    PRIMARY KEY(account,achievement_id,bit),
    FOREIGN KEY(account,achievement_id) REFERENCES achievement_progress(account,id) ON DELETE CASCADE
) STRICT;
CREATE TABLE ownership_snapshots(account TEXT PRIMARY KEY CHECK(length(account)>0),
    fetched_at INTEGER NOT NULL CHECK(fetched_at>=0)) STRICT;
CREATE TABLE owned_skins(account TEXT NOT NULL REFERENCES ownership_snapshots(account) ON DELETE CASCADE,
    skin_id INTEGER NOT NULL CHECK(skin_id BETWEEN 0 AND 4294967295),
    PRIMARY KEY(account,skin_id)) STRICT;
CREATE TABLE character_snapshot(singleton INTEGER PRIMARY KEY CHECK(singleton=1), last_updated INTEGER NOT NULL CHECK(last_updated>=0)) STRICT;
CREATE TABLE character_rows(character_id INTEGER PRIMARY KEY, account_name TEXT NOT NULL,
    name TEXT NOT NULL CHECK(length(name)>0),
    race TEXT,
    gender TEXT,
    profession TEXT,
    level INTEGER,
    age INTEGER,
    created TEXT,
    last_modified TEXT,
    data_refreshed INTEGER,
    deaths INTEGER,
    crafting_cached INTEGER,
    active_build_tab INTEGER,
    active_equipment_tab INTEGER,
    core_verified INTEGER NOT NULL DEFAULT 0 CHECK(core_verified>=0),
    builds_verified INTEGER NOT NULL DEFAULT 0 CHECK(builds_verified>=0),
    tabs_verified INTEGER NOT NULL DEFAULT 0 CHECK(tabs_verified>=0),
    physical_verified INTEGER NOT NULL DEFAULT 0 CHECK(physical_verified>=0),
    crafting_verified INTEGER NOT NULL DEFAULT 0 CHECK(crafting_verified>=0), UNIQUE(account_name,name)) STRICT;
CREATE TABLE character_crafting(character_id INTEGER NOT NULL REFERENCES character_rows ON DELETE CASCADE, ordinal INTEGER NOT NULL, discipline TEXT, rating INTEGER, active INTEGER, PRIMARY KEY(character_id,ordinal)) STRICT;
CREATE TABLE character_equipment(character_id INTEGER NOT NULL REFERENCES character_rows ON DELETE CASCADE, ordinal INTEGER NOT NULL, item_id INTEGER,
    slot TEXT,
    skin INTEGER,
    tab INTEGER,
    stat_id INTEGER,
    binding TEXT,
    bound_to TEXT,
    charges INTEGER CHECK(charges>=0),
    physical_supplement INTEGER CHECK(physical_supplement IN (0,1)), PRIMARY KEY(character_id,ordinal)) STRICT;
CREATE TABLE character_equipment_values(character_id INTEGER NOT NULL, equipment_ordinal INTEGER NOT NULL, kind TEXT NOT NULL CHECK(kind IN ('upgrades','infusions','dyes')), ordinal INTEGER NOT NULL, value INTEGER NOT NULL, PRIMARY KEY(character_id,equipment_ordinal,kind,ordinal), FOREIGN KEY(character_id,equipment_ordinal) REFERENCES character_equipment ON DELETE CASCADE) STRICT;
CREATE TABLE character_equipment_attributes(character_id INTEGER NOT NULL, equipment_ordinal INTEGER NOT NULL, attribute TEXT NOT NULL, value INTEGER NOT NULL, PRIMARY KEY(character_id,equipment_ordinal,attribute), FOREIGN KEY(character_id,equipment_ordinal) REFERENCES character_equipment ON DELETE CASCADE) STRICT;
CREATE TABLE character_equipment_tab_names(character_id INTEGER NOT NULL REFERENCES character_rows ON DELETE CASCADE, tab INTEGER NOT NULL, name TEXT NOT NULL, PRIMARY KEY(character_id,tab)) STRICT;
CREATE TABLE character_build_tabs(character_id INTEGER NOT NULL REFERENCES character_rows ON DELETE CASCADE, ordinal INTEGER NOT NULL, tab INTEGER,
    is_active INTEGER,
    name TEXT,
    profession TEXT,
    spec0_id INTEGER,
    spec0_trait0 INTEGER,
    spec0_trait1 INTEGER,
    spec0_trait2 INTEGER,
    spec1_id INTEGER,
    spec1_trait0 INTEGER,
    spec1_trait1 INTEGER,
    spec1_trait2 INTEGER,
    spec2_id INTEGER,
    spec2_trait0 INTEGER,
    spec2_trait1 INTEGER,
    spec2_trait2 INTEGER,
    bar0_heal INTEGER,
    bar0_utility0 INTEGER,
    bar0_utility1 INTEGER,
    bar0_utility2 INTEGER,
    bar0_elite INTEGER,
    bar1_heal INTEGER,
    bar1_utility0 INTEGER,
    bar1_utility1 INTEGER,
    bar1_utility2 INTEGER,
    bar1_elite INTEGER,
    pet0 INTEGER,
    pet1 INTEGER,
    pet2 INTEGER,
    pet3 INTEGER,
    legend0 TEXT,
    legend1 TEXT,
    legend2 TEXT,
    legend3 TEXT,
    weapons_known INTEGER, PRIMARY KEY(character_id,ordinal)) STRICT;
CREATE TABLE character_build_weapons(character_id INTEGER NOT NULL, build_ordinal INTEGER NOT NULL, ordinal INTEGER NOT NULL, weapon_id INTEGER NOT NULL, PRIMARY KEY(character_id,build_ordinal,ordinal), FOREIGN KEY(character_id,build_ordinal) REFERENCES character_build_tabs ON DELETE CASCADE) STRICT;
CREATE TABLE clears_snapshots(account TEXT PRIMARY KEY CHECK(length(account)>0), fetch_time INTEGER NOT NULL CHECK(fetch_time>=0)) STRICT;
CREATE TABLE clears_sections(account TEXT NOT NULL REFERENCES clears_snapshots ON DELETE CASCADE, section TEXT NOT NULL CHECK(section IN ('dailyFractals','dailyBounties','weeklyWings','weeklyStrikes')),
    fetched_at INTEGER NOT NULL DEFAULT 0 CHECK(fetched_at>=0), PRIMARY KEY(account,section)) STRICT;
CREATE TABLE clears_entries(account TEXT NOT NULL, section TEXT NOT NULL, ordinal INTEGER NOT NULL, id INTEGER NOT NULL, name TEXT NOT NULL, tier TEXT NOT NULL, done INTEGER NOT NULL, current_count INTEGER NOT NULL, max_count INTEGER NOT NULL, PRIMARY KEY(account,section,ordinal), FOREIGN KEY(account,section) REFERENCES clears_sections ON DELETE CASCADE) STRICT;
CREATE TABLE clears_bit_names(account TEXT NOT NULL, section TEXT NOT NULL, entry_ordinal INTEGER NOT NULL, ordinal INTEGER NOT NULL, name TEXT NOT NULL, PRIMARY KEY(account,section,entry_ordinal,ordinal), FOREIGN KEY(account,section,entry_ordinal) REFERENCES clears_entries ON DELETE CASCADE) STRICT;
CREATE TABLE clears_bit_done(account TEXT NOT NULL, section TEXT NOT NULL, entry_ordinal INTEGER NOT NULL, ordinal INTEGER NOT NULL, done INTEGER NOT NULL CHECK(done IN (0,1)), PRIMARY KEY(account,section,entry_ordinal,ordinal), FOREIGN KEY(account,section,entry_ordinal) REFERENCES clears_entries ON DELETE CASCADE) STRICT;
CREATE TABLE vault_snapshots(account TEXT PRIMARY KEY CHECK(length(account)>0), fetch_time INTEGER NOT NULL CHECK(fetch_time>=0), season_end INTEGER) STRICT;
CREATE TABLE vault_periods(account TEXT NOT NULL REFERENCES vault_snapshots ON DELETE CASCADE, section TEXT NOT NULL CHECK(section IN ('daily','weekly','special')), meta_current INTEGER NOT NULL, meta_complete INTEGER NOT NULL, meta_astral INTEGER NOT NULL, meta_claimed INTEGER NOT NULL,
    fetched_at INTEGER NOT NULL DEFAULT 0 CHECK(fetched_at>=0), PRIMARY KEY(account,section)) STRICT;
CREATE TABLE vault_objectives(account TEXT NOT NULL, section TEXT NOT NULL, ordinal INTEGER NOT NULL, id INTEGER NOT NULL, title TEXT NOT NULL, track TEXT NOT NULL, acclaim INTEGER NOT NULL, progress_current INTEGER NOT NULL, progress_complete INTEGER NOT NULL, claimed INTEGER NOT NULL, PRIMARY KEY(account,section,ordinal), FOREIGN KEY(account,section) REFERENCES vault_periods ON DELETE CASCADE) STRICT;
CREATE TABLE native_roster_state(account TEXT PRIMARY KEY, fetched_at INTEGER NOT NULL) STRICT;
CREATE TABLE native_rosters(account TEXT NOT NULL REFERENCES native_roster_state(account) ON DELETE CASCADE,character TEXT NOT NULL,PRIMARY KEY(account,character)) STRICT;
CREATE TABLE native_inventory_scopes(account TEXT NOT NULL,scope TEXT NOT NULL,character TEXT NOT NULL,status TEXT NOT NULL,attempted INTEGER NOT NULL,success INTEGER NOT NULL,PRIMARY KEY(account,scope,character)) STRICT;
CREATE TABLE native_character_bags(account TEXT NOT NULL,scope TEXT NOT NULL DEFAULT 'Bags' CHECK(scope='Bags'),character TEXT NOT NULL CHECK(character<>''),position INTEGER NOT NULL CHECK(position BETWEEN 0 AND 4294967294),item_id INTEGER CHECK(item_id BETWEEN 1 AND 4294967295),capacity INTEGER CHECK(capacity BETWEEN 1 AND 4294967295),CHECK(item_id IS NOT NULL OR capacity IS NULL),PRIMARY KEY(account,character,position),FOREIGN KEY(account,scope,character) REFERENCES native_inventory_scopes ON DELETE CASCADE) STRICT;
CREATE TABLE native_inventory_slots(account TEXT NOT NULL,scope TEXT NOT NULL,character TEXT NOT NULL,position TEXT NOT NULL,item_id INTEGER CHECK(item_id BETWEEN 1 AND 4294967295),quantity INTEGER NOT NULL CHECK(quantity>0 OR (quantity=0 AND scope IN ('Materials','Legendary Armory','Bank','Shared inventory','Bags','Delivery box'))),binding INTEGER NOT NULL CHECK(binding BETWEEN 0 AND 3),bound_to TEXT NOT NULL,stat_id INTEGER NOT NULL,charges INTEGER NOT NULL,CHECK(item_id IS NOT NULL OR (quantity=0 AND scope IN ('Bank','Shared inventory','Bags','Delivery box') AND binding=0 AND bound_to='' AND stat_id=-1 AND charges=-1)),PRIMARY KEY(account,scope,character,position),FOREIGN KEY(account,scope,character) REFERENCES native_inventory_scopes ON DELETE CASCADE) STRICT;
CREATE TABLE native_inventory_slot_stamps(account TEXT NOT NULL,scope TEXT NOT NULL,character TEXT NOT NULL,observed_us INTEGER NOT NULL CHECK(observed_us>0),PRIMARY KEY(account,scope,character),FOREIGN KEY(account,scope,character) REFERENCES native_inventory_scopes ON DELETE CASCADE) STRICT;
CREATE TABLE native_inventory_sockets(account TEXT NOT NULL,scope TEXT NOT NULL,character TEXT NOT NULL,position TEXT NOT NULL,kind INTEGER NOT NULL CHECK(kind IN (0,1)),ordinal INTEGER NOT NULL,item_id INTEGER NOT NULL,PRIMARY KEY(account,scope,character,position,kind,ordinal),FOREIGN KEY(account,scope,character,position) REFERENCES native_inventory_slots ON DELETE CASCADE) STRICT;
CREATE TABLE native_inventory_source_values(
    account TEXT NOT NULL,scope TEXT NOT NULL CHECK(scope IN ('Bank','Shared inventory','Bags','Materials')),
    character TEXT NOT NULL,position TEXT NOT NULL,
    key TEXT NOT NULL CHECK(length(key) BETWEEN 1 AND 1024),ordinal INTEGER NOT NULL CHECK(ordinal>=-1),
    kind TEXT NOT NULL CHECK(kind IN ('null','array','object','number','text','boolean')),
    number_value INTEGER,text_value TEXT,
    CHECK((kind IN ('null','array','object') AND number_value IS NULL AND text_value IS NULL)
      OR (kind='number' AND number_value IS NOT NULL AND text_value IS NULL)
      OR (kind='boolean' AND number_value IN (0,1) AND number_value IS NOT NULL AND text_value IS NULL)
      OR (kind='text' AND number_value IS NULL AND text_value IS NOT NULL)),
    PRIMARY KEY(account,scope,character,position,key,ordinal),
    FOREIGN KEY(account,scope,character,position) REFERENCES native_inventory_slots ON DELETE CASCADE
) STRICT;
CREATE TABLE native_delivery_coins(
    account TEXT PRIMARY KEY,scope TEXT NOT NULL DEFAULT 'Delivery box' CHECK(scope='Delivery box'),
    character TEXT NOT NULL DEFAULT '' CHECK(character=''),observed_us INTEGER NOT NULL CHECK(observed_us>0),
    value INTEGER CHECK(value>=0),
    FOREIGN KEY(account,scope,character) REFERENCES native_inventory_scopes ON DELETE CASCADE
) STRICT;
CREATE TABLE native_wallet(account TEXT NOT NULL,currency_id INTEGER NOT NULL,value INTEGER NOT NULL CHECK(value>=0),PRIMARY KEY(account,currency_id)) STRICT;
CREATE TABLE native_guild_access(account TEXT NOT NULL,guild_id TEXT NOT NULL,PRIMARY KEY(account,guild_id)) STRICT;
CREATE TABLE native_guild_metadata_snapshots(
    account TEXT NOT NULL,guild_id TEXT NOT NULL,field TEXT NOT NULL CHECK(field IN
      ('name','tag','motd','level','influence','aetherium','resonance','favor','member_count','member_capacity','emblem')),
    observed_us INTEGER NOT NULL CHECK(observed_us>0),
    PRIMARY KEY(account,guild_id,field),
    FOREIGN KEY(account,guild_id) REFERENCES native_guild_access ON DELETE CASCADE
) STRICT;
CREATE TABLE native_guild_metadata_values(
    account TEXT NOT NULL,guild_id TEXT NOT NULL,field TEXT NOT NULL,
    key TEXT NOT NULL,ordinal INTEGER NOT NULL CHECK(ordinal>=-1),kind TEXT NOT NULL,
    number_value INTEGER CHECK(number_value>=0),text_value TEXT,
    CHECK((kind IN ('null','object','array') AND number_value IS NULL AND text_value IS NULL)
      OR (kind='number' AND number_value IS NOT NULL AND text_value IS NULL)
      OR (kind='text' AND number_value IS NULL AND text_value IS NOT NULL)),
    PRIMARY KEY(account,guild_id,field,key,ordinal),
    FOREIGN KEY(account,guild_id,field) REFERENCES native_guild_metadata_snapshots ON DELETE CASCADE
) STRICT;
CREATE TABLE native_guilds(guild_id TEXT PRIMARY KEY,name TEXT NOT NULL,tag TEXT NOT NULL,status TEXT NOT NULL,attempted INTEGER NOT NULL,success INTEGER NOT NULL) STRICT;
CREATE TABLE native_guild_slots(guild_id TEXT NOT NULL REFERENCES native_guilds ON DELETE CASCADE,position TEXT NOT NULL,item_id INTEGER CHECK(item_id BETWEEN 1 AND 4294967295),quantity INTEGER NOT NULL CHECK(quantity>=0),CHECK(item_id IS NOT NULL OR quantity=0),PRIMARY KEY(guild_id,position)) STRICT;
CREATE TABLE native_guild_stash_stamps(guild_id TEXT PRIMARY KEY REFERENCES native_guilds ON DELETE CASCADE,observed_us INTEGER NOT NULL CHECK(observed_us>0)) STRICT;
CREATE TABLE native_guild_sections(guild_id TEXT NOT NULL REFERENCES native_guilds ON DELETE CASCADE,
    section TEXT NOT NULL,ordinal INTEGER NOT NULL CHECK(ordinal>=0),capacity INTEGER NOT NULL CHECK(capacity>=0),
    coins INTEGER NOT NULL CHECK(coins>=0),PRIMARY KEY(guild_id,section),UNIQUE(guild_id,ordinal)) STRICT;
CREATE TABLE verified_achievement_snapshots(
    account TEXT PRIMARY KEY CHECK(length(account)>0),
    fetched_at INTEGER NOT NULL CHECK(fetched_at>0),
    observed_us INTEGER CHECK(observed_us>0)
) STRICT;
CREATE TABLE verified_achievement_progress(
    account TEXT NOT NULL REFERENCES verified_achievement_snapshots(account) ON DELETE CASCADE,
    id INTEGER NOT NULL CHECK(id BETWEEN 1 AND 4294967295),
    current_count INTEGER NOT NULL, max_count INTEGER NOT NULL,
    done INTEGER NOT NULL CHECK(done IN (0,1)), repeated INTEGER NOT NULL,
    unlocked INTEGER NOT NULL CHECK(unlocked IN (0,1)),
    source_fields INTEGER CHECK(source_fields BETWEEN 0 AND 31),
    PRIMARY KEY(account,id)
) STRICT;
CREATE TABLE verified_achievement_bits(
    account TEXT NOT NULL, achievement_id INTEGER NOT NULL,
    bit INTEGER NOT NULL CHECK(bit BETWEEN 0 AND 4294967295),
    PRIMARY KEY(account,achievement_id,bit),
    FOREIGN KEY(account,achievement_id) REFERENCES verified_achievement_progress(account,id) ON DELETE CASCADE
) STRICT;
CREATE TABLE cache_character_identity_state(account TEXT PRIMARY KEY,revision INTEGER NOT NULL CHECK(revision>=0)) STRICT;
CREATE TABLE cache_character_bindings(account TEXT NOT NULL REFERENCES cache_character_identity_state(account) ON DELETE CASCADE,name TEXT NOT NULL,local_id INTEGER NOT NULL CHECK(local_id>0),created TEXT NOT NULL,profession TEXT NOT NULL,race TEXT NOT NULL,binding_revision INTEGER NOT NULL CHECK(binding_revision>=0),PRIMARY KEY(account,name),UNIQUE(account,local_id)) STRICT;
-- Independent response fields (not a raw response archive). A stamped
-- collection with zero members is distinct from an absent observation.
CREATE TABLE private_observation_snapshots(
    account TEXT NOT NULL CHECK(length(account)>0), character TEXT NOT NULL,
    field TEXT NOT NULL, observed_us INTEGER NOT NULL CHECK(observed_us>0),
    binding_id INTEGER NOT NULL CHECK(binding_id>=0), binding_revision INTEGER NOT NULL CHECK(binding_revision>=0),
    source TEXT NOT NULL,
    reset_epoch INTEGER,
    CHECK((source='account-dailycrafting' AND reset_epoch IS NOT NULL AND reset_epoch>0 AND reset_epoch%86400=0
        AND observed_us/1000000>=reset_epoch+60 AND observed_us/1000000-reset_epoch<86400)
        OR (source<>'account-dailycrafting' AND reset_epoch IS NULL)),
    CHECK((character='' AND binding_id=0 AND binding_revision=0 AND source='account' AND field IN
      ('name','created','age','world','last_modified','commander','fractal_level','daily_ap','monthly_ap','wvw_rank','wvw_team_id','build_storage_slots','access','guilds','guild_leader'))
      OR (character='' AND binding_id=0 AND binding_revision=0 AND source='account-collection' AND field IN
      ('mount_types','mount_skins','gliders','minis','outfits','dyes','titles','novelties','jadebots','skiffs','mailcarriers','emotes','home_nodes','home_cats','account_recipes','homestead_glyphs','skin_ownership'))
      OR (character='' AND binding_id=0 AND binding_revision=0 AND source='account-progression' AND field IN
      ('finishers','homestead_decorations','masteries','mastery_points','account_progression'))
      OR (character='' AND binding_id=0 AND binding_revision=0 AND source='account-dailycrafting' AND field='dailycrafting')
      OR (character<>'' AND binding_id>0 AND source IN ('character-core','character-summary','character-crafting','character-equipment','character-equipmenttabs','character-buildtabs') AND field IN
      ('guild','title','last_modified','gender','level','age','deaths','flags','backstory','recipes','training','wvw_abilities','build_tabs_unlocked','equipment_tabs_unlocked','active_build_tab','active_equipment_tab','pvp_amulet','pvp_rune','pvp_sigils','pvp_relic','crafting','equipment_physical','equipment_physical_summary','equipment_tabs','equipment_tabs_summary','build_tabs','build_tabs_summary','bags_discovery','pvp_summary'))),
    PRIMARY KEY(account,character,field)
) STRICT;
CREATE TABLE private_observation_values(
    account TEXT NOT NULL, character TEXT NOT NULL, field TEXT NOT NULL,
    ordinal INTEGER NOT NULL CHECK(ordinal>=0), value_type TEXT NOT NULL,
    number_value INTEGER CHECK(number_value>=0), text_value TEXT,
    rank_value INTEGER CHECK(rank_value>=0), done_value INTEGER CHECK(done_value IN (0,1)),
    CHECK((value_type='null' AND number_value IS NULL AND text_value IS NULL AND rank_value IS NULL AND done_value IS NULL)
      OR (value_type='number' AND number_value IS NOT NULL AND text_value IS NULL AND rank_value IS NULL AND done_value IS NULL)
      OR (value_type='boolean' AND number_value IN (0,1) AND number_value IS NOT NULL AND text_value IS NULL AND rank_value IS NULL AND done_value IS NULL)
      OR (value_type='text' AND number_value IS NULL AND text_value IS NOT NULL AND rank_value IS NULL AND done_value IS NULL)
      OR (value_type='rank' AND number_value IS NOT NULL AND text_value IS NULL AND rank_value IS NOT NULL AND done_value IS NULL)
      OR (value_type='training' AND number_value IS NOT NULL AND text_value IS NULL AND rank_value IS NOT NULL AND done_value IS NOT NULL)
      OR (value_type='crafting' AND number_value IS NULL AND text_value IS NOT NULL AND rank_value IS NOT NULL AND done_value IS NOT NULL)
      OR (character='' AND field='finishers' AND value_type='finisher' AND number_value IS NOT NULL AND number_value BETWEEN 1 AND 4294967295 AND text_value IS NULL AND done_value IS NOT NULL)
      OR (character='' AND field='homestead_decorations' AND value_type='placed_decoration' AND number_value IS NOT NULL AND number_value BETWEEN 1 AND 4294967295 AND text_value IS NULL AND rank_value IS NOT NULL AND done_value IS NULL)
      OR (character='' AND field='masteries' AND value_type='mastery_level' AND number_value IS NOT NULL AND number_value BETWEEN 1 AND 4294967295 AND text_value IS NULL AND done_value IS NULL)
      OR (character='' AND field='mastery_points' AND value_type='mastery_total' AND number_value IS NOT NULL AND text_value IS NOT NULL AND length(text_value) BETWEEN 1 AND 128 AND rank_value IS NOT NULL AND done_value IS NULL)
      OR (character='' AND field='mastery_points' AND value_type='mastery_unlocked' AND number_value IS NOT NULL AND number_value BETWEEN 1 AND 4294967295 AND text_value IS NULL AND rank_value IS NULL AND done_value IS NULL)
      OR (character='' AND field='account_progression' AND value_type='progression_value' AND number_value IS NOT NULL AND text_value IS NOT NULL AND length(text_value) BETWEEN 1 AND 128 AND rank_value IS NULL AND done_value IS NULL)),
    PRIMARY KEY(account,character,field,ordinal),
    FOREIGN KEY(account,character,field) REFERENCES private_observation_snapshots(account,character,field) ON DELETE CASCADE
) STRICT;
-- Exact structured character source rows, not additional stock or a UI mirror.
CREATE TABLE private_equipment_values(
    account TEXT NOT NULL, character TEXT NOT NULL, field TEXT NOT NULL CHECK(field IN ('equipment_physical','equipment_physical_summary','equipment_tabs','equipment_tabs_summary','build_tabs','build_tabs_summary','bags_discovery','pvp_summary')),
    tab INTEGER NOT NULL CHECK(tab>=0), row_ordinal INTEGER NOT NULL CHECK(row_ordinal>=-1),
    key TEXT NOT NULL CHECK(length(key) BETWEEN 1 AND 1024), ordinal INTEGER NOT NULL CHECK(ordinal>=-1),
    kind TEXT NOT NULL CHECK(kind IN ('null','array','object','number','text','boolean')),
    number_value INTEGER, text_value TEXT,
    CHECK((kind IN ('null','array','object') AND number_value IS NULL AND text_value IS NULL)
      OR (kind='number' AND number_value IS NOT NULL AND text_value IS NULL)
      OR (kind='boolean' AND number_value IN (0,1) AND number_value IS NOT NULL AND text_value IS NULL)
      OR (kind='text' AND number_value IS NULL AND text_value IS NOT NULL)),
    PRIMARY KEY(account,character,field,tab,row_ordinal,key,ordinal),
    FOREIGN KEY(account,character,field) REFERENCES private_observation_snapshots ON DELETE CASCADE
) STRICT;
CREATE TABLE activity_cache_generation(id INTEGER PRIMARY KEY CHECK(id=1),generation TEXT NOT NULL CHECK(length(generation)=32)) STRICT;
CREATE TABLE activity_scopes(
    account TEXT NOT NULL CHECK(length(account)>0),character TEXT NOT NULL,
    binding_id INTEGER NOT NULL CHECK(binding_id>=0),binding_revision INTEGER NOT NULL CHECK(binding_revision>=0),
    created TEXT NOT NULL,profession TEXT NOT NULL,race TEXT NOT NULL,scope TEXT NOT NULL CHECK(length(scope)>0),
    success INTEGER NOT NULL CHECK(success>=0),attempt INTEGER NOT NULL CHECK(attempt>=0),
    covered INTEGER NOT NULL CHECK(covered>=0),spec_covered INTEGER NOT NULL CHECK(spec_covered>=0),
    CHECK((character='' AND binding_id=0) OR (character<>'' AND binding_id>0)),
    PRIMARY KEY(account,character,scope)
) STRICT;
CREATE INDEX native_inventory_item_lookup ON native_inventory_slots(item_id,account);
)SQL");
}

Database::ConnectionOwner<AccountCacheConnection>& AccountCacheOwner(){
    return AlterEgo::Runtime::Get<&AccountCacheOwner>();
}
}
