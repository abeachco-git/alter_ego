#pragma once
#include "AdditionalCatalogCore.h"
#include "PublicCacheSchema.h"
namespace AlterEgo::AdditionalCatalog {
struct Snapshot{int64_t stamp=0;std::vector<Definition> definitions;};
inline int64_t Stamp(Database::Connection& db,const std::string& d){
    (void)Fields(d);auto q=db.Prepare("SELECT observed_us FROM public_additional_snapshots WHERE dataset=?");q.Bind(1,d);return q.Step()?q.Integer(0):0;
}
// Caller owns transaction and shared public repository serialization.
inline bool Store(Database::Connection& db,const std::string& d,const Json& index,const Json& rows,int64_t stamp){
    if(stamp<=0)throw std::runtime_error("Invalid catalog timestamp");
    auto defs=ProjectCatalog(d,index,rows);if(Stamp(db,d)>=stamp)return false;
    auto erase=db.Prepare("DELETE FROM public_additional_snapshots WHERE dataset=?");erase.Bind(1,d);erase.Execute();
    auto mark=db.Prepare("INSERT INTO public_additional_snapshots VALUES(?,?)");mark.Bind(1,d);mark.Bind(2,stamp);mark.Execute();
    auto def=db.Prepare("INSERT INTO public_additional_definitions VALUES(?,?)"),value=db.Prepare("INSERT INTO public_additional_values VALUES(?,?,?,?,?,?,?,?)");
    for(const auto& item:defs){def.Bind(1,d);def.Bind(2,item.id);def.Execute();def.Reset();
        for(const auto& v:item.values){value.Bind(1,d);value.Bind(2,item.id);value.Bind(3,v.field);value.Bind(4,v.ordinal);value.Bind(5,v.kind);
            if(v.number)value.Bind(6,*v.number);else value.BindNull(6);if(v.text)value.Bind(7,*v.text);else value.BindNull(7);value.Bind(8,v.mask);value.Execute();value.Reset();}
    }return true;
}
inline Snapshot Read(Database::Connection& db,const std::string& d){
    Snapshot out;out.stamp=Stamp(db,d);
    auto q=db.Prepare("SELECT id FROM public_additional_definitions WHERE dataset=? ORDER BY id");q.Bind(1,d);
    auto v=db.Prepare("SELECT id,field,ordinal,kind,number_value,text_value,present_mask FROM public_additional_values WHERE dataset=? ORDER BY id,field,ordinal");v.Bind(1,d);
    bool has=v.Step();while(q.Step()){
        Definition def{q.Text(0),{}};
        while(has&&v.Text(0)==def.id){Value field{v.Text(1),v.Integer(2),v.Text(3),{},{},v.Integer(6)};
            if(!v.IsNull(4))field.number=v.Integer(4);
            if(!v.IsNull(5))field.text=v.Text(5);
            def.values.push_back(std::move(field));has=v.Step();if(def.values.size()>20000)throw std::runtime_error("Stored catalog row too large");}
        (void)Decode(d,def);out.definitions.push_back(std::move(def));if(out.definitions.size()>250000)throw std::runtime_error("Stored catalog too large");
    }
    if(has||(!out.stamp&&!out.definitions.empty())||(out.stamp&&out.definitions.empty()))throw std::runtime_error("Invalid stored catalog coverage");
    return out;
}
inline void Verify(Database::Connection& db,const std::string& d,const Json& index,int64_t stamp){
    auto expected=Index(d,index);auto observed=Read(db,d);
    if(observed.stamp!=stamp)throw std::runtime_error("Unexpected catalog watermark");
    for(const auto& def:observed.definitions)if(!expected.erase(def.id))throw std::runtime_error("Unexpected catalog identity");
    if(!expected.empty())throw std::runtime_error("Missing catalog identity");
}
}
