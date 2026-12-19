#include "../src/ChatLink.h"
#include "../src/WhisperSelfValidation.h"
#include "../src/CatalogLinkSearch.h"
#include <cassert>
int case_chat_link_entities(int, char**) {
    using namespace AlterEgo;
    assert(ChatLink::EncodeEntity(LINK_SKILL,5491)=="[&BnMVAAA=]");
    assert(ChatLink::EncodeEntity(LINK_TRAIT,743)=="[&B+cCAAA=]");
    assert(ChatLink::EncodeEntity(LINK_OUTFIT,4)=="[&CwQAAAA=]");
    assert(ChatLink::EncodeEntity(LINK_RECIPE,2)=="[&CQIAAAA=]");
    assert(ChatLink::DetectType(ChatLink::EncodeEntity(LINK_MAP,123))==LINK_MAP);
    assert(ChatLink::DetectType(ChatLink::EncodeEntity(LINK_SKIN,123))==LINK_SKIN);
    for(auto type:{LINK_ITEM,LINK_SKILL,LINK_TRAIT,LINK_SKIN,LINK_MAP,LINK_RECIPE,LINK_OUTFIT}){
        assert(ChatLink::EncodeEntity(type,0).empty());
        assert(ChatLink::EncodeEntity(type,0x1000000u).empty());
        assert(!ChatLink::EncodeEntity(type,0xFFFFFFu).empty());
    }
    for(auto type:{LINK_ACHIEVEMENT,LINK_BUILD,LINK_WARDROBE_TMPL,LINK_USER,LINK_COIN})
        assert(ChatLink::EncodeEntity(type,1).empty());
    assert(ChatLink::EncodeEntity(LINK_SKILL,1,2).empty());
    assert(ChatLink::EncodeEntity(LINK_ITEM,1,0x1000000u).empty());
    assert(ChatLink::EncodeEntity(LINK_ITEM,1,0,0x1000000u).empty());
    DecodedItemLink item;
    assert(ChatLink::DecodeItem(ChatLink::EncodeEntity(LINK_ITEM,12345,55,67,89),item));
    assert(item.item_id==12345&&item.skin_id==55&&item.upgrade1_id==67&&item.upgrade2_id==89);
    auto skin=Search::ParseCatalogLink("  [&ChQPAAA=]  ");
    assert(skin.active&&skin.type==LINK_SKIN&&skin.id==3860);
    assert(skin.Matches(LINK_SKIN,3860)&&!skin.Matches(LINK_ITEM,3860));
    assert(Search::ParseCatalogLink("[&ChQPAAA]").id==3860);
    assert(Search::ParseCatalogLink("[&Chqpaaa=]").id!=3860);
    const auto itemQuery=Search::ParseCatalogLink(ChatLink::EncodeEntity(LINK_ITEM,3860,55,67,89));
    assert(itemQuery.active&&itemQuery.Matches(LINK_ITEM,3860)&&!itemQuery.Matches(LINK_SKIN,3860));
    assert(!itemQuery.Matches(LINK_ITEM,55)&&!itemQuery.Matches(LINK_ITEM,67));
    for(const auto& invalid:std::vector<std::string>{"[&", "[&???]", "[&ChQPAA=]", "[&ChQPAAA=] extra",
        "before [&ChQPAAA=]", "[&ChQPAAA=][&ChQPAAA=]", "[&CgAAAAA=]", "[&ChQPAAE=]",
        ChatLink::EncodeEntity(LINK_SKILL,3860)}){
        const auto q=Search::ParseCatalogLink(invalid);
        assert(q.active&&!q.id&&!q.Matches(LINK_ITEM,3860)&&!q.Matches(LINK_SKIN,3860));
    }
    assert(!Search::ParseCatalogLink("Short Bow").active);
    const auto waypoint=ChatLink::EncodeEntity(LINK_MAP,123);
    assert(WhisperSelfRecipientCommand("My Character",waypoint)=="/tell My Character");
    assert(WhisperSelfRecipientCommand("Jos\xc3\xa9",waypoint)=="/tell Jos\xc3\xa9");
    for(const auto* name:{""," "," My Character","My Character ","My\nCharacter","My/Character","My,Character","My1Character"})
        assert(WhisperSelfRecipientCommand(name,waypoint).empty());
    for(const auto& bad:std::vector<std::string>{"","[&???]","[&AAAA]","[&/wAA]","[&AAAA]\n","prefix "+waypoint,
        waypoint+" suffix",waypoint+waypoint,"[&"+std::string(201,'A')+"]"})
        assert(WhisperSelfRecipientCommand("My Character",bad).empty());
    return 0;
}
