#pragma once
struct SocketCatalog {
    struct Item {uint32_t id;int verified_at=1;std::string type;nlohmann::json details;};
    struct Skin {
        uint32_t id;std::string type,subtype,weight_class;
        struct Geometry {std::array<int,4> For(const std::string&,const std::string&)const{return {};}} dye_geometry;
    };
    struct Definition {uint32_t id;};
    static std::optional<Item> GetItemInfo(uint32_t id){
        using J=nlohmann::json;
        if(id==100)return Item{id,1,"Weapon",{{"type","Trident"},{"infusion_slots",J::array()}}};
        if(id==101)return Item{id,1,"Weapon",{{"type","Sword"},{"infusion_slots",J::array({J::object()})}}};
        if(id==102)return Item{id,1,"Armor",{{"type","Helm"},{"weight_class","Light"},{"infusion_slots",J::array({J::object()})}}};
        if(id==103)return Item{id,1,"Trinket",{{"type","Amulet"},{"infusion_slots",J::array({J{{"flags",J::array({"Enrichment"})}}})}}};
        if(id==77||id==78)return Item{id,1,"UpgradeComponent",{{"type","Sigil"}}};
        if(id==79)return Item{id,1,"UpgradeComponent",{{"type","Rune"}}};
        if(id==80)return Item{id,1,"UpgradeComponent",{{"type","Infusion"}}};
        if(id==81)return Item{id,1,"UpgradeComponent",{{"type","Enrichment"}}};
        return {};
    }
    static std::optional<Skin> GetSkinInfo(uint32_t){return {};}
    static std::optional<Definition> GetItemStatInfo(uint32_t){return {};}
    struct Dye {int id;};
    static std::optional<Dye> GetDyeColor(int){return {};}
    static std::string UpgradeKind(const Item& item){return item.details.value("type",std::string{});}
};
