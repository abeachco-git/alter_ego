#pragma once
#include "StatisticsMosaic.h"
#include "SettingsStore.h"

namespace AlterEgo::StatisticsDashboard {
inline constexpr const char* MosaicPreferenceKey="statistics_grid_layout_v1";
inline constexpr const char* TableColumnsPreferenceKey="statistics_table_columns_v1";
// The exact same bounded decoder is used at startup, backup restore and
// in the native SettingsStore restart qualification.
inline Preferences ReadPreferences(const Settings::Json& j){
    auto integer=[&](const char* key,int fallback){
        if(!j.contains(key))return fallback;
        try{Settings::ValidateValue('i',j.at(key));return j.at(key).get<int>();}
        catch(...){return fallback;}
    };
    std::vector<uint32_t> order;const bool legacy=!j.contains("statistics_card_order");
    if(!legacy&&j.at("statistics_card_order").is_array()){
        try{
            for(const auto& value:j.at("statistics_card_order"))Settings::ValidateValue('u',value);
            order=j.at("statistics_card_order").get<std::vector<uint32_t>>();
        }catch(...){}
    }
    auto p=Preferences::Restore(order,integer("statistics_expanded",Statistics::AllSections),
        integer("statistics_card_hidden",0),integer("statistics_card_full",0),legacy);
    if(j.contains(MosaicPreferenceKey)){
        try{
            const auto& raw=j.at(MosaicPreferenceKey);
            if(!raw.is_array()||raw.size()>2+G::MaxColumns*(4+10*DefaultOrder.size()))
                throw std::runtime_error("Invalid mosaic sequence");
            for(const auto& value:raw)Settings::ValidateValue('u',value);
            p.mosaic=raw.get<std::vector<uint32_t>>();
        }catch(...){p.mosaic=std::vector<uint32_t>{};p.mosaicOpaque=true;}
    }
    if(j.contains(TableColumnsPreferenceKey)){
        try{
            const auto& raw=j.at(TableColumnsPreferenceKey);
            if(!raw.is_array()||raw.size()!=DefaultTableColumns.size())throw std::runtime_error("Invalid table order");
            for(const auto& table:raw){
                if(!table.is_array()||table.size()!=TableColumnOrder{}.size())throw std::runtime_error("Invalid table columns");
                for(const auto& value:table)Settings::ValidateValue('u',value);
            }
            auto orders=raw.get<TableColumnOrders>();
            if(!ValidTableColumns(orders))throw std::runtime_error("Invalid table order identities");
            p.tableColumns=orders;
        }catch(...){p.tableColumnsOpaque=true;}
    }
    return p;
}
inline void WritePreferences(Settings::Json& j,const Preferences& p){
    j["statistics_expanded"]=p.expanded;j["statistics_card_order"]=p.order;
    j["statistics_card_hidden"]=p.hidden;j["statistics_card_full"]=p.full;
    if(p.mosaic&&!p.mosaicOpaque)j[MosaicPreferenceKey]=*p.mosaic;
    else j.erase(MosaicPreferenceKey);
    if(!p.tableColumnsOpaque)j[TableColumnsPreferenceKey]=p.tableColumns;
    else j.erase(TableColumnsPreferenceKey);
}
} // namespace AlterEgo::StatisticsDashboard
