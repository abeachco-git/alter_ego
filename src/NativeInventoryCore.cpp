#include "NativeInventoryCore.h"

namespace AlterEgo::NativeInventory {
Binding ParseBinding(const Json& j,bool reportsBinding) {
    if(j.contains("binding")) {
        if(!j.at("binding").is_string())return Binding::Unknown;
        const auto b=j.at("binding").get<std::string>();
        if(b=="Account")return Binding::Account;
        if(b=="Character")return Binding::Character;
        return Binding::Unknown;
    }
    return reportsBinding?Binding::Unbound:Binding::Unknown;
}

Slot ParseSlot(const Json& row,const std::string& account,const std::string& scope,
                     const std::string& character,const std::string& position,bool reportsBinding) {
    if(!row.is_object()||account.empty()||position.empty())throw std::runtime_error("Invalid inventory slot");
    Slot s; s.account=account;s.scope=scope;s.character=character;s.position=position;
    if(scope=="Materials"){
        namespace Source=Cache::PrivateObservations;
        if(!row.contains("id"))throw std::runtime_error("Invalid material item ID");
        try{s.id=static_cast<uint32_t>(Source::Id(row.at("id")));}
        catch(const std::runtime_error&){throw std::runtime_error("Invalid material item ID");}
        if(!s.id)throw std::runtime_error("Invalid material item ID");
        if(!row.contains("count"))throw std::runtime_error("Invalid material quantity");
        try{s.count=Source::Number(row.at("count"));}
        catch(const std::runtime_error&){throw std::runtime_error("Invalid material quantity");}
    }else{
        s.id=ItemId(row.at("id"));
        s.count=Cache::PrivateObservations::Number(row.at("count"));
    }
    s.binding=ParseBinding(row,reportsBinding);
    s.boundTo=row.value("bound_to",std::string{});
    if(row.contains("stats")&&!row.at("stats").is_null())s.stat=ItemId(row.at("stats").at("id"));
    if(row.contains("charges"))s.charges=Cache::PrivateObservations::Number(row.at("charges"));
    for(const auto* kind:{"upgrades","infusions"})if(row.contains(kind)){
        const auto& values=row.at(kind);
        if(!values.is_array())throw std::runtime_error("Invalid socket list");
        auto& dest=std::string(kind)=="upgrades"?s.upgrades:s.infusions;
        for(const auto& id:values)dest.push_back(ItemId(id));
    }
    if(scope=="Bank"||scope=="Shared inventory"||scope=="Bags"){
        namespace Source=Cache::PrivateObservations;
        Source::ItemAppearance(s.sourceDetails,0,0,row);
        // The UI projection normalizes these fields; retain exact optional
        // binding strings, explicit empty socket lists and reported charges.
        if(row.contains("binding")&&(row.at("binding").is_string()||row.at("binding").is_null()))
            Source::EquipmentField(s.sourceDetails,0,0,row,"binding","text");
        Source::EquipmentField(s.sourceDetails,0,0,row,"bound_to","text");
        Source::EquipmentField(s.sourceDetails,0,0,row,"charges","number");
        Source::EquipmentList(s.sourceDetails,0,0,row,"upgrades");
        Source::EquipmentList(s.sourceDetails,0,0,row,"infusions");
    }
    if(scope=="Materials"){
        // Category is presentation metadata, not semantic balance identity.
        // Preserve valid zero/null/category observations; malformed optional
        // category evidence cannot invalidate a known item and quantity.
        try{Cache::PrivateObservations::EquipmentField(s.sourceDetails,0,0,row,"category","id");}
        catch(const std::runtime_error&){}
    }
    return s;
}

void AppendStorageSockets(std::vector<Slot>& out,const Slot& parent){
    if(parent.scope!="Bank"&&parent.scope!="Shared inventory"&&parent.scope!="Bags")return;
    for(int kind=0;kind<2;++kind){
        const auto& ids=kind?parent.infusions:parent.upgrades;
        for(size_t i=0;i<ids.size();++i)
            out.push_back(InstalledSlot(parent,ids[i],parent.count,
                std::to_string(kind)+"-"+std::to_string(i)+"/"+parent.position));
    }
}

std::vector<Slot> ParseArray(const Json& j,const std::string& account,const std::string& scope,
                                  const std::string& character,const std::string& prefix,
                                  bool reportsBinding) {
    if(!j.is_array()||j.size()>UINT32_MAX||account.empty())throw std::runtime_error("Invalid inventory array");
    std::vector<Slot> out;size_t i=0;
    for(const auto& row:j){const auto pos=prefix+std::to_string(i++);
        if(row.is_null()){
            // Non-positional API arrays historically skip null entries.
            if(PositionalSource(scope)){
                Slot empty;empty.account=account;empty.scope=scope;empty.character=character;empty.position=pos;
                out.push_back(std::move(empty)); // ID zero is an in-memory null marker, never an item ID.
            }
            continue;
        }
        auto s=ParseSlot(row,account,scope,character,pos,reportsBinding);
        // Retain repeated ArenaNet material IDs at their reported positions.
        if(s.count)AppendStorageSockets(out,s);
        if(s.count||PositionalSource(scope)||scope=="Materials"||scope=="Legendary Armory")
            out.push_back(std::move(s));
    }
    return out;
}

BagSnapshot ParseBags(const Json& j,const std::string& account,const std::string& character){
    const auto& bags=j.at("bags");if(!bags.is_array()||bags.size()>UINT32_MAX||account.empty()||character.empty())throw std::runtime_error("Invalid bags");
    BagSnapshot out;
    for(const auto& bag:bags){
        BagContainer container;container.position=static_cast<uint32_t>(out.containers.size());
        if(!bag.is_null()){
            if(!bag.is_object())throw std::runtime_error("Invalid bag container");
            container.item=ItemId(bag.at("id"));
            const auto& inventory=bag.at("inventory");
            if(!inventory.is_array())throw std::runtime_error("Invalid bag contents");
            if(bag.contains("size")&&!bag.at("size").is_null()){
                container.capacity=ItemId(bag.at("size"));
                if(*container.capacity!=inventory.size())throw std::runtime_error("Incomplete bag contents");
            }
            auto rows=ParseArray(inventory,account,"Bags",character,std::to_string(container.position)+"/");
            out.slots.insert(out.slots.end(),rows.begin(),rows.end());
        }
        out.containers.push_back(container);
    }
    return out;
}

void AddSocketCount(SocketCounts& counts,uint32_t id,int64_t count){
    auto& n=counts[id];
    if(count<0||count>std::numeric_limits<int64_t>::max()-n)throw std::runtime_error("Socket count overflow");
    n+=count;
}

SocketCounts SocketObservations(const Slot& parent){
    SocketCounts counts;
    for(auto id:parent.upgrades)AddSocketCount(counts,id,parent.count);
    for(auto id:parent.infusions)AddSocketCount(counts,id,parent.count);
    return counts;
}

std::vector<Slot> ParseEquipment(const Json& j,const std::string& account,const std::string& character){
    const auto& equipment=j.at("equipment");
    if(!equipment.is_array())throw std::runtime_error("Invalid equipment response");
    std::vector<Slot> out;size_t i=0;
    SocketCounts ordinary,standalone,activeLegendary,unqualified,attributed;
    std::vector<Slot> activeSockets;
    std::map<uint32_t,SocketCounts> legendaryTabs;
    for(const auto& raw:equipment){
        if(!raw.is_object())throw std::runtime_error("Invalid equipment row");
        const auto location=raw.value("location",std::string{});
        const bool legendary=location=="LegendaryArmory"||location=="EquippedFromLegendaryArmory";
        const auto slot=raw.value("slot",std::string{});
        const bool tool=slot=="Sickle"||slot=="Axe"||slot=="Pick"||slot=="FishingRod"||slot=="FishingLure"||slot=="FishingBait";
        // Some character-wide tools omit the location field. For ordinary
        // gear an unknown location cannot establish physical ownership.
        if(!legendary&&location!="Equipped"&&location!="Armory"&&!(tool&&location.empty()))
            throw std::runtime_error("Unknown physical equipment location");
        auto row=raw;
        // An explicit count on a non-legendary slotless record is stock
        // evidence; a legendary parent unlock count is not socket multiplicity.
        if(legendary||!slot.empty()||!row.contains("count"))row["count"]=1;
        const auto pos=std::to_string(i++)+"/"+(slot.empty()?location:slot);
        auto parsed=ParseSlot(row,account,"Equipment",character,pos,true);
        if(!parsed.count)continue;
        const auto counts=SocketObservations(parsed);
        if(legendary){
            std::set<uint32_t> tabs;
            if(raw.contains("tabs")){
                const auto& list=raw.at("tabs");
                if(!list.is_array())throw std::runtime_error("Invalid equipment tabs");
                for(const auto& tab:list)tabs.insert(ItemId(tab));
            }
            if(location=="EquippedFromLegendaryArmory"){
                for(const auto& [id,n]:counts)AddSocketCount(activeLegendary,id,n);
                // Keep the existing cross-template pool calculation. Split
                // only independently located contributions out of its result.
                if(!slot.empty())for(int kind=0;kind<2;++kind){
                    const auto& ids=kind?parsed.infusions:parsed.upgrades;
                    for(size_t index=0;index<ids.size();++index){
                        auto part=InstalledSlot(parsed,ids[index],1,"active/"+std::to_string(parsed.id)+"/"+
                            std::to_string(kind)+"/"+std::to_string(index)+"/"+pos);
                        activeSockets.push_back(std::move(part));
                        AddSocketCount(attributed,ids[index],1);
                    }
                }
                continue;
            }
            if(tabs.empty()){
                // No template identity: a single row is evidence, but rows
                // cannot safely be presumed to be simultaneous.
                for(const auto& [id,n]:counts)unqualified[id]=std::max(unqualified[id],n);
            }else for(auto tab:tabs)for(const auto& [id,n]:counts)
                AddSocketCount(legendaryTabs[tab],id,n);
            continue;
        }
        for(const auto& [id,n]:counts)AddSocketCount(ordinary,id,n);
        if(location=="Armory"&&slot.empty())AddSocketCount(standalone,parsed.id,parsed.count);
        out.push_back(std::move(parsed));
    }
    for(const auto& [tab,counts]:legendaryTabs){
        (void)tab;
        for(const auto& [id,n]:counts)unqualified[id]=std::max(unqualified[id],n);
    }
    for(const auto& [id,n]:unqualified){
        // Inactive legendary configurations may refer to upgrades already
        // represented in active gear or standalone Armory stacks. Never let
        // that ambiguity reduce the independently observed physical counts.
        const auto active=activeLegendary[id];
        const auto remaining=n>active?n-active:0;
        const auto separate=standalone[id];
        if(remaining>separate)AddSocketCount(ordinary,id,remaining-separate);
    }
    for(const auto& [id,n]:activeLegendary)AddSocketCount(ordinary,id,n-attributed[id]);
    out.insert(out.end(),activeSockets.begin(),activeSockets.end());
    Slot parent;parent.account=account;parent.scope="Equipment";parent.character=character;
    for(const auto& [id,n]:ordinary){
        if(n>0)out.push_back(InstalledSlot(parent,id,n,"equipment/"+std::to_string(id)));
    }
    return out;
}

std::vector<Slot> ParseArmory(const Json& j,const std::string& account){
    auto rows=ParseArray(j,account,"Legendary Armory",{},{},false);
    std::set<uint32_t> seen;
    for(auto& row:rows){if(!seen.insert(row.id).second)throw std::runtime_error("Duplicate armory ID");row.binding=Binding::Account;}
    return rows;
}

int64_t Nonnegative(const Json& j){
    return Cache::PrivateObservations::Number(j);
}

std::vector<CurrencyBalance> ParseWallet(const Json& j){
    if(!j.is_array())throw std::runtime_error("Invalid wallet");
    std::vector<CurrencyBalance> out;std::set<uint32_t> seen;
    for(const auto& r:j){auto id=ItemId(r.at("id"));if(!seen.insert(id).second)throw std::runtime_error("Duplicate currency");out.push_back({id,Nonnegative(r.at("value"))});}
    return out;
}

std::optional<DeliveryCoins> ParseDeliveryCoins(const Json& raw,int64_t stamp){
    if(!raw.is_object()||stamp<=0)throw std::runtime_error("Invalid delivery observation");
    if(!raw.contains("coins"))return std::nullopt;
    DeliveryCoins out{stamp,{}};
    if(!raw.at("coins").is_null())out.value=Nonnegative(raw.at("coins"));
    return out;
}

GuildStock ParseGuild(const Json& j,const std::string& guid){
    if(!j.is_array()||j.size()>UINT32_MAX||guid.empty())throw std::runtime_error("Invalid guild stash");
    GuildStock out;std::set<std::string> sections;int64_t totalCoins=0;
    for(const auto& r:j){
        auto section=std::to_string(ItemId(r.at("upgrade_id")));
        if(!sections.insert(section).second)throw std::runtime_error("Duplicate stash section");
        const auto& inv=r.at("inventory");
        if(!inv.is_array()||Nonnegative(r.at("size"))!=static_cast<int64_t>(inv.size()))throw std::runtime_error("Incomplete stash");
        auto slots=ParseArray(inv,guid,"Guild bank",{},section+"/",false);
        out.slots.insert(out.slots.end(),slots.begin(),slots.end());
        const auto coins=Nonnegative(r.at("coins"));
        if(coins>std::numeric_limits<int64_t>::max()-totalCoins)throw std::runtime_error("Guild coin total overflow");
        totalCoins+=coins;
        out.sections.push_back({section,Nonnegative(r.at("size")),coins});
    }
    return out;
}
} // namespace AlterEgo::NativeInventory
