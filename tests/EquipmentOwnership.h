#pragma once
namespace {
#include "SocketCatalog.h"
void EquipmentOwnershipRegression(){
    using namespace AlterEgo;
    using namespace NativeInventory;
    namespace S=NativeAccounts::InventorySource;
    namespace P=Live::Configuration::Persistence;
    S::ReadModel base;
    CharacterIdentity::Address address{"a","Nuly",{17,{},3},base.credentialEpoch};
    address.binding.evidence.profession="Warrior";
    base.bindings["a"]["Nuly"]=address.binding;
    base.accounts.push_back({"a","A","",{"account","characters","inventories"}});
    const auto add=[&](S::ReadModel& v,const std::string& name,const Json& equipment){
        for(auto slot:ParseEquipment(Json{{"equipment",equipment}},"a",name)){
            Row row;row.slot=slot;row.name=std::to_string(slot.id);row.captured=120;
            v.inventory.rows.push_back(row);
        }
    };
    const auto api=Json::parse(R"([{"id":101,"slot":"WeaponA1","location":"Equipped","upgrades":[77],"infusions":[80]}])");
    for(const auto* other:{"Second","Third","Fourth"})add(base,other,api);
    Row loose;loose.slot=ParseSlot(Json{{"id",77},{"count",1}},"a","Bank","","0",true);
    base.inventory.rows.push_back(loose);
    const auto check=[&](S::ReadModel& v,uint32_t id,int64_t total,int64_t installed,size_t locations,int64_t local=0,size_t templateLocations=0){
        LiveItemAdmission admission;admission.equipmentReferences=v.displayEquipmentReferences;
        auto allow=[](const auto&){return true;};
        const auto detail=PrepareSelectedItem(v.inventory,v.index[id],id,{},false,allow,admission);
        const auto groups=SearchInventory(v.inventory,{},{}, "",{},{},{},{},0,0,false,true,false,
            allow,allow,allow,allow,{},{},admission);
        const auto found=std::find_if(groups.begin(),groups.end(),[&](const auto& g){return g.id==id;});
        size_t n=0,uses=0;
        int64_t localCount=0;
        const GroupPath path{"a","Nuly","Equipment"};
        for(const auto& group:detail.locations)for(auto i:group.rows){
            const auto& slot=detail.RowAt(v.inventory,i).slot;
            if(slot.character!="Nuly")continue;
            ++n;
            if(slot.equipmentTemplate)assert(LocationLabel(slot).find("Template ")!=std::string::npos);
        }
        for(const auto& group:detail.locations){
            if(group.rows.empty()||detail.RowAt(v.inventory,group.rows[0]).slot.character!="Nuly")continue;
            auto amount=detail.LocationAmounts(v.inventory,group.rows);
            localCount+=amount.quantity;uses+=amount.usageLocations;
        }
        assert(localCount==local&&uses==templateLocations);
        int64_t grid=0;size_t cells=0;
        for(const auto& part:PhysicalSections(v.inventory,path,false,false,admission))
            for(size_t i=0;i<part.cells.size();++i)if(part.ItemAt(i)==id){
                ++cells;
                if(const auto* entry=part.EquipmentAt(i))grid+=entry->RetrievedQuantity().value_or(0);
            }
        assert(grid==local&&cells==(locations?1u:0u));
        if(detail.personalTotal!=total||detail.observedTotal!=installed||n!=locations)std::cerr<<"component "<<id<<" totals "<<detail.personalTotal<<" installed "<<detail.observedTotal<<" locations "<<n<<" expected "<<total<<","<<installed<<","<<locations<<"\n";
        assert(detail.personalTotal==total&&detail.observedTotal==installed&&n==locations);
        assert((found!=groups.end())==(total>0||locations>0));
        if(found!=groups.end()){
            assert(found->count==total);
            auto counts=InventoryGroupCounts(*found,[](const Slot& slot){
                return GroupPath{slot.account,slot.character,slot.scope};
            });
            assert(counts[path]==local);
        }
    };
    const auto snapshot=[&](const std::vector<GWL_EquipmentInstanceRow>& rows){
        constexpr auto caps=GWL_CAP_EQUIPMENT_INSTANCES|GWL_CAP_EQUIPMENT_BINDING|GWL_CAP_EQUIPMENT_SOCKETS;
        assert(gwl_contract::scoped_equipment_instances(GWL_CONFIGURATION_ALL,rows.data(),static_cast<uint32_t>(rows.size()),caps));
        Character ch;ch.profession="Warrior";
        P::BrowsingHistory history;
        std::vector<GWL_ExtendedEquipmentRow> fields;
        std::set<int> tabs;
        for(const auto& r:rows){fields.push_back(r.equipment);tabs.insert(r.equipment.appearance.equipment.template_index+1);}
        for(int tab:tabs){
            const auto body=Live::Configuration::ProjectExtendedEquipmentTab<SocketCatalog>(fields,caps,ch,GWL_CONFIGURATION_ALL,tab);
            assert(body);
            history.Observe(P::Receipt{P::EquipmentFields(tab,&*body,tab==1,true)},100000000);
        }
        return history;
    };
    const auto apply=[&](S::ReadModel v,const P::BrowsingHistory& history,const std::vector<GWL_EquipmentInstanceRow>& rows){
        S::ReindexView(v);
        const auto bodies=history.Project("Warrior",[](uint32_t){return std::string{};});
        S::ProjectBrowsingEquipmentReferences(v,address,bodies,history,&rows,100000000,100000000);
        for(auto& e:v.inventory.liveItems){
            const auto id=e.slot.id;
            if((id>=401&&id<=406)||id==80||id==81||id==102||id==103)e.rarity="Ascended";
            if(id==77||id==79||id==82)e.rarity="Exotic";
            if(id>=200&&id<250)e.rarity="Legendary";
        }
        S::ReconcileInstalledEquipment(v);
        return v;
    };
    for(uint32_t sigil:{77u,78u,0u}){
        auto v=base;add(v,"Nuly",api);
        GWL_EquipmentInstanceRow r{};
        auto& row=r.equipment.appearance.equipment;
        row.slot=GWL_EQUIP_WEAPON_A_MAIN;row.active={GWL_VALUE_KNOWN,1};row.state=GWL_SLOT_OCCUPIED;
        row.item_id={GWL_VALUE_KNOWN,101};row.upgrades[0]={GWL_VALUE_KNOWN,sigil};
        r.equipment.sockets.upgrades[0]=GWL_APPLICABLE;r.equipment.sockets.upgrades[1]=GWL_INAPPLICABLE;
        r.instance_group={GWL_VALUE_KNOWN,1};
        v=apply(v,snapshot({r}),{r});
        check(v,77,sigil==77?5:4,sigil==77?4:3,sigil==77?1:0,sigil==77?1:0,sigil==77?1:0);
        check(v,80,4,4,1,1);
        if(sigil==78)check(v,78,0,0,1,0,1);
    }
    auto empty=base;empty.inventory.rows.clear();
    const auto gear=[](uint32_t slot,uint32_t item,uint32_t tab,uint32_t group){
        GWL_EquipmentInstanceRow r{};
        auto& row=r.equipment.appearance.equipment;
        row.slot=slot;row.active={GWL_VALUE_KNOWN,tab==1?1u:0u};row.template_index=tab-1;
        row.state=item?GWL_SLOT_OCCUPIED:GWL_SLOT_EMPTY;
        if(item)row.item_id={GWL_VALUE_KNOWN,item};
        if(group)r.instance_group={GWL_VALUE_KNOWN,group};
        return r;
    };
    // Two disjoint sets of ascended weapons, three installed on each.
    // Keep the same qualified snapshot across physical API publications.
    std::vector<GWL_EquipmentInstanceRow> weapons;
    const auto weapon=[&](uint32_t tab,uint32_t slot,uint32_t id,int n){
        auto r=gear(slot,id,tab,static_cast<uint32_t>(weapons.size()+1));
        for(int i=0;i<3;++i){
            r.equipment.sockets.infusions[i]=i<n?GWL_APPLICABLE:GWL_INAPPLICABLE;
            if(i<n)r.equipment.appearance.equipment.infusions[i]={GWL_VALUE_KNOWN,80};
        }
        weapons.push_back(r);
    };
    weapon(1,GWL_EQUIP_WEAPON_A_MAIN,401,2);
    weapon(1,GWL_EQUIP_WEAPON_B_MAIN,402,1);
    weapon(2,GWL_EQUIP_WEAPON_A_MAIN,403,1);
    weapon(2,GWL_EQUIP_WEAPON_A_OFF,404,1);
    weapon(2,GWL_EQUIP_WEAPON_B_MAIN,402,1);
    auto six=snapshot(weapons);
    auto stock=empty;
    auto separate=loose;separate.slot.id=80;separate.slot.count=3;stock.inventory.rows.push_back(separate);
    for(int copies:{6,3,0}){
        auto view=stock;
        Json items=Json::array();
        if(copies==6){
            items.push_back({{"id",401},{"location","Equipped"},{"slot","WeaponA1"},{"infusions",{80,80}}});
            items.push_back({{"id",402},{"location","Equipped"},{"slot","WeaponB1"},{"infusions",{80}}});
        }
        if(copies)for(int id:{403,404,402})items.push_back({{"id",id},{"location","Armory"},{"infusions",{80}}});
        add(view,"Nuly",items);
        auto result=apply(view,six,weapons);
        check(result,80,9,6,6,6,6);
        assert(std::count_if(result.inventory.rows.begin(),result.inventory.rows.end(),
            [](const Row& r){return r.slot.physicalLiveSocket;})==6);
    }
    // Four Accuracy locations, three fixed sockets. The second aquatic
    // reference reuses a parent even though the template is different.
    const auto accuracy=[&](uint32_t tab,uint32_t slot,uint32_t id,uint32_t group,int index){
        auto r=gear(slot,id,tab,group);
        r.equipment.appearance.equipment.upgrades[index]={GWL_VALUE_KNOWN,77};
        r.equipment.sockets.upgrades[0]=r.equipment.sockets.upgrades[1]=GWL_APPLICABLE;
        r.equipment.appearance.equipment.upgrades[1-index]={GWL_VALUE_KNOWN,0};
        return r;
    };
    std::vector<GWL_EquipmentInstanceRow> sigils{
        accuracy(1,GWL_EQUIP_WEAPON_A_MAIN,401,1,0),
        accuracy(1,GWL_EQUIP_WEAPON_AQUATIC_A,402,2,0),
        accuracy(1,GWL_EQUIP_WEAPON_B_OFF,403,3,1),
        accuracy(2,GWL_EQUIP_WEAPON_AQUATIC_A,402,2,0)};
    auto sharedSigil=apply(empty,snapshot(sigils),sigils);
    check(sharedSigil,77,3,3,4,3,4);
    sigils.back().instance_group.value=4;
    auto distinct=apply(empty,snapshot(sigils),sigils);
    check(distinct,77,4,4,4,4,4);
    sigils.back().instance_group={};
    auto ambiguous=apply(empty,snapshot(sigils),sigils);
    check(ambiguous,77,3,3,4,3,4);
    // The same qualified physical socket can be referenced at two active
    // coordinates as well as several templates. A group is counted once.
    std::vector<GWL_EquipmentInstanceRow> repeatedActive{
        accuracy(1,GWL_EQUIP_WEAPON_A_MAIN,401,1,0),
        accuracy(1,GWL_EQUIP_WEAPON_B_MAIN,401,1,0)};
    auto repeated=apply(empty,snapshot(repeatedActive),repeatedActive);
    check(repeated,77,1,1,2,1,2);
    // A genuinely newer empty physical API scope is still independent
    // evidence. It must not be replaced by an older Live instance receipt.
    auto newerEmpty=empty;
    newerEmpty.inventory.states.push_back({"a","Equipment","Nuly","Ready",1300,1300,false,false,1300000000});
    auto preferredEmpty=apply(newerEmpty,six,weapons);
    check(preferredEmpty,80,0,0,6,0,6);
    newerEmpty.inventory.states.front().apiObservedUs=1299999999;
    auto stillLive=apply(newerEmpty,six,weapons);
    check(stillLive,80,6,6,6,6,6);
    // The same ownership transitions apply to every physical socket family.
    // Two templates can share one ordinary parent or contain two distinct
    // copies of the very same item definition. API retrieval may omit either.
    const auto transition=[&](uint32_t slot,uint32_t item,uint32_t component,bool infusion){
        std::vector<GWL_EquipmentInstanceRow> refs;
        for(uint32_t tab:{1u,2u}){
            auto r=gear(slot,item,tab,tab);
            auto& row=r.equipment.appearance.equipment;
            if(infusion){
                row.infusions[0]={GWL_VALUE_KNOWN,component};
                r.equipment.sockets.infusions[0]=GWL_APPLICABLE;
                r.equipment.sockets.infusions[1]=r.equipment.sockets.infusions[2]=GWL_INAPPLICABLE;
            }else{
                row.upgrades[0]={GWL_VALUE_KNOWN,component};
                r.equipment.sockets.upgrades[0]=GWL_APPLICABLE;
                r.equipment.sockets.upgrades[1]=GWL_INAPPLICABLE;
            }
            refs.push_back(r);
        }
        const auto history=snapshot(refs);
        const auto key=infusion?"infusions":"upgrades";
        for(int copies:{2,1,0}){
            auto view=empty;Json items=Json::array();
            if(copies)items.push_back({{"id",item},{"location","Equipped"},
                {"slot",Live::Configuration::EquipmentSlot(slot)},{key,{component}}});
            if(copies==2)items.push_back({{"id",item},{"location","Armory"},{key,{component}}});
            add(view,"Nuly",items);
            auto result=apply(view,history,refs);
            check(result,component,2,2,2,2,2);
            if(copies<2){
                auto same=refs;same.back().instance_group.value=1;
                auto reused=apply(view,history,same);check(reused,component,1,1,2,1,2);
            }
        }
        auto armory=empty;
        for(auto& slotRow:ParseArmory(Json::array({Json{{"id",component},{"count",1}}}),"a")){
            Row row;row.slot=slotRow;armory.inventory.rows.push_back(row);
        }
        auto reusable=apply(armory,history,refs);check(reusable,component,1,0,2,0,2);
    };
    transition(GWL_EQUIP_HELM,102,79,false);
    transition(GWL_EQUIP_WEAPON_A_MAIN,401,77,false);
    transition(GWL_EQUIP_RING_1,405,80,true);
    transition(GWL_EQUIP_AMULET,103,81,true);
    transition(GWL_EQUIP_ACCESSORY_1,406,82,false);
    // Nine installed copies, seventeen uses. Distinct parent groups are
    // deliberately insufficient evidence of distinct component ownership.
    auto nine=empty;
    Json equipped=Json::array();
    std::vector<GWL_EquipmentInstanceRow> all;
    const auto equipInfusions=[&](uint32_t tab,uint32_t slot,int count){
        const auto id=200+slot;
        auto r=gear(slot,id,tab,static_cast<uint32_t>(all.size()+1));
        for(int i=0;i<3;++i){
            r.equipment.sockets.infusions[i]=i<count?GWL_APPLICABLE:GWL_INAPPLICABLE;
            if(i<count)r.equipment.appearance.equipment.infusions[i]={GWL_VALUE_KNOWN,80};
        }
        all.push_back(r);
        if(tab==1)equipped.push_back({{"id",id},{"location",slot==GWL_EQUIP_BACK?"EquippedFromLegendaryArmory":"Equipped"},
            {"slot",Live::Configuration::EquipmentSlot(slot)},{"infusions",std::vector<int>(count,80)}});
    };
    for(int tab=1;tab<=2;++tab){
        equipInfusions(tab,GWL_EQUIP_BACK,2);equipInfusions(tab,GWL_EQUIP_HELM,1);
        equipInfusions(tab,GWL_EQUIP_LEGGINGS,1);
        equipInfusions(tab,tab==1?GWL_EQUIP_COAT:GWL_EQUIP_ACCESSORY_1,1);
        equipInfusions(tab,tab==1?GWL_EQUIP_GLOVES:GWL_EQUIP_ACCESSORY_2,1);
        equipInfusions(tab,tab==1?GWL_EQUIP_RING_2:GWL_EQUIP_RING_1,tab==1?3:2);
    }
    add(nine,"Nuly",equipped);
    auto shared=snapshot(all);
    auto mixed=apply(nine,shared,all);
    check(mixed,80,9,9,17,9,17);
    // Same physical parent across two templates, plus an independent one.
    auto rune=gear(GWL_EQUIP_HELM,102,1,1);
    rune.equipment.appearance.equipment.upgrades[0]={GWL_VALUE_KNOWN,79};
    rune.equipment.sockets.upgrades[0]=GWL_APPLICABLE;rune.equipment.sockets.upgrades[1]=GWL_INAPPLICABLE;
    auto second=rune;second.equipment.appearance.equipment.slot=GWL_EQUIP_COAT;
    second.equipment.appearance.equipment.item_id.value=202;second.instance_group.value=2;
    auto reused=rune;reused.equipment.appearance.equipment.active.value=0;reused.equipment.appearance.equipment.template_index=1;
    std::vector<GWL_EquipmentInstanceRow> runes{rune,second,reused};
    auto armor=empty;
    add(armor,"Nuly",Json::parse(R"([{"id":102,"slot":"Helm","location":"Equipped","upgrades":[79]},{"id":202,"slot":"Coat","location":"Equipped","upgrades":[79]}])"));
    auto two=apply(armor,snapshot(runes),runes);check(two,79,2,2,3,2,3);
    rune.instance_group={};rune.equipment.appearance.equipment.upgrades[0].value=0;
    auto cleared=apply(armor,snapshot({rune}),{rune});check(cleared,79,1,1,1,1);
    auto amulet=gear(GWL_EQUIP_AMULET,103,1,0);
    amulet.equipment.appearance.equipment.infusions[0]={GWL_VALUE_KNOWN,81};
    amulet.equipment.sockets.infusions[0]=GWL_APPLICABLE;
    for(int i=1;i<3;++i)amulet.equipment.sockets.infusions[i]=GWL_INAPPLICABLE;
    auto trinket=empty;
    add(trinket,"Nuly",Json::parse(R"([{"id":103,"slot":"Amulet","location":"Equipped","infusions":[81]}])"));
    auto enriched=apply(trinket,snapshot({amulet}),{amulet});check(enriched,81,1,1,1,1,1);
    amulet.equipment.appearance.equipment.infusions[0].value=0;
    auto removed=apply(trinket,snapshot({amulet}),{amulet});check(removed,81,0,0,0);
    auto stale=empty;add(stale,"Nuly",api);
    for(auto id:{0u,999u}){
        auto changed=gear(GWL_EQUIP_WEAPON_A_MAIN,id,1,0);
        auto replacement=apply(stale,snapshot({changed}),{changed});
        check(replacement,77,0,0,0);check(replacement,80,0,0,0);
    }
    auto unknown=gear(GWL_EQUIP_WEAPON_A_MAIN,101,1,0);
    unknown.equipment.sockets.upgrades[0]=GWL_APPLICABLE;
    auto partial=apply(stale,snapshot({unknown}),{unknown});
    check(partial,77,1,1,1,1);check(partial,80,1,1,1,1);
    // A new API publication and an inactive character reuse the same
    // independently admitted browsing snapshot without renewing it.
    unknown.equipment.appearance.equipment.upgrades[0]={GWL_VALUE_KNOWN,0};
    unknown.equipment.sockets.upgrades[1]=GWL_INAPPLICABLE;
    auto history=snapshot({unknown});
    auto newer=empty;add(newer,"Nuly",api);
    for(auto& row:newer.inventory.rows)row.captured=200;
    auto refreshed=apply(newer,history,{unknown});check(refreshed,77,0,0,0);
    auto preferredApi=newer;
    for(auto& row:preferredApi.inventory.rows)row.apiObservedUs=1300000000;
    auto retainedApi=apply(preferredApi,history,{unknown});
    check(retainedApi,77,1,1,1,1); // exact shared precedence boundary
    for(auto& row:preferredApi.inventory.rows)row.apiObservedUs=1299999999;
    auto preferredLive=apply(preferredApi,history,{unknown});
    check(preferredLive,77,0,0,0);
    assert(history.Project("Warrior",[](uint32_t){return std::string{};}).equipmentStamp==100000000);
    auto other=newer;++other.bindings["a"]["Nuly"].revision;
    auto unrelated=apply(other,history,{unknown});assert(unrelated.displayEquipmentReferences.empty());
    // Reopen the real private cache after two API publications. Only a
    // session-qualified receipt may select the independently stored fields.
    {
        TestSupport::ScratchDirectory scratch("ae-installed");
        const auto root=scratch.path("data");
        const Storage::Paths paths(root);
        std::filesystem::create_directories(paths.CacheDirectory());
        address.binding.evidence={"2021-02-03T04:05:06Z","Warrior","Human"};
        empty.bindings["a"]["Nuly"]=address.binding;
        {
            Cache::AccountCacheConnection db(paths.AccountCache().u8string(),Database::Connection::OpenMode::Create);
            db.Exec("INSERT INTO cache_character_identity_state VALUES('a',3);"
                "INSERT INTO cache_character_bindings VALUES('a','Nuly',17,'2021-02-03T04:05:06Z','Warrior','Human',3);");
        }
        const auto physical=ParseEquipment(Json{{"equipment",equipped}},"a","Nuly");
        assert(Record(root,{"a","Equipment","Nuly","Ready",90,90},&physical));
        std::vector<P::Field> fields;
        for(const auto& entry:shared.rows)fields.push_back(entry.field);
        const auto receipt=Cache::LiveConfigurationStore::CaptureFields(root,address,100000000,fields,[]{return true;});
        assert(receipt.fields.size()==fields.size());
        P::BrowsingHistory admitted;admitted.Observe(receipt,100000000);
        Live::RuntimeHost::RetainedConfigurationObservation retained;
        retained.address=address;
        retained.bodies=std::make_shared<const P::BrowsingBodies>(admitted.Project("Warrior",[](uint32_t){return std::string{};}));
        CharacterActivity::Tracker activity;
        activity.FenceBindings("a",{{"Nuly",address.binding}});
        activity.ObserveBound(address,34,true,95);activity.Finish(110);
        assert(retained.Eligible(address,activity.InactiveLiveSession({"a","Nuly"},address.binding)));
        assert(!retained.Eligible(address,120));
        for(int stamp:{120,180}){
            assert(Record(root,{"a","Equipment","Nuly","Ready",stamp,stamp},&physical));
            auto disk=empty;disk.inventory=ReadPrivate(root);
            assert(!disk.inventory.privateReadFailed);
            {
                Cache::AccountCacheConnection db(paths.AccountCache().u8string(),Database::Connection::OpenMode::Existing);
                const auto stored=Cache::LiveConfigurationStore::Read(db,address);
                assert(!stored.empty()&&std::all_of(stored.begin(),stored.end(),[](const auto& entry){return entry.observedUs==100000000;}));
            }
            auto restored=apply(disk,admitted,all);check(restored,80,9,9,17,9,17);
            if(stamp!=180)continue;
            const auto unlock=ParseArmory(Json::array({Json{{"id",80},{"count",6}}}),"a");
            assert(Record(root,{"a","Legendary Armory","","Ready",stamp,stamp},&unlock));
            disk.inventory=ReadPrivate(root);EnrichProjection(disk.inventory,{});
            auto reusable=apply(disk,admitted,all);check(reusable,80,6,0,17,0,17);
        }
    }
}
}
