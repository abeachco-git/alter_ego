#pragma once
#include "Database.h"
#include "ItemBindingCore.h"

namespace AlterEgo::Cache::ItemBindingStore {
// The first column is the exact parent receipt timestamp. NULL denotes
// legacy/no extension; NULL predicates and policies are not false or zero.
inline std::optional<ItemBinding::Facts> Read(Database::Statement& q,int column){
    if(q.IsNull(column))return {};
    ItemBinding::Facts out;
    if(!q.IsNull(column+1))out.accountBound=q.Integer(column+1)!=0;
    if(!q.IsNull(column+2))out.characterBound=q.Integer(column+2)!=0;
    if(!q.IsNull(column+3))out.acquirePolicy=static_cast<uint32_t>(q.Integer(column+3));
    if(!q.IsNull(column+4))out.usePolicy=static_cast<uint32_t>(q.Integer(column+4));
    if(!q.IsNull(column+5))out.owner=q.Text(column+5);
    if(!ItemBinding::Valid(out))throw std::runtime_error("Invalid retained instance binding");
    return out;
}
inline void Bind(Database::Statement& q,int first,const ItemBinding::Facts& f){
    const auto number=[&](int i,const auto& value){
        if(value)q.Bind(i,static_cast<int64_t>(*value));else q.BindNull(i);
    };
    number(first,f.accountBound);number(first+1,f.characterBound);
    number(first+2,f.acquirePolicy);number(first+3,f.usePolicy);
    if(f.owner)q.Bind(first+4,*f.owner);else q.BindNull(first+4);
}
}
