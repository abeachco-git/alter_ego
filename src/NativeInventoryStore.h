#pragma once
#include "ItemMetadataCache.h"
#include "NativeInventoryCore.h"
#include "PrivateObservations.h"
#include "PublicCurrencyStore.h"
#include "AdditionalCatalogStore.h"
#include "UntrustedInput.h"
#include <map>
#include <tuple>
#include <optional>
namespace AlterEgo::NativeInventory {
struct ScopeState {std::string account,scope,character,status;int64_t attempted=0,success=0;};
struct Row {Slot slot;std::string name,rarity,type,chat;int64_t captured=0;std::optional<int64_t> materialCategory;};
struct BagRow {std::string account,character;BagContainer container;int64_t captured=0;};
struct ItemPresentation {std::string icon,description;Json details=Json::object();bool complete=false;};
struct WalletRow {std::string account,name,description;uint32_t id=0;int64_t value=0;int order=0;std::string icon;bool iconKnown=false;};
struct GuildRow {std::string id,name,tag,status;int64_t attempted=0,success=0,coins=0;std::vector<Row> rows,nonStock;std::vector<GuildSection> sections;};
struct MaterialCategoryPresentation {std::string name;std::optional<int64_t> order;std::map<uint32_t,size_t> itemOrder;};
struct Projection {
    std::vector<WalletRow> wallet;
    std::map<std::string,GuildRow> guilds;
    std::map<std::string,std::set<std::string>> guildAccess;
    std::map<uint32_t,ItemFlags> flags;
    std::vector<Row> rows;
    // Reported null slots (id == 0) and zero-count item observations. Never stock,
    // never indexed for ownership, and never a reason for public metadata demand.
    std::vector<Row> nonStock;
    std::vector<BagRow> bags;
    std::map<uint32_t,ItemPresentation> metadata;
    std::map<int64_t,MaterialCategoryPresentation> materialCategories;
    std::vector<ScopeState> states;
    std::map<std::string,std::set<std::string>> rosters;
    std::map<std::string,int64_t> rosterStamps;
    std::string metadataError; // private rows are still usable if public metadata cannot be read
    uint64_t publicGeneration=0; // exact in-process public invalidation token
    bool publicReadFailed=false,privateReadFailed=false;
    bool NeedsLocalProjection(uint64_t generation)const{
        return publicReadFailed||privateReadFailed||publicGeneration!=generation;
    }
};
// Guild leadership is account-qualified. A retained but failed membership
// observation cannot authorize access. Permission/credential qualification is
// supplied by the registry owner, never inferred from cached guild stock.
inline std::set<std::string> VerifiedGuildIds(const Projection& p,const std::set<std::string>& permittedAccounts){
    std::set<std::string> result;
    for(const auto& state:p.states){
        if(state.scope!="Guild access"||!state.character.empty()||state.status!="Ready"||
           state.success<=0||!permittedAccounts.count(state.account))continue;
        const auto it=p.guildAccess.find(state.account);
        if(it!=p.guildAccess.end())result.insert(it->second.begin(),it->second.end());
    }
    return result;
}
// Unknown ownership differs from a verified empty roster.
inline std::optional<std::set<std::string>> ReadRoster(Database::Connection& db,const std::string& account){
    auto known=db.Prepare("SELECT 1 FROM native_roster_state WHERE account=?");
    known.Bind(1,account);if(!known.Step())return std::nullopt;
    std::set<std::string> names;
    auto q=db.Prepare("SELECT character FROM native_rosters WHERE account=?");
    q.Bind(1,account);while(q.Step())names.insert(q.Text(0));
    return names;
}
// Names and source stamp are checked together inside one private read.
inline std::optional<std::set<std::string>> ReadRoster(const std::string& root,const std::string& account,
        const std::optional<int64_t>& requiredStamp=std::nullopt){
    std::lock_guard<std::mutex> lock(Cache::AccountCacheMutex());
    auto path=Storage::Paths(root).AccountCache();
    if(!std::filesystem::exists(path))return std::nullopt;
    return Cache::WithAccountCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db)->std::optional<std::set<std::string>>{
        Database::Transaction tx(db,Database::Transaction::Mode::Read);
        if(requiredStamp){
            auto q=db.Prepare("SELECT fetched_at FROM native_roster_state WHERE account=?");
            q.Bind(1,account);if(!q.Step()||q.Integer(0)!=*requiredStamp)return std::nullopt;
        }
        auto names=ReadRoster(db,account);tx.Commit();return names;
    });
}
inline bool Record(const std::string& root,const ScopeState& state,const std::vector<Slot>* rows=nullptr,const std::vector<BagContainer>* bags=nullptr,
                   const CharacterIdentity::Address* equipmentAddress=nullptr,int64_t equipmentStamp=0,
                   const Cache::PrivateObservations::EquipmentValues* equipmentEvidence=nullptr,const DeliveryCoins* deliveryCoins=nullptr,int64_t slotStamp=0){
    std::lock_guard<std::mutex> lock(Cache::AccountCacheMutex());
    const auto path=Storage::Paths(root).AccountCache();std::filesystem::create_directories(path.parent_path());
    return Cache::WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->bool{
        Database::Transaction tx(db);
        if((state.scope=="Bags"||state.scope=="Equipment")&&!state.character.empty()){
            auto names=ReadRoster(db,state.account);
            if(names&&!names->count(state.character))return false;
        }
        auto old=db.Prepare("SELECT attempted FROM native_inventory_scopes WHERE account=? AND scope=? AND character=?");
        old.Bind(1,state.account);old.Bind(2,state.scope);old.Bind(3,state.character);
        if(old.Step()&&old.Integer(0)>state.attempted)return false;
        if(rows&&slotStamp>0){
            auto prior=db.Prepare("SELECT observed_us FROM native_inventory_slot_stamps WHERE account=? AND scope=? AND character=?");
            prior.Bind(1,state.account);prior.Bind(2,state.scope);prior.Bind(3,state.character);
            if(prior.Step()&&prior.Integer(0)>=slotStamp)return false;
        }
        auto mark=db.Prepare("INSERT INTO native_inventory_scopes VALUES(?,?,?,?,?,?) ON CONFLICT(account,scope,character) DO UPDATE SET attempted=excluded.attempted,status=excluded.status,success=CASE WHEN excluded.status='Ready' THEN excluded.success ELSE native_inventory_scopes.success END");
        mark.Bind(1,state.account);mark.Bind(2,state.scope);mark.Bind(3,state.character);mark.Bind(4,state.status);
        mark.Bind(5,state.attempted);mark.Bind(6,state.success);mark.Execute();
        if(bags&&(!rows||state.scope!="Bags"))throw std::runtime_error("Bag scope mismatch");
        if(rows){
            if(state.status!="Ready")throw std::runtime_error("Cannot publish incomplete inventory");
            if(slotStamp>0){
                auto stamp=db.Prepare("INSERT INTO native_inventory_slot_stamps VALUES(?,?,?,?) ON CONFLICT(account,scope,character) DO UPDATE SET observed_us=excluded.observed_us");
                stamp.Bind(1,state.account);stamp.Bind(2,state.scope);stamp.Bind(3,state.character);stamp.Bind(4,slotStamp);stamp.Execute();
            }
            if(state.scope=="Bags"){
                if(!bags)throw std::runtime_error("Missing bag container snapshot");
                auto delBags=db.Prepare("DELETE FROM native_character_bags WHERE account=? AND character=?");
                delBags.Bind(1,state.account);delBags.Bind(2,state.character);delBags.Execute();
                auto putBag=db.Prepare("INSERT INTO native_character_bags(account,character,position,item_id,capacity) VALUES(?,?,?,?,?)");
                for(size_t i=0;i<bags->size();++i){
                    const auto& bag=(*bags)[i];if(bag.position!=i)throw std::runtime_error("Invalid bag position");
                    putBag.Bind(1,state.account);putBag.Bind(2,state.character);putBag.Bind(3,bag.position);
                    if(bag.item)putBag.Bind(4,*bag.item);else putBag.BindNull(4);
                    if(bag.capacity)putBag.Bind(5,*bag.capacity);else putBag.BindNull(5);
                    putBag.Execute();putBag.Reset();
                }
            }
            auto del=db.Prepare("DELETE FROM native_inventory_slots WHERE account=? AND scope=? AND character=?");
            del.Bind(1,state.account);del.Bind(2,state.scope);del.Bind(3,state.character);del.Execute();
            auto put=db.Prepare("INSERT INTO native_inventory_slots VALUES(?,?,?,?,?,?,?,?,?,?)");
            auto socket=db.Prepare("INSERT INTO native_inventory_sockets VALUES(?,?,?,?,?,?,?)");
            auto details=db.Prepare("INSERT INTO native_inventory_source_values VALUES(?,?,?,?,?,?,?,?,?)");
            for(const auto& s:*rows){
                if(EquippedBagObservation(s)||s.account!=state.account||s.scope!=state.scope||s.character!=state.character)
                    throw std::runtime_error("Inventory scope mismatch");
                put.Bind(1,s.account);put.Bind(2,s.scope);put.Bind(3,s.character);put.Bind(4,s.position);
                if(s.id)put.Bind(5,s.id);
                else{
                    if(!PositionalSource(s.scope)||InstalledObservation(s)||s.count||!s.upgrades.empty()||!s.infusions.empty()||!s.sourceDetails.empty())
                        throw std::runtime_error("Invalid null slot evidence");
                    put.BindNull(5);
                }
                put.Bind(6,s.count);put.Bind(7,static_cast<int>(s.binding));put.Bind(8,s.boundTo);
                put.Bind(9,s.stat);put.Bind(10,s.charges);put.Execute();put.Reset();
                for(const auto& v:s.sourceDetails){
                    if(InstalledObservation(s)||v.tab!=0||v.row!=0)throw std::runtime_error("Invalid storage source evidence");
                    details.Bind(1,s.account);details.Bind(2,s.scope);details.Bind(3,s.character);details.Bind(4,s.position);
                    details.Bind(5,v.key);details.Bind(6,v.ordinal);details.Bind(7,v.kind);
                    Cache::PrivateObservations::BindOptional(details,8,v.number);
                    Cache::PrivateObservations::BindOptional(details,9,v.text);
                    details.Execute();details.Reset();
                }
                for(int kind=0;kind<2;++kind){
                    const auto& values=kind?s.infusions:s.upgrades;
                    for(size_t i=0;i<values.size();++i){
                        socket.Bind(1,s.account);socket.Bind(2,s.scope);socket.Bind(3,s.character);socket.Bind(4,s.position);
                        socket.Bind(5,kind);socket.Bind(6,static_cast<int64_t>(i));socket.Bind(7,values[i]);socket.Execute();socket.Reset();
                    }
                }
            }
        }
        if(deliveryCoins){
            if(!rows||state.scope!="Delivery box"||!state.character.empty()||deliveryCoins->observedUs<=0)
                throw std::runtime_error("Delivery coin scope mismatch");
            auto q=db.Prepare("INSERT INTO native_delivery_coins(account,observed_us,value) VALUES(?,?,?) ON CONFLICT(account) DO UPDATE SET observed_us=excluded.observed_us,value=excluded.value WHERE excluded.observed_us>native_delivery_coins.observed_us");
            q.Bind(1,state.account);q.Bind(2,deliveryCoins->observedUs);
            Cache::PrivateObservations::BindOptional(q,3,deliveryCoins->value);q.Execute();
        }
        if(equipmentEvidence){
            if(!rows||state.scope!="Equipment"||!equipmentAddress||equipmentAddress->account!=state.account||
               equipmentAddress->name!=state.character||equipmentStamp<=0)throw std::runtime_error("Equipment evidence scope mismatch");
            if(!Cache::PrivateObservations::StoreEquipment(db,*equipmentAddress,false,equipmentStamp,*equipmentEvidence))return false;
        }
        tx.Commit();return true;
    });
}
inline bool StoreRosterInTransaction(Database::Connection& db,const std::string& account,const std::set<std::string>& names,int64_t stamp,int64_t attempted){
    if(!attempted)attempted=stamp;
    auto old=db.Prepare("SELECT fetched_at FROM native_roster_state WHERE account=?");
    old.Bind(1,account);if(old.Step()&&old.Integer(0)>stamp)return false;
    auto prior=db.Prepare("SELECT attempted FROM native_inventory_scopes WHERE account=? AND scope='Roster' AND character=''");
    prior.Bind(1,account);if(prior.Step()&&prior.Integer(0)>attempted)return false;
    auto mark=db.Prepare("INSERT INTO native_roster_state VALUES(?,?) ON CONFLICT(account) DO UPDATE SET fetched_at=excluded.fetched_at");
    mark.Bind(1,account);mark.Bind(2,stamp);mark.Execute();
    auto del=db.Prepare("DELETE FROM native_rosters WHERE account=?");del.Bind(1,account);del.Execute();
    auto put=db.Prepare("INSERT INTO native_rosters VALUES(?,?)");
    for(const auto& name:names){put.Bind(1,account);put.Bind(2,name);put.Execute();put.Reset();}
    // Remove only scopes of characters confirmed absent from this successful roster.
    auto prune=db.Prepare("DELETE FROM native_inventory_scopes WHERE account=? AND scope IN ('Bags','Equipment') AND character<>'' AND character NOT IN (SELECT character FROM native_rosters WHERE account=?)");
    prune.Bind(1,account);prune.Bind(2,account);prune.Execute();
    // The verified set, pruning and freshness are one commit.
    auto status=db.Prepare("INSERT INTO native_inventory_scopes VALUES(?,'Roster','','Ready',?,?) ON CONFLICT(account,scope,character) DO UPDATE SET status='Ready',attempted=excluded.attempted,success=excluded.success");
    status.Bind(1,account);status.Bind(2,attempted);status.Bind(3,stamp);status.Execute();
    return true;
}
inline bool StoreRoster(const std::string& root,const std::string& account,const std::set<std::string>& names,int64_t stamp,int64_t attempted=0){
    std::lock_guard<std::mutex> lock(Cache::AccountCacheMutex());
    const auto path=Storage::Paths(root).AccountCache();std::filesystem::create_directories(path.parent_path());
    return Cache::WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->bool{
        Database::Transaction tx(db);
        if(!StoreRosterInTransaction(db,account,names,stamp,attempted))return false;
        tx.Commit();return true;
    });
}
// Native enrichment uses the same item-detail transaction and watermark as
// direct item lookup and Commerce; caller holds ItemPublicationMutex through adoption.
inline Json StoreNames(const std::string& root,const Json& rows,int64_t stamp=Cache::ReferenceSnapshotTime()){
    if(!rows.is_array()||rows.empty())throw std::runtime_error("Invalid item metadata");
    for(const auto& row:rows)(void)row.at("name").get<std::string>();
    auto accepted=Json::array();
    if(!Cache::WriteItemObservations(root,rows,stamp,accepted))throw std::runtime_error("Item metadata persistence failed");
    return accepted;
}
inline void RecordWallet(const std::string& root,const ScopeState& state,const std::vector<CurrencyBalance>* rows=nullptr){
    if(state.scope!="Wallet")throw std::runtime_error("Wrong wallet scope");
    std::lock_guard<std::mutex> lock(Cache::AccountCacheMutex());auto path=Storage::Paths(root).AccountCache();std::filesystem::create_directories(path.parent_path());
    Cache::WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->void{
        Database::Transaction tx(db);
        auto old=db.Prepare("SELECT attempted FROM native_inventory_scopes WHERE account=? AND scope='Wallet' AND character=''");
        old.Bind(1,state.account);if(old.Step()&&old.Integer(0)>state.attempted)return;
        auto mark=db.Prepare("INSERT INTO native_inventory_scopes VALUES(?,'Wallet','',?,?,?) ON CONFLICT(account,scope,character) DO UPDATE SET attempted=excluded.attempted,status=excluded.status,success=CASE WHEN excluded.status='Ready' THEN excluded.success ELSE native_inventory_scopes.success END");
        mark.Bind(1,state.account);mark.Bind(2,state.status);mark.Bind(3,state.attempted);mark.Bind(4,state.success);mark.Execute();
        if(rows){
            if(state.status!="Ready")throw std::runtime_error("Incomplete wallet");
            auto del=db.Prepare("DELETE FROM native_wallet WHERE account=?");del.Bind(1,state.account);del.Execute();
            auto put=db.Prepare("INSERT INTO native_wallet VALUES(?,?,?)");
            for(auto& r:*rows){put.Bind(1,state.account);put.Bind(2,r.id);put.Bind(3,r.value);put.Execute();put.Reset();}
        }tx.Commit();
    });
}
// Known-empty names and icons are verified metadata, not missing definitions.
inline bool MissingCurrencyDefinitions(const std::string& root,const std::set<uint32_t>& ids){
    std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
    const auto path=Storage::Paths(root).PublicCache();
    if(!std::filesystem::exists(path))return !ids.empty();
    return Cache::WithPublicCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db)->bool{
    
        auto q=db.Prepare("SELECT icon_known FROM native_currencies WHERE id=?");
        for(auto id:ids){q.Bind(1,id);if(!q.Step()||!q.Integer(0))return true;q.Reset();}
        return false;
    });
}
inline void StoreCurrencies(const std::string& root,const Json& j,int64_t stamp=Cache::ReferenceSnapshotTime()){
    std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
    const auto path=Storage::Paths(root).PublicCache();std::filesystem::create_directories(path.parent_path());
    Cache::WithPublicCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->void{
        Database::Transaction tx(db);StoreCurrencyRows(db,j,stamp);tx.Commit();
    });
}
inline void StoreGuildAccess(const std::string& root,const std::string& account,const std::set<std::string>& ids,int64_t stamp){
    std::lock_guard<std::mutex> lock(Cache::AccountCacheMutex());auto path=Storage::Paths(root).AccountCache();std::filesystem::create_directories(path.parent_path());
    Cache::WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->void{
        Database::Transaction tx(db);
        auto old=db.Prepare("SELECT attempted FROM native_inventory_scopes WHERE account=? AND scope='Guild access' AND character=''");
        old.Bind(1,account);if(old.Step()&&old.Integer(0)>stamp)return;
        // Preserve metadata for retained memberships; only revoked access
        // cascades its account-qualified observations.
        std::vector<std::string> removed;
        auto existing=db.Prepare("SELECT guild_id FROM native_guild_access WHERE account=?");existing.Bind(1,account);
        while(existing.Step()){auto id=existing.Text(0);if(!ids.count(id))removed.push_back(std::move(id));}
        auto del=db.Prepare("DELETE FROM native_guild_access WHERE account=? AND guild_id=?");
        for(const auto& id:removed){del.Bind(1,account);del.Bind(2,id);del.Execute();del.Reset();}
        auto put=db.Prepare("INSERT OR IGNORE INTO native_guild_access VALUES(?,?)");for(auto& id:ids){put.Bind(1,account);put.Bind(2,id);put.Execute();put.Reset();}
        auto mark=db.Prepare("INSERT INTO native_inventory_scopes VALUES(?,'Guild access','','Ready',?,?) ON CONFLICT(account,scope,character) DO UPDATE SET status='Ready',attempted=excluded.attempted,success=excluded.success");
        mark.Bind(1,account);mark.Bind(2,stamp);mark.Bind(3,stamp);mark.Execute();tx.Commit();
    });
}
inline void RecordGuild(const std::string& root,const GuildRow& g,const GuildStock* stock=nullptr,int64_t slotStamp=0){
    std::lock_guard<std::mutex> lock(Cache::AccountCacheMutex());auto path=Storage::Paths(root).AccountCache();std::filesystem::create_directories(path.parent_path());
    Cache::WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->void{
        Database::Transaction tx(db);
        auto old=db.Prepare("SELECT attempted FROM native_guilds WHERE guild_id=?");old.Bind(1,g.id);if(old.Step()&&old.Integer(0)>g.attempted)return;
        if(stock&&slotStamp>0){
            auto prior=db.Prepare("SELECT observed_us FROM native_guild_stash_stamps WHERE guild_id=?");
            prior.Bind(1,g.id);if(prior.Step()&&prior.Integer(0)>=slotStamp)return;
        }
        auto mark=db.Prepare("INSERT INTO native_guilds VALUES(?,?,?,?,?,?) ON CONFLICT(guild_id) DO UPDATE SET name=CASE WHEN excluded.name<>'' THEN excluded.name ELSE native_guilds.name END,tag=CASE WHEN excluded.tag<>'' THEN excluded.tag ELSE native_guilds.tag END,status=excluded.status,attempted=excluded.attempted,success=CASE WHEN excluded.status='Ready' THEN excluded.success ELSE native_guilds.success END");
        mark.Bind(1,g.id);mark.Bind(2,g.name);mark.Bind(3,g.tag);mark.Bind(4,g.status);mark.Bind(5,g.attempted);mark.Bind(6,g.success);mark.Execute();
        if(stock){
            if(g.status!="Ready")throw std::runtime_error("Incomplete guild stock");
            if(slotStamp>0){
                auto stamp=db.Prepare("INSERT INTO native_guild_stash_stamps VALUES(?,?) ON CONFLICT(guild_id) DO UPDATE SET observed_us=excluded.observed_us");
                stamp.Bind(1,g.id);stamp.Bind(2,slotStamp);stamp.Execute();
            }
            auto del=db.Prepare("DELETE FROM native_guild_slots WHERE guild_id=?");del.Bind(1,g.id);del.Execute();
            auto d2=db.Prepare("DELETE FROM native_guild_sections WHERE guild_id=?");d2.Bind(1,g.id);d2.Execute();
            auto put=db.Prepare("INSERT INTO native_guild_slots VALUES(?,?,?,?)");
            for(auto& s:stock->slots){
                if(s.account!=g.id||s.scope!="Guild bank"||!s.character.empty()||InstalledObservation(s)||(!s.id&&s.count))
                    throw std::runtime_error("Guild mismatch");
                put.Bind(1,g.id);put.Bind(2,s.position);
                if(s.id)put.Bind(3,s.id);else put.BindNull(3);
                put.Bind(4,s.count);put.Execute();put.Reset();
            }
            auto sections=db.Prepare("INSERT INTO native_guild_sections(guild_id,section,ordinal,capacity,coins) VALUES(?,?,?,?,?)");
            int64_t ordinal=0;
            for(const auto& section:stock->sections){
                sections.Bind(1,g.id);sections.Bind(2,section.id);sections.Bind(3,ordinal++);
                sections.Bind(4,section.capacity);sections.Bind(5,section.coins);sections.Execute();sections.Reset();
            }
        }tx.Commit();
    });
}
// The private transaction never consults catalog tables.
inline Projection ReadPrivateProjection(Database::Connection& db){
    Projection out;
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    auto q=db.Prepare("SELECT account,scope,character,status,attempted,success FROM native_inventory_scopes ORDER BY account,scope,character");
    while(q.Step())out.states.push_back({q.Text(0),q.Text(1),q.Text(2),q.Text(3),q.Integer(4),q.Integer(5)});
    auto r=db.Prepare("SELECT s.account,s.scope,s.character,s.position,s.item_id,s.quantity,s.binding,s.bound_to,s.stat_id,s.charges,m.success,(SELECT v.number_value FROM native_inventory_source_values v WHERE v.account=s.account AND v.scope=s.scope AND v.character=s.character AND v.position=s.position AND v.key='category' AND v.kind='number' AND s.scope='Materials') FROM native_inventory_slots s JOIN native_inventory_scopes m USING(account,scope,character) ORDER BY s.item_id,s.account,s.scope,s.character,s.position");
    while(r.Step()){
        Row row;auto& s=row.slot;s.account=r.Text(0);s.scope=r.Text(1);s.character=r.Text(2);s.position=r.Text(3);
        s.id=static_cast<uint32_t>(r.Integer(4));s.count=r.Integer(5);s.binding=static_cast<Binding>(r.Integer(6));
        s.boundTo=r.Text(7);s.stat=r.Integer(8);s.charges=r.Integer(9);
        row.captured=r.Integer(10);
        if(!r.IsNull(11))row.materialCategory=r.Integer(11);
        (s.count>0?out.rows:out.nonStock).push_back(std::move(row));
    }
    auto sockets=db.Prepare("SELECT x.account,x.scope,x.character,x.position,x.kind,x.item_id FROM native_inventory_sockets x JOIN native_inventory_slots s USING(account,scope,character,position) WHERE s.quantity>0 ORDER BY x.account,x.scope,x.character,x.position,x.kind,x.ordinal");
    std::map<std::tuple<std::string,std::string,std::string,std::string>,size_t> slotIndex;
    for(size_t i=0;i<out.rows.size();++i){const auto& s=out.rows[i].slot;slotIndex.emplace(std::make_tuple(s.account,s.scope,s.character,s.position),i);}
    while(sockets.Step()){
        auto it=slotIndex.find(std::make_tuple(sockets.Text(0),sockets.Text(1),sockets.Text(2),sockets.Text(3)));
        if(it==slotIndex.end())throw std::runtime_error("Orphan inventory socket");
        auto& s=out.rows[it->second].slot;
        (sockets.Integer(4)?s.infusions:s.upgrades).push_back(static_cast<uint32_t>(sockets.Integer(5)));
    }
    auto bags=db.Prepare("SELECT b.account,b.character,b.position,b.item_id,b.capacity,m.success FROM native_character_bags b JOIN native_inventory_scopes m USING(account,scope,character) ORDER BY b.account,b.character,b.position");
    while(bags.Step()){
        BagRow row;row.account=bags.Text(0);row.character=bags.Text(1);
        row.container.position=static_cast<uint32_t>(bags.Integer(2));
        if(!bags.IsNull(3))row.container.item=static_cast<uint32_t>(bags.Integer(3));
        if(!bags.IsNull(4))row.container.capacity=static_cast<uint32_t>(bags.Integer(4));
        row.captured=bags.Integer(5);
        if(row.container.item){
            Row equipped;equipped.slot=EquippedBagSlot(row.account,row.character,row.container);equipped.captured=row.captured;
            out.rows.push_back(std::move(equipped));
        }
        out.bags.push_back(std::move(row));
    }
    auto rosterState=db.Prepare("SELECT account,fetched_at FROM native_roster_state");
    while(rosterState.Step()){
        const auto account=rosterState.Text(0);out.rosters[account];out.rosterStamps[account]=rosterState.Integer(1);
    }
    auto roster=db.Prepare("SELECT account,character FROM native_rosters");
    while(roster.Step())out.rosters[roster.Text(0)].insert(roster.Text(1));
    auto wallet=db.Prepare("SELECT account,currency_id,value FROM native_wallet ORDER BY currency_id,account");
    while(wallet.Step())out.wallet.push_back({wallet.Text(0),"","",static_cast<uint32_t>(wallet.Integer(1)),wallet.Integer(2),0,"",false});
    auto access=db.Prepare("SELECT account,guild_id FROM native_guild_access");while(access.Step())out.guildAccess[access.Text(0)].insert(access.Text(1));
    auto guilds=db.Prepare("SELECT guild_id,name,tag,status,attempted,success FROM native_guilds");while(guilds.Step()){GuildRow g;g.id=guilds.Text(0);g.name=guilds.Text(1);g.tag=guilds.Text(2);g.status=guilds.Text(3);g.attempted=guilds.Integer(4);g.success=guilds.Integer(5);out.guilds.emplace(g.id,std::move(g));}
    auto guildItems=db.Prepare("SELECT g.guild_id,g.position,g.item_id,g.quantity FROM native_guild_slots g");
    while(guildItems.Step()){
        auto& g=out.guilds.at(guildItems.Text(0));Row row;row.slot.account=g.id;row.slot.scope="Guild bank";
        row.slot.position=guildItems.Text(1);row.slot.id=static_cast<uint32_t>(guildItems.Integer(2));
        row.slot.count=guildItems.Integer(3);row.captured=g.success;
        (row.slot.count>0?g.rows:g.nonStock).push_back(std::move(row));
    }
    auto sections=db.Prepare("SELECT guild_id,section,capacity,coins FROM native_guild_sections ORDER BY guild_id,ordinal");
    while(sections.Step()){
        auto& g=out.guilds.at(sections.Text(0));
        g.sections.push_back({sections.Text(1),sections.Integer(2),sections.Integer(3)});
        g.coins+=sections.Integer(3);
    }
    tx.Commit();return out;
}
struct PublicItemProjection {std::string name,rarity,type,chat;ItemPresentation presentation;};
struct PublicCurrencyProjection {std::string name,description,icon;int order=0;bool iconKnown=false;};
struct PublicProjection {
    std::map<uint32_t,PublicItemProjection> items;
    std::map<uint32_t,PublicCurrencyProjection> currencies;
    std::map<uint32_t,ItemFlags> flags;
    bool invalidDetails=false;
    std::map<int64_t,MaterialCategoryPresentation> materialCategories;
};
// Capture exact IDs from all locations including installed sockets and guild
// rows. Prepared point lookups keep SQL length bounded and avoid a full catalog
// scan. No private connection/transaction is held while reading definitions.
inline PublicProjection ReadPublicProjection(Database::Connection& db,const Projection& privateRows){
    std::set<uint32_t> ids,currencies;
    auto collect=[&](const Row& r){
        if(r.slot.id)ids.insert(r.slot.id);
        ids.insert(r.slot.upgrades.begin(),r.slot.upgrades.end());
        ids.insert(r.slot.infusions.begin(),r.slot.infusions.end());
    };
    for(const auto& r:privateRows.rows)collect(r);
    // Local-only metadata lookup for reported zero-count items. They never
    // participate in the separate network item-ID demand or ownership index.
    for(const auto& r:privateRows.nonStock)if(r.slot.id)ids.insert(r.slot.id);
    for(const auto& [id,g]:privateRows.guilds){
        for(const auto& r:g.rows)collect(r);
        for(const auto& r:g.nonStock)if(r.slot.id)ids.insert(r.slot.id);
    }
    for(const auto& w:privateRows.wallet)currencies.insert(w.id);
    PublicProjection out;
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    auto item=db.Prepare("SELECT name,rarity,type,chat_link,icon,description,details,complete FROM reference_items WHERE id=?");
    auto flags=db.Prepare("SELECT account_bound,soulbound,bind_on_use FROM native_item_flags WHERE item_id=?");
    for(auto id:ids){
        item.Bind(1,id);
        if(item.Step()){
            PublicItemProjection p{item.Text(0),item.Text(1),item.Text(2),item.Text(3),{}};
            p.presentation.icon=item.Text(4);p.presentation.description=item.Text(5);
            p.presentation.complete=item.Integer(7)!=0;
            if(!item.IsNull(6)){
                try{
                    auto details=Untrusted::Parse(item.Text(6),Untrusted::PublicApi);
                    if(!details.is_object())throw std::runtime_error("Invalid item details");
                    p.presentation.details=std::move(details);
                }catch(...){p.presentation.complete=false;out.invalidDetails=true;}
            }
            out.items.emplace(id,std::move(p));
        }item.Reset();
        flags.Bind(1,id);if(flags.Step())out.flags[id]={true,flags.Integer(0)!=0,flags.Integer(1)!=0,flags.Integer(2)!=0};flags.Reset();
    }
    auto currency=db.Prepare("SELECT name,description,sort_order,icon,icon_known FROM native_currencies WHERE id=?");
    for(auto id:currencies){
        currency.Bind(1,id);
        if(currency.Step())out.currencies.emplace(id,PublicCurrencyProjection{currency.Text(0),currency.Text(1),currency.Text(3),
            static_cast<int>(currency.Integer(2)),currency.Integer(4)!=0});
        currency.Reset();
    }
    const auto hasMaterial=[](const Row& r){return r.slot.scope=="Materials"&&r.materialCategory.has_value();};
    if(std::any_of(privateRows.rows.begin(),privateRows.rows.end(),hasMaterial)||
       std::any_of(privateRows.nonStock.begin(),privateRows.nonStock.end(),hasMaterial)){
        try{
            const auto catalog=AdditionalCatalog::Read(db,"materials");
            for(const auto& def:catalog.definitions){
                const auto row=AdditionalCatalog::Decode("materials",def);
                MaterialCategoryPresentation category;
                if(row.contains("name")&&row.at("name").is_string())category.name=row.at("name").get<std::string>();
                if(row.contains("order")&&row.at("order").is_number_integer())category.order=row.at("order").get<int64_t>();
                if(row.contains("items")&&row.at("items").is_array()){
                    size_t index=0;
                    for(const auto& id:row.at("items")){if(id.is_number_integer()&&id.get<int64_t>()>0)category.itemOrder.emplace(id.get<uint32_t>(),index);++index;}
                }
                out.materialCategories.emplace(row.at("id").get<int64_t>(),std::move(category));
            }
        }catch(...){out.materialCategories.clear();out.invalidDetails=true;}
    }
    tx.Commit();return out;
}
// Pure qualified-ID join. Missing definitions do not alter authenticated
// amounts, binding evidence, location or freshness.
inline void EnrichProjection(Projection& out,PublicProjection definitions){
    if(definitions.invalidDetails)out.metadataError="Some cached item details are invalid";
    auto apply=[&](Row& r){
        auto i=definitions.items.find(r.slot.id);
        if(i==definitions.items.end())return;
        r.name=i->second.name;r.rarity=i->second.rarity;r.type=i->second.type;r.chat=i->second.chat;
    };
    for(auto& r:out.rows)apply(r);
    for(auto& r:out.nonStock)apply(r);
    for(auto& [id,g]:out.guilds){for(auto& r:g.rows)apply(r);for(auto& r:g.nonStock)apply(r);}
    out.materialCategories=std::move(definitions.materialCategories);
    for(auto& [id,p]:definitions.items)out.metadata.emplace(id,std::move(p.presentation));
    out.flags=std::move(definitions.flags);
    for(auto& w:out.wallet){
        const auto i=definitions.currencies.find(w.id);if(i==definitions.currencies.end())continue;
        w.name=i->second.name;w.description=i->second.description;w.order=i->second.order;
        w.icon=i->second.icon;w.iconKnown=i->second.iconKnown;
    }
    std::sort(out.wallet.begin(),out.wallet.end(),[&](const WalletRow& a,const WalletRow& b){
        // Match SQLite's previous NULL-first sort, with a deterministic
        // account tie-break for the same currency across accounts.
        const bool ak=definitions.currencies.count(a.id)!=0,bk=definitions.currencies.count(b.id)!=0;
        return std::tie(ak,a.order,a.id,a.account)<std::tie(bk,b.order,b.id,b.account);
    });
    // Account-wide legendary unlock quantities are authoritative. A socket
    // reference to a known legendary ID must not increase ownership totals.
    std::set<std::pair<std::string,uint32_t>> unlocks;
    for(const auto& row:out.rows)if(row.slot.scope=="Legendary Armory")
        unlocks.emplace(row.slot.account,row.slot.id);
    out.rows.erase(std::remove_if(out.rows.begin(),out.rows.end(),[&](const Row& row){
        return InstalledObservation(row.slot)&&
            (row.rarity=="Legendary"||unlocks.count({row.slot.account,row.slot.id})!=0);
    }),out.rows.end());
}
// The credential gate fences private identity; the public gate remains held
// through the final in-memory join and publication. Never hold both database
// locks, and the publisher must not call SQL, HTTP, or host callbacks.
template<class Publish> inline void ReadForPublication(const std::string& root,Publish publish){
    Projection out;
    {
        std::lock_guard<std::mutex> lock(Cache::AccountCacheMutex());
        const auto path=Storage::Paths(root).AccountCache();
        if(std::filesystem::exists(path))
            out=Cache::WithAccountCache(path,Database::Connection::OpenMode::Existing,
                [&](Database::Connection& db){return ReadPrivateProjection(db);});
    }
    std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
    PublicProjection definitions;
    try{
        const auto path=Storage::Paths(root).PublicCache();
        if(std::filesystem::exists(path)){
            definitions=Cache::WithPublicCache(path,Database::Connection::OpenMode::Existing,
                [&](Database::Connection& db){return ReadPublicProjection(db,out);});
        }
    }catch(...){out.metadataError="Public item or currency metadata unavailable";out.publicReadFailed=true;}
    EnrichProjection(out,std::move(definitions));
    out.publicGeneration=Cache::InventoryPublicGeneration();
    publish(std::move(out));
}
inline Projection Read(const std::string& root){
    Projection result;
    ReadForPublication(root,[&](Projection out){result=std::move(out);});
    return result;
}
}
