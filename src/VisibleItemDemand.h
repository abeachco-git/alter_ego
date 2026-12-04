#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace AlterEgo {
// A view-local batch of exact item identities. Cache lookups remain pure;
// only actually submitted visible rows with missing definitions add demand.
class VisibleItemDemand {
    std::vector<uint32_t> ids_;
public:
    void Observe(uint32_t id,bool visible,bool hasDefinition) {
        if(id&&visible&&!hasDefinition&&std::find(ids_.begin(),ids_.end(),id)==ids_.end())
            ids_.push_back(id);
    }
    const std::vector<uint32_t>& Ids() const {return ids_;}
};
}
