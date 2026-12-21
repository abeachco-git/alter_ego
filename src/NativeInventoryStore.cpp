#include "NativeInventoryStore.h"
#include "PublicCatalogCache.h"
#include "LiveStorageStore.h"
#include "LiveMaterialsStore.h"
#include "LiveArmoryStore.h"
#include "LiveWalletPolicy.h"

namespace AlterEgo::NativeInventory {
bool ReconcileInstalledPools(Projection& inventory,const LiveItemAdmission& admission){
    const auto selection=LiveStockSelection::From(inventory.liveItems,admission,inventory.rows);
    using Pool=std::tuple<std::string,std::string,uint32_t>;
    using Parent=std::tuple<std::string,std::string,std::string>;
    using Socket=std::tuple<std::string,std::string,std::string,bool,uint32_t>;
    auto& rows=inventory.rows;
    std::map<Pool,size_t> pools;
    std::map<Parent,Row*> parents;
    std::map<Socket,std::vector<const LiveItemEvidence*>> uses;
    std::map<Pool,std::map<uint32_t,int64_t>> perTab;
    // Compare installed counts against their own physical API observation,
    // not the Tabs API stamp or current render time. An empty API scope also
    // carries a request watermark; omitted socket fields never restamp it.
    std::map<Pool,int64_t> componentApi;
    std::map<BagOwner,int64_t> scopeApi;
    for(const auto& state:inventory.states)
        if(state.scope=="Equipment")scopeApi[{state.account,state.character}]=state.apiObservedUs;
    const auto preferred=[&](const LiveItemEvidence& e,uint32_t component){
        const auto& s=e.slot;
        const auto it=componentApi.find({s.account,s.character,component});
        const auto stamp=it!=componentApi.end()?it->second:scopeApi[{s.account,s.character}];
        return RefreshEngine::PreferInGame(e.observedUs,stamp);
    };
    for(const auto& e:inventory.liveItems){
        const auto& s=e.slot;
        if(!s.equipmentReference||!s.id||!selection.Selected(e))continue;
        const auto sep=s.position.find("/Installed ");
        if(sep==std::string::npos)continue;
        ++perTab[{s.account,s.character,s.id}][s.equipmentTemplate];
        if(s.equipmentTemplateActive)uses[{s.account,s.character,s.position.substr(0,sep),
            s.position.find("/Installed infusion ")!=std::string::npos,s.id}].push_back(&e);
    }
    const auto relevant=[&](const Slot& s){
        return s.scope=="Equipment"&&admission.equipmentReferences.count({s.account,s.character});
    };
    for(size_t i=0;i<rows.size();++i){
        auto& s=rows[i].slot;
        if(!relevant(s))continue;
        if(InstalledObservation(s)){
            auto& stamp=componentApi[{s.account,s.character,s.id}];
            stamp=std::max(stamp,rows[i].apiObservedUs);
            if(s.position=="@installed/equipment/"+std::to_string(s.id))pools[{s.account,s.character,s.id}]=i;
            continue;
        }
        const auto slash=s.position.find('/');
        if(slash==std::string::npos||!PositionIndex(std::string_view(s.position).substr(0,slash)))continue;
        auto [it,unique]=parents.emplace(Parent{s.account,s.character,s.position.substr(slash+1)},&rows[i]);
        if(!unique)it->second=nullptr;
    }
    std::vector<Row> paired;
    std::map<Pool,int64_t> original;
    std::map<Pool,std::vector<size_t>> displaced;
    const auto reconcile=[&](size_t index,const std::string& slot,uint32_t parent,bool infusion){
        auto& source=rows[index];auto& s=source.slot;
        if(!s.count)return;
        const auto* current=selection.At(s.account,s.scope,s.character,"@equipped/"+slot);
        // A matching physical slot is published at its API coordinate.
        const auto physical=parents.find({s.account,s.character,slot});
        if(physical!=parents.end()){
            if(!physical->second)return;
            if(!current)current=selection.Position(physical->second->slot);
        }
        if(!current||!current->slot.equipmentTemplateActive||!preferred(*current,s.id))return;
        const auto& live=current->slot;
        if(live.id==parent){
            auto& available=uses[{s.account,s.character,"@equipped/"+slot,infusion,s.id}];
            if(!available.empty()){
                const auto& evidence=*available.back();available.pop_back();
                if(!preferred(evidence,s.id))return;
                const auto& use=evidence.slot;
                auto part=source;
                part.slot.count=1;
                part.slot.position=std::string(InstalledPrefix)+use.position.substr(use.position.find('/')+1);
                part.slot.equipmentTemplate=use.equipmentTemplate;
                part.slot.equipmentTemplateActive=true;
                paired.push_back(std::move(part));--s.count;return;
            }
            if(!(infusion?current->infusionsComplete:current->upgradesComplete))return;
        }
        // Different or explicitly empty parent, or a complete list that
        // excludes this occurrence. Preserve independently supported reuse.
        displaced[{s.account,s.character,s.id}].push_back(index);--s.count;
    };
    for(const auto& row:rows){
        const auto& s=row.slot;
        if(relevant(s)&&InstalledObservation(s))original[{s.account,s.character,s.id}]+=s.count;
    }
    for(const auto& [key,parentRow]:parents){
        if(!parentRow||parentRow->slot.count!=1)continue;
        auto* parent=&parentRow->slot;
        for(int kind=0;kind<2;++kind){
            auto& ids=kind?parent->infusions:parent->upgrades;
            for(auto id:ids){
                const auto pool=pools.find({parent->account,parent->character,id});
                if(pool!=pools.end())reconcile(pool->second,std::get<2>(key),parent->id,kind!=0);
            }
            // The parent detail and hover must show the same selected
            // components as its installed children. Never copy a new
            // parent's sockets into a displaced API item.
            if(parent->priorEquipmentLocation){ids.clear();continue;}
            const auto* observed=selection.Position(*parent);
            if(!observed||observed->slot.id!=parent->id||
               !RefreshEngine::PreferInGame(observed->observedUs,parentRow->apiObservedUs))continue;
            const auto& live=kind?observed->slot.infusions:observed->slot.upgrades;
            if(kind?observed->infusionsComplete:observed->upgradesComplete)ids=live;
            else{
                // Merge positive occurrences one-to-one. A partial list
                // cannot establish which other installed IDs disappeared.
                auto remaining=ids;
                for(auto id:live){
                    const auto found=std::find(remaining.begin(),remaining.end(),id);
                    if(found==remaining.end())ids.push_back(id);else remaining.erase(found);
                }
            }
        }
    }
    for(size_t i=0;i<rows.size();++i){
        const auto& s=rows[i].slot;
        if(!relevant(s)||s.position.rfind(ArmorySocketPrefix,0)!=0)continue;
        std::string_view tail(s.position);tail.remove_prefix(ArmorySocketPrefix.size());
        const auto cut=tail.find('/');
        if(cut==std::string_view::npos)continue;
        const auto parent=PositionIndex(tail.substr(0,cut));
        tail.remove_prefix(cut+1);
        if(!parent||tail.size()<3||tail[1]!='/'||(tail[0]!='0'&&tail[0]!='1'))continue;
        reconcile(i,s.position.substr(s.position.rfind('/')+1),*parent,tail[0]=='1');
    }
    // A change on one template cannot disprove copies still used elsewhere.
    // Bound retained quantities by the API pool, never add template counts.
    for(const auto& [key,removed]:displaced){
        int64_t peak=0;
        for(const auto& usage:perTab[key])peak=std::max(peak,usage.second);
        auto keep=std::min(original[key],peak)-(original[key]-static_cast<int64_t>(removed.size()));
        for(auto index:removed)if(keep>0){++rows[index].slot.count;--keep;}
    }
    // A non-reusable component fixed to ordinary gear belongs to that
    // physical parent, including when only an inactive tab references it.
    // Distinct groups are meaningful within one response. Without groups
    // distinct item IDs still prove disjoint parents, but equal IDs can
    // only prove the simultaneous occurrences on one tab.
    using Physical=std::tuple<uint32_t,uint32_t,uint32_t>;
    struct Evidence {
        std::map<Physical,const LiveItemEvidence*> grouped;
        std::map<uint32_t,std::vector<const LiveItemEvidence*>> tabs;
    };
    std::map<std::pair<Pool,uint32_t>,Evidence> ordinary;
    std::set<Pool> fixedParents;
    for(const auto& e:inventory.liveItems){
        const auto& s=e.slot;
        if(s.equipmentReference&&s.id&&selection.Selected(e)&&FixedEquipmentDefinition(e)&&s.position.find("/Installed ")==std::string::npos)
            fixedParents.emplace(s.account,s.character,s.id);
    }
    for(const auto& e:inventory.liveItems){
        const auto& s=e.slot;
        if(!s.equipmentReference||!selection.Selected(e)||!FixedEquipmentDefinition(e)||!preferred(e,s.id))continue;
        const auto it=inventory.socketParents.find({s.account,s.character,s.position,s.id});
        if(it==inventory.socketParents.end())continue;
        const auto& parent=it->second;
        if(!fixedParents.count({s.account,s.character,parent.item}))continue;
        auto& proof=ordinary[{{s.account,s.character,s.id},parent.item}];
        proof.tabs[s.equipmentTemplate].push_back(&e);
        if(parent.group){
            auto& selected=proof.grouped[{parent.group,parent.kind,parent.index}];
            if(!selected||s.equipmentTemplateActive)selected=&e;
        }
    }
    // Pair one usage with one physical unit. Consume overlapping API stock
    // before contributing Live-only units, keeping any independent surplus.
    const auto contribute=[&](const LiveItemEvidence& e){
        const auto& s=e.slot;
        const auto position=std::string(InstalledPrefix)+s.position.substr(s.position.find('/')+1);
        for(auto& row:paired)if(row.slot.account==s.account&&row.slot.character==s.character&&
            row.slot.id==s.id&&row.slot.position==position){
            row.slot.physicalLiveSocket=true;row.captured=e.observedUs/1000000;return;
        }
        auto pool=pools.find({s.account,s.character,s.id});
        if(pool!=pools.end()&&rows[pool->second].slot.count>0)--rows[pool->second].slot.count;
        Row part;
        part.slot=InstalledSlot(s,s.id,1,position.substr(InstalledPrefix.size()));
        part.slot.equipmentTemplate=s.equipmentTemplate;
        part.slot.equipmentTemplateActive=s.equipmentTemplateActive;
        part.slot.physicalLiveSocket=true;
        part.captured=e.observedUs/1000000;
        part.name=e.name;part.rarity=e.rarity;part.type=e.type;part.chat=e.chat;
        part.subtype=e.subtype;part.armorWeight=e.armorWeight;
        paired.push_back(std::move(part));
    };
    for(const auto& entry:ordinary){
        const auto& proof=entry.second;
        const auto physicalKey=[&](const LiveItemEvidence& e){
            const auto& s=e.slot;
            const auto& parent=inventory.socketParents.at({s.account,s.character,s.position,s.id});
            return Physical{parent.group,parent.kind,parent.index};
        };
        const auto tabMinimum=[&](const auto& tab){
            std::set<Physical> known;size_t unknown=0;
            for(const auto* e:tab){
                const auto key=physicalKey(*e);
                if(std::get<0>(key))known.insert(key);
                else ++unknown;
            }
            return known.size()+unknown;
        };
        const std::vector<const LiveItemEvidence*>* strongest=nullptr;
        size_t greatest=0;
        for(const auto& tab:proof.tabs){
            const auto minimum=tabMinimum(tab.second);
            if(!strongest||minimum>greatest||
               (minimum==greatest&&tab.second.front()->slot.equipmentTemplateActive)){
                strongest=&tab.second;greatest=minimum;
            }
        }
        // Known groups are unique within a receipt, even when a template
        // references one physical socket twice. Unknown group positions
        // supply only the existing simultaneous-template lower bound.
        const auto target=std::max(proof.grouped.size(),greatest);
        size_t credited=0;
        std::set<Physical> creditedGroups;
        for(const auto& tab:proof.tabs)for(const auto* e:tab.second)
            if(e->slot.equipmentTemplateActive){
                const auto key=physicalKey(*e);
                if(std::get<0>(key)&&!creditedGroups.insert(key).second)continue;
                contribute(*e);++credited;
            }
        for(const auto& group:proof.grouped)if(credited<target&&creditedGroups.insert(group.first).second){
            contribute(*group.second);++credited;
        }
        for(const auto* e:*strongest)if(credited<target&&!e->slot.equipmentTemplateActive&&!std::get<0>(physicalKey(*e))){
            contribute(*e);++credited;
        }
    }
    if(paired.empty()&&displaced.empty())return false;
    rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const Row& row){
        return relevant(row.slot)&&InstalledObservation(row.slot)&&!row.slot.count;
    }),rows.end());
    for(auto& row:paired)rows.push_back(std::move(row));
    return true;
}

std::set<std::string> VerifiedGuildIds(const Projection& p,const std::set<std::string>& permittedAccounts) {
    std::set<std::string> result;
    for(const auto& state:p.states){
        if(state.scope!="Guild access"||!state.character.empty()||state.status!="Ready"||
           state.success<=0||!permittedAccounts.count(state.account))continue;
        const auto it=p.guildAccess.find(state.account);
        if(it!=p.guildAccess.end())result.insert(it->second.begin(),it->second.end());
    }
    return result;
}

std::optional<std::set<std::string>> ReadRoster(Database::Connection& db,const std::string& account) {
    auto known=db.Prepare("SELECT 1 FROM native_roster_state WHERE account=?");
    known.Bind(1,account);if(!known.Step())return std::nullopt;
    std::set<std::string> names;
    auto q=db.Prepare("SELECT character FROM native_rosters WHERE account=?");
    q.Bind(1,account);while(q.Step())names.insert(q.Text(0));
    return names;
}

std::optional<std::set<std::string>> ReadRoster(const std::string& root,const std::string& account,
        const std::optional<int64_t>& requiredStamp) {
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

bool Record(const std::string& root,const ScopeState& state,const std::vector<Slot>* rows,const std::vector<BagContainer>* bags,
                   const CharacterIdentity::Address* equipmentAddress,int64_t equipmentStamp,
                   const Cache::PrivateObservations::EquipmentValues* equipmentEvidence,const DeliveryCoins* deliveryCoins,int64_t slotStamp,const Cache::PrivateObservations::Fields* accountProfile) {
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
        if(accountProfile){
            namespace P=Cache::PrivateObservations;
            if(rows||state.scope!=RefreshEngine::AccountProfile||!state.character.empty()||state.status!="Ready"||slotStamp<=0||
               state.success!=slotStamp/1000000||!accountProfile->count("age")||!accountProfile->count("created"))
                throw std::runtime_error("Account profile scope mismatch");
            if(!P::Store(db,state.account,"",0,0,"account",slotStamp,*accountProfile))return false;
        }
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

bool StoreRosterInTransaction(Database::Connection& db,const std::string& account,const std::set<std::string>& names,int64_t stamp,int64_t attempted) {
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

bool StoreRoster(const std::string& root,const std::string& account,const std::set<std::string>& names,int64_t stamp,int64_t attempted) {
    std::lock_guard<std::mutex> lock(Cache::AccountCacheMutex());
    const auto path=Storage::Paths(root).AccountCache();std::filesystem::create_directories(path.parent_path());
    return Cache::WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->bool{
        Database::Transaction tx(db);
        if(!StoreRosterInTransaction(db,account,names,stamp,attempted))return false;
        tx.Commit();return true;
    });
}

Json StoreNames(const std::string& root,const Json& rows,int64_t stamp) {
    if(!rows.is_array()||rows.empty())throw std::runtime_error("Invalid item metadata");
    for(const auto& row:rows)(void)row.at("name").get<std::string>();
    auto accepted=Json::array();
    if(!Cache::WriteItemObservations(root,rows,stamp,accepted))throw std::runtime_error("Item metadata persistence failed");
    return accepted;
}

namespace {
int64_t LegacyWalletStamp(int64_t success){
    if(success<=0||success>9223372036853LL)throw std::runtime_error("Invalid wallet observation age");
    return success*1000000+999999;
}
void ValidateWalletRows(const std::vector<CurrencyBalance>& rows){
    std::set<uint32_t> ids;
    for(const auto& r:rows)if(!r.id||r.value<0||!ids.insert(r.id).second)
        throw std::runtime_error("Invalid wallet balance identity");
}
int64_t WalletApiStamp(Database::Connection& db,const std::string& account){
    auto q=db.Prepare("SELECT observed_us FROM native_wallet_api_observations WHERE account=?");
    q.Bind(1,account);return q.Step()?q.Integer(0):0;
}
}
void RecordWallet(const std::string& root,const ScopeState& state,const std::vector<CurrencyBalance>* rows,int64_t observedUs) {
    if(state.scope!="Wallet"||state.account.empty()||!state.character.empty())throw std::runtime_error("Wrong wallet scope");
    const bool exact=observedUs>0;
    if(rows){
        if(state.status!="Ready"||observedUs<0)throw std::runtime_error("Incomplete wallet");
        ValidateWalletRows(*rows);
        if(!exact)observedUs=LegacyWalletStamp(state.success);
    }
    std::lock_guard<std::mutex> lock(Cache::AccountCacheMutex());auto path=Storage::Paths(root).AccountCache();std::filesystem::create_directories(path.parent_path());
    Cache::WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->void{
        Database::Transaction tx(db);
        auto old=db.Prepare("SELECT attempted FROM native_inventory_scopes WHERE account=? AND scope='Wallet' AND character=''");
        old.Bind(1,state.account);if(old.Step()&&old.Integer(0)>state.attempted)return;
        if(rows&&WalletApiStamp(db,state.account)>=observedUs)return;
        auto mark=db.Prepare("INSERT INTO native_inventory_scopes VALUES(?,'Wallet','',?,?,?) ON CONFLICT(account,scope,character) DO UPDATE SET attempted=excluded.attempted,status=excluded.status,success=CASE WHEN excluded.status='Ready' THEN excluded.success ELSE native_inventory_scopes.success END");
        mark.Bind(1,state.account);mark.Bind(2,state.status);mark.Bind(3,state.attempted);mark.Bind(4,state.success);mark.Execute();
        if(rows){
            // Replace only the API-covered rows. Live and API evidence
            // have independent chronology; current Live selection is decided
            // by the receipt, not by the time of an API request.
            auto del=db.Prepare("DELETE FROM native_wallet WHERE account=? AND NOT EXISTS(SELECT 1 FROM native_wallet_provenance p WHERE p.account=native_wallet.account AND p.currency_id=native_wallet.currency_id AND p.source='live')");
            del.Bind(1,state.account);del.Execute();
            auto clearFallback=db.Prepare("DELETE FROM native_wallet_api_fallback WHERE account=?");
            clearFallback.Bind(1,state.account);clearFallback.Execute();
            auto absent=db.Prepare("INSERT INTO native_wallet_api_fallback(account,currency_id,value,source,observed_us) "
                "SELECT account,currency_id,NULL,?,? FROM native_wallet WHERE account=?");
            absent.Bind(1,std::string(exact?"api":"api-legacy"));absent.Bind(2,observedUs);absent.Bind(3,state.account);absent.Execute();
            auto fallback=db.Prepare("UPDATE native_wallet_api_fallback SET value=? WHERE account=? AND currency_id=?");
            auto put=db.Prepare("INSERT INTO native_wallet VALUES(?,?,?) ON CONFLICT(account,currency_id) DO NOTHING");
            auto provenance=db.Prepare("INSERT INTO native_wallet_provenance VALUES(?,?,?,?) ON CONFLICT(account,currency_id) DO NOTHING");
            auto coverage=db.Prepare("SELECT observed_us FROM native_wallet_live_coverage WHERE account=? AND complete=1");
            coverage.Bind(1,state.account);
            const auto completeUs=coverage.Step()?coverage.Integer(0):0;
            auto absentProvenance=db.Prepare("UPDATE native_wallet_provenance SET source='live',observed_us=? WHERE account=? AND currency_id=? AND source<>'live'");
            auto retainAbsent=db.Prepare("INSERT INTO native_wallet_api_fallback VALUES(?,?,?,?,?) ON CONFLICT(account,currency_id) DO UPDATE SET value=excluded.value,source=excluded.source,observed_us=excluded.observed_us");
            auto zeroAbsent=db.Prepare("UPDATE native_wallet SET value=0 WHERE account=? AND currency_id=? AND EXISTS(SELECT 1 FROM native_wallet_provenance p WHERE p.account=native_wallet.account AND p.currency_id=native_wallet.currency_id AND p.source='live' AND p.observed_us=?)");
            for(const auto& r:*rows){
                put.Bind(1,state.account);put.Bind(2,r.id);put.Bind(3,r.value);put.Execute();put.Reset();
                provenance.Bind(1,state.account);provenance.Bind(2,r.id);provenance.Bind(3,std::string(exact?"api":"api-legacy"));provenance.Bind(4,observedUs);provenance.Execute();provenance.Reset();
                fallback.Bind(1,r.value);fallback.Bind(2,state.account);fallback.Bind(3,r.id);fallback.Execute();fallback.Reset();
                // A new API-only key was absent from the complete native map.
                // Retain the API observation independently, including its time.
                if(completeUs>0&&gwl_contract::regular_wallet_currency(r.id)){
                    absentProvenance.Bind(1,completeUs);absentProvenance.Bind(2,state.account);absentProvenance.Bind(3,r.id);absentProvenance.Execute();absentProvenance.Reset();
                    if(db.Scalar("SELECT changes()")>0){
                        retainAbsent.Bind(1,state.account);retainAbsent.Bind(2,r.id);retainAbsent.Bind(3,r.value);retainAbsent.Bind(4,std::string(exact?"api":"api-legacy"));retainAbsent.Bind(5,observedUs);retainAbsent.Execute();retainAbsent.Reset();
                        zeroAbsent.Bind(1,state.account);zeroAbsent.Bind(2,r.id);zeroAbsent.Bind(3,completeUs);zeroAbsent.Execute();zeroAbsent.Reset();
                    }
                }
            }
            auto stamp=db.Prepare("INSERT INTO native_wallet_api_observations(account,observed_us) VALUES(?,?) ON CONFLICT(account) DO UPDATE SET observed_us=excluded.observed_us");
            stamp.Bind(1,state.account);stamp.Bind(2,observedUs);stamp.Execute();
        }tx.Commit();
    });
}
bool RecordLiveWallet(const std::string& root,const std::string& account,int64_t observedUs,
    const std::vector<CurrencyBalance>& qualified,const std::function<bool()>& stillCurrent,bool complete){
    if(account.empty()||observedUs<=0)throw std::runtime_error("Invalid Live wallet observation");
    ValidateWalletRows(qualified);
    if(qualified.empty()&&!complete)return false;
    std::lock_guard<std::mutex> lock(Cache::AccountCacheMutex());auto path=Storage::Paths(root).AccountCache();std::filesystem::create_directories(path.parent_path());
    return Cache::WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db){
        Database::Transaction tx(db);
        const auto apiStamp=WalletApiStamp(db,account);
        auto coverage=db.Prepare("SELECT observed_us FROM native_wallet_live_coverage WHERE account=?");
        coverage.Bind(1,account);
        if(coverage.Step()&&coverage.Integer(0)>=observedUs)return false;
        auto values=qualified;
        if(complete){
            std::set<uint32_t> ids;
            for(const auto& row:qualified)ids.insert(row.id);
            auto known=db.Prepare("SELECT currency_id FROM native_wallet WHERE account=?");
            known.Bind(1,account);
            while(known.Step()){
                const auto id=static_cast<uint32_t>(known.Integer(0));
                if(gwl_contract::regular_wallet_currency(id)&&ids.insert(id).second)values.push_back({id,0});
            }
        }
        auto prior=db.Prepare("SELECT CASE WHEN p.source='live' THEN p.observed_us ELSE 0 END FROM native_wallet w LEFT JOIN native_wallet_provenance p USING(account,currency_id) WHERE w.account=? AND w.currency_id=?");
        auto retain=db.Prepare("INSERT INTO native_wallet_api_fallback SELECT w.account,w.currency_id,w.value,p.source,p.observed_us "
            "FROM native_wallet w JOIN native_wallet_provenance p USING(account,currency_id) "
            "WHERE w.account=? AND w.currency_id=? AND p.source IN ('api','api-legacy') AND p.observed_us=? "
            "ON CONFLICT(account,currency_id) DO NOTHING");
        auto absent=db.Prepare("INSERT INTO native_wallet_api_fallback VALUES(?,?,NULL,'api',?) ON CONFLICT(account,currency_id) DO NOTHING");
        auto put=db.Prepare("INSERT INTO native_wallet VALUES(?,?,?) ON CONFLICT(account,currency_id) DO UPDATE SET value=excluded.value");
        auto provenance=db.Prepare("INSERT INTO native_wallet_provenance VALUES(?,?,'live',?) ON CONFLICT(account,currency_id) DO UPDATE SET source='live',observed_us=excluded.observed_us");
        bool changed=false;
        for(const auto& r:values){
            prior.Bind(1,account);prior.Bind(2,r.id);const bool existed=prior.Step();
            const bool stale=existed&&prior.Integer(0)>=observedUs;prior.Reset();
            if(stale)continue;
            // Save a qualified API winner before replacing it. An existing
            // migrated Live winner without fallback does not prove omission.
            retain.Bind(1,account);retain.Bind(2,r.id);retain.Bind(3,apiStamp);retain.Execute();retain.Reset();
            put.Bind(1,account);put.Bind(2,r.id);put.Bind(3,r.value);put.Execute();put.Reset();
            if(!existed&&apiStamp>0){
                absent.Bind(1,account);absent.Bind(2,r.id);absent.Bind(3,apiStamp);absent.Execute();absent.Reset();
            }
            provenance.Bind(1,account);provenance.Bind(2,r.id);provenance.Bind(3,observedUs);provenance.Execute();provenance.Reset();
            changed=true;
        }
        if(stillCurrent&&!stillCurrent())return false;
        auto mark=db.Prepare("INSERT INTO native_wallet_live_coverage VALUES(?,?,?) ON CONFLICT(account) DO UPDATE SET observed_us=excluded.observed_us,complete=excluded.complete");
        mark.Bind(1,account);mark.Bind(2,observedUs);mark.Bind(3,complete?1:0);mark.Execute();
        tx.Commit();return changed||complete;
    });
}
bool MissingCurrencyDefinitions(const std::string& root,const std::set<uint32_t>& ids) {
    std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
    const auto path=Storage::Paths(root).PublicCache();
    if(!std::filesystem::exists(path))return !ids.empty();
    return Cache::WithPublicCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db)->bool{
    
        auto q=db.Prepare("SELECT icon_known FROM native_currencies WHERE id=?");
        for(auto id:ids){q.Bind(1,id);if(!q.Step()||!q.Integer(0))return true;q.Reset();}
        return false;
    });
}

void StoreCurrencies(const std::string& root,const Json& j,int64_t stamp) {
    std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
    const auto path=Storage::Paths(root).PublicCache();std::filesystem::create_directories(path.parent_path());
    Cache::WithPublicCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->void{
        Database::Transaction tx(db);StoreCurrencyRows(db,j,stamp);tx.Commit();
    });
}

void StoreGuildAccess(const std::string& root,const std::string& account,const std::set<std::string>& ids,int64_t stamp) {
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

void RecordGuild(const std::string& root,const GuildRow& g,const GuildStock* stock,int64_t slotStamp) {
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

Projection ReadPrivateProjection(Database::Connection& db) {
    Projection out;
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    // Compare in the same private snapshot as the API rows, before public
    // enrichment. No Live row is inserted into the physical-stock projection.
    std::set<Cache::LiveStorageStore::ConflictKey> structuralConflicts;
    auto conflicts=Cache::LiveStorageStore::ReadConflicts(db,&out.positionConflicts,&structuralConflicts,&out.positionConflictRows);
    Cache::LiveMaterialsStore::AddConflicts(db,out.materialConflicts);
    Cache::LiveStorageStore::AppendItemEvidence(db,out.liveItems);
    Cache::LiveStorageStore::AppendBagExtents(db,out.liveBagExtents);
    auto extents=db.Prepare("SELECT account,scope,observed_us,positions FROM private_live_storage_coverage "
        "WHERE character='' AND scope IN ('Bank','Shared inventory') AND binding_id=0 AND binding_revision=0");
    while(extents.Step()){
        const auto stamp=extents.Integer(2),count=extents.Integer(3);
        if(stamp>0&&count>0&&count<=GWL_MAX_ITEMS)
            out.liveAccountExtents[{extents.Text(0),extents.Text(1)}]={stamp,static_cast<size_t>(count)};
    }
    for(const auto& [key,extent]:out.liveBagExtents)if(!extent.second)
        out.liveBagLatest[key]={extent.first,Cache::LiveStorageStore::ApiWatermark(db,key.first,"Bags",key.second)};
    for(const auto& row:out.liveItems)if(row.slot.scope=="Bags"){
        auto& latest=out.liveBagLatest[{row.slot.account,row.slot.character}];
        if(row.observedUs>latest.first)latest={row.observedUs,row.apiUs};
    }
    Cache::LiveMaterialsStore::AppendItemEvidence(db,out.liveItems);
    Cache::LiveArmoryStore::Read(db,out.liveArmory);
    std::sort(out.liveItems.begin(),out.liveItems.end(),[](const auto& a,const auto& b){
        return a.slot.id!=b.slot.id?a.slot.id<b.slot.id:LocationLess(a.slot,b.slot);
    });
    auto q=db.Prepare("SELECT account,scope,character,status,attempted,success,t.observed_us FROM native_inventory_scopes LEFT JOIN native_inventory_slot_stamps t USING(account,scope,character) ORDER BY account,scope,character");
    while(q.Step()){
        auto status=q.Text(3);
        // The superseded material validator rejected valid API shapes before
        // replacement. Recover the prior successful snapshot, without changing
        // its observation clock or granting readiness to a never-observed scope.
        if(q.Text(1)=="Materials"&&q.Integer(5)>0&&
           (status=="Duplicate material ID"||status=="Unidentified material balance"||
            status=="Validation failed: duplicate material ID"||status=="Validation failed: unidentified material row"))
            status="Ready";
        out.states.push_back({q.Text(0),q.Text(1),q.Text(2),status,q.Integer(4),q.Integer(5),
            conflicts.count({q.Text(0),q.Text(1),q.Text(2)})!=0,
            conflicts.count({q.Text(0),q.Text(1),q.Text(2)})!=0&&structuralConflicts.count({q.Text(0),q.Text(1),q.Text(2)})==0,
            Cache::LiveStorageStore::ApiWatermark(q.Integer(5),q.IsNull(6)?std::nullopt:std::optional<int64_t>(q.Integer(6)))});
    }
    auto r=db.Prepare("SELECT s.account,s.scope,s.character,s.position,s.item_id,s.quantity,s.binding,s.bound_to,s.stat_id,s.charges,m.success,(SELECT v.number_value FROM native_inventory_source_values v WHERE v.account=s.account AND v.scope=s.scope AND v.character=s.character AND v.position=s.position AND v.key='category' AND v.kind='number' AND s.scope='Materials'),t.observed_us FROM native_inventory_slots s JOIN native_inventory_scopes m USING(account,scope,character) LEFT JOIN native_inventory_slot_stamps t USING(account,scope,character) ORDER BY s.item_id,s.account,s.scope,s.character,s.position");
    while(r.Step()){
        Row row;auto& s=row.slot;s.account=r.Text(0);s.scope=r.Text(1);s.character=r.Text(2);s.position=r.Text(3);
        s.id=static_cast<uint32_t>(r.Integer(4));s.count=r.Integer(5);s.binding=static_cast<Binding>(r.Integer(6));
        s.boundTo=r.Text(7);s.stat=r.Integer(8);s.charges=r.Integer(9);
        row.captured=r.Integer(10);
        row.apiObservedUs=Cache::LiveStorageStore::ApiWatermark(row.captured,r.IsNull(12)?std::nullopt:std::optional<int64_t>(r.Integer(12)));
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
    // Compact account facts, read in the existing private transaction.
    namespace P=Cache::PrivateObservations;
    auto profiles=db.Prepare("SELECT DISTINCT account FROM private_observation_snapshots WHERE character='' AND source='account'");
    while(profiles.Step()){
        const auto account=profiles.Text(0);
        for(const char* field:{"created","age","build_storage_slots","fractal_level","wvw_rank","daily_ap","monthly_ap"}){
            const auto fact=P::ReadAccountObservation(db,account,field,"account",1);
            if(!fact||fact->members.size()!=1)continue;
            const auto& member=fact->members.front();
            if(member.number||member.text)out.accountFacts[account].emplace(field,AccountFact{fact->observedUs,member.number,member.text});
        }
        // Reuse account responses already captured during linking or guild access.
        const auto& facts=out.accountFacts[account];
        const auto age=facts.find("age"),created=facts.find("created");
        if(age!=facts.end()&&created!=facts.end()&&age->second.number&&created->second.text){
            const auto stamp=std::min(age->second.observedUs,created->second.observedUs)/1000000;
            if(stamp>0){
                const auto state=std::find_if(out.states.begin(),out.states.end(),[&](const auto& s){return s.account==account&&s.scope==RefreshEngine::AccountProfile&&s.character.empty();});
                if(state==out.states.end())out.states.push_back({account,RefreshEngine::AccountProfile,"","Ready",stamp,stamp});
                else if(stamp>state->success){state->success=stamp;if(stamp>=state->attempted){state->status="Ready";state->attempted=stamp;}}
            }
        }
    }
    // Project verified empty snapshots as zero; retain exact identities only
    // until the separately locked public transaction has joined them.
    auto collections=db.Prepare("SELECT account,field FROM private_observation_snapshots WHERE character='' AND source='account-collection'");
    while(collections.Step()){
        const auto account=collections.Text(0),field=collections.Text(1);
        const auto data=P::ReadAccountCollection(db,account,field);
        if(!data)continue;
        out.accountFacts[account].emplace(field,AccountFact{data->observedUs,static_cast<int64_t>(data->members.size()),{}});
        if(CollectionCompletion::HasCatalogue(field)){
            auto& members=out.collectionMembers[account][field];
            for(const auto& row:data->members)members.insert(row.text?*row.text:std::to_string(*row.number));
            if(field=="dyes"||field=="outfits")out.appearanceUnlocks[account].emplace(field,members);
        }
    }
    auto progress=db.Prepare("SELECT DISTINCT account,field FROM private_observation_snapshots WHERE character='' AND source='account-progression' AND field IN ('masteries','mastery_points','account_progression','finishers','homestead_decorations')");
    while(progress.Step()){
        const auto account=progress.Text(0),field=progress.Text(1);
        const auto data=P::ReadAccountProgress(db,account,field);if(!data)continue;
        auto& facts=out.accountFacts[account];
        const auto put=[&](const std::string& key,int64_t value){facts.emplace(key,AccountFact{data->observedUs,value,{}});};
        if(field=="finishers"){
            put("permanent_finishers",static_cast<int64_t>(std::count_if(data->members.begin(),data->members.end(),[](const auto& v){return v.done==1;})));
        }else if(field=="homestead_decorations"){
            // The endpoint reports placed decorations, not an unlock catalogue.
            put("placed_decoration_types",static_cast<int64_t>(std::count_if(data->members.begin(),data->members.end(),[](const auto& v){return v.rank&&*v.rank>0;})));
        }else if(field=="masteries"){
            int64_t total=0;bool known=true;
            // API levels are zero-based; an observed level zero means one completed tier.
            for(const auto& member:data->members){if(!member.rank||*member.rank>=INT64_MAX-total){known=false;break;}total+=*member.rank+1;}
            if(known)put("mastery_levels",total);
        }else if(field=="mastery_points"){
            int64_t earned=0,spent=0;bool known=true;
            for(const auto& member:data->members)if(member.type=="mastery_total"){
                if(!member.number||!member.rank||*member.number>INT64_MAX-earned||*member.rank>INT64_MAX-spent){known=false;break;}
                earned+=*member.number;spent+=*member.rank;
            }
            if(known){put("mastery_earned",earned);put("mastery_spent",spent);}
        }else for(const auto& member:data->members)if(member.text&&member.number)
            put("progression/"+*member.text,*member.number);
    }
    auto walletCoverage=db.Prepare("SELECT account,observed_us FROM native_wallet_live_coverage WHERE complete=1");
    while(walletCoverage.Step())out.completeWalletUs[walletCoverage.Text(0)]=walletCoverage.Integer(1);
    auto wallet=db.Prepare("SELECT w.account,w.currency_id,w.value,coalesce(p.source,''),coalesce(p.observed_us,0),f.value,f.source,f.observed_us "
        "FROM native_wallet w LEFT JOIN native_wallet_provenance p USING(account,currency_id) "
        "LEFT JOIN native_wallet_api_observations a USING(account) "
        "LEFT JOIN native_wallet_api_fallback f ON f.account=w.account AND f.currency_id=w.currency_id "
        "AND p.source='live' AND f.observed_us=a.observed_us ORDER BY w.currency_id,w.account");
    while(wallet.Step()){
        const auto source=wallet.Text(3);
        const auto kind=source=="live"?WalletEvidence::Live:source=="api"?WalletEvidence::Api:
            source=="api-legacy"?WalletEvidence::LegacyApi:WalletEvidence::Unknown;
        WalletRow row{wallet.Text(0),"","",static_cast<uint32_t>(wallet.Integer(1)),wallet.Integer(2),0,"",false,kind,wallet.Integer(4)};
        if(!wallet.IsNull(7))row.apiFallback=WalletApiFallback{wallet.IsNull(5)?std::nullopt:std::optional<int64_t>(wallet.Integer(5)),
            wallet.Integer(7),wallet.Text(6)=="api"?WalletEvidence::Api:WalletEvidence::LegacyApi};
        out.wallet.push_back(std::move(row));
    }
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

static CollectionCompletion::Identities ReadCollectionCatalogue(Database::Connection& db,const std::string& field){
    if(field!="skin_ownership"&&field!="dyes")return AdditionalCatalog::ReadQualifiedIdentities(db,field);
    const bool wardrobe=field=="skin_ownership";
    if(!PublicCatalog::Fresh(db,wardrobe?"public_skins":"public_dyes"))return {};
    auto rows=db.Prepare(wardrobe?
        "SELECT s.id FROM skins s WHERE s.id BETWEEN 1 AND 4294967295 AND s.catalog=1 AND s.catalog_verified_at>0 AND EXISTS(SELECT 1 FROM skin_flags f WHERE f.skin_id=s.id AND f.value='ShowInWardrobe')":
        "SELECT id FROM reference_dyes WHERE id>0 AND materials_known=1");
    CollectionCompletion::Identities out;
    while(rows.Step())out.insert(std::to_string(rows.Integer(0)));
    return out;
}

PublicProjection ReadPublicProjection(Database::Connection& db,const Projection& privateRows) {
    std::set<uint32_t> ids,currencies;
    auto collect=[&](const Row& r){
        if(r.slot.id)ids.insert(r.slot.id);
        ids.insert(r.slot.upgrades.begin(),r.slot.upgrades.end());
        ids.insert(r.slot.infusions.begin(),r.slot.infusions.end());
    };
    for(const auto& r:privateRows.rows)collect(r);
    // Live-only item definitions use the same public catalogue. Metadata
    // demand is owned by the acquisition path, never by a retained row.
    for(const auto& r:privateRows.liveItems)if(r.slot.id)ids.insert(r.slot.id);
    for(const auto& [account,snapshot]:privateRows.liveArmory)for(const auto& [id,member]:snapshot.members)ids.insert(id);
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
    std::map<std::string,CollectionCompletion::Identities> catalogues;
    for(const auto& [account,fields]:privateRows.collectionMembers){
        for(const auto& [field,owned]:fields){
            auto [catalogue,inserted]=catalogues.try_emplace(field);
            if(inserted)catalogue->second=ReadCollectionCatalogue(db,field);
            if(!catalogue->second.empty())
                out.collectionCompletion[account].emplace(field,CollectionCompletion::Match(owned,catalogue->second));
        }
    }
    tx.Commit();return out;
}

void EnrichProjection(Projection& out,PublicProjection definitions) {
    out.collectionCompletion=std::move(definitions.collectionCompletion);
    out.collectionMembers.clear();
    if(definitions.invalidDetails)out.metadataError="Some cached item details are invalid";
    auto apply=[&](auto& r){
        auto i=definitions.items.find(r.slot.id);
        if(i==definitions.items.end())return;
        r.name=i->second.name;r.rarity=i->second.rarity;r.type=i->second.type;r.chat=i->second.chat;
        const auto& details=i->second.presentation.details;
        if(i->second.presentation.complete&&details.is_object()){
            const auto field=[&](const char* key){auto f=details.find(key);return f!=details.end()&&f->is_string()?f->template get<std::string>():std::string{};};
            if(r.type=="Armor"||r.type=="Weapon")r.subtype=field("type");
            if(r.type=="Armor")r.armorWeight=field("weight_class");
        }
    };
    for(auto& r:out.rows)apply(r);
    for(auto& r:out.liveItems)apply(r);
    for(auto& [account,snapshot]:out.liveArmory)for(auto& [id,member]:snapshot.members)apply(member.row);
    for(auto& r:out.nonStock)apply(r);
    for(auto& [id,g]:out.guilds){for(auto& r:g.rows)apply(r);for(auto& r:g.nonStock)apply(r);}
    out.materialCategories=std::move(definitions.materialCategories);
    for(auto& [id,p]:definitions.items)out.metadata.emplace(id,std::move(p.presentation));
    out.flags=std::move(definitions.flags);
    for(auto& w:out.wallet){
        const auto i=definitions.currencies.find(w.id);
        if(i==definitions.currencies.end()){w.name="Currency #"+std::to_string(w.id);continue;}
        w.name=i->second.name;w.description=i->second.description;w.order=i->second.order;
        w.icon=i->second.icon;w.iconKnown=i->second.iconKnown;
    }
    std::sort(out.wallet.begin(),out.wallet.end(),[&](const WalletRow& a,const WalletRow& b){
        // Match SQLite's previous NULL-first sort, with a deterministic
        // account tie-break for the same currency across accounts.
        const bool ak=definitions.currencies.count(a.id)!=0,bk=definitions.currencies.count(b.id)!=0;
        return std::tie(ak,a.order,a.id,a.account)<std::tie(bk,b.order,b.id,b.account);
    });
    // API may present a selected legendary relic as an ordinary equipped
    // parent with count one. Retain the location in the derived browser,
    // but never credit the selected effect as a physical copy. The private
    // observation and actual Armory ownership remain unchanged.
    // Account-wide legendary unlock quantities are authoritative. A socket
    // reference to a known legendary ID must not increase ownership totals.
    std::set<std::pair<std::string,uint32_t>> unlocks;
    for(const auto& row:out.rows)if(row.slot.scope=="Legendary Armory")
        unlocks.emplace(row.slot.account,row.slot.id);
    for(auto& row:out.rows)if(row.slot.scope=="Equipment"){
        if(unlocks.count({row.slot.account,row.slot.id}))row.slot.armoryReference=true;
        if(row.slot.armoryReference||SelectedLegendaryEffect(row))row.slot.count=0;
    }
    out.rows.erase(std::remove_if(out.rows.begin(),out.rows.end(),[&](const Row& row){
        return InstalledObservation(row.slot)&&
            (row.rarity=="Legendary"||unlocks.count({row.slot.account,row.slot.id})!=0);
    }),out.rows.end());
}

Projection Read(const std::string& root) {
    Projection result;
    ReadForPublication(root,[&](Projection out){result=std::move(out);});
    return result;
}
}
