#include "ScratchDirectory.h"
#include "../src/FashionLibrary.h"
#include "../src/FashionBrowseCore.h"
#include "../src/FashionEditCore.h"
#include <cassert>
#include <cstdio>
#include <string>
int case_fashion_library(int, char**) {
    using namespace AlterEgo;
    using namespace AlterEgo::Fashion;
    DecodedWardrobeLink original{};
    original.helm_skin = 113;
    original.helm_dyes[0] = 1;   // Dye Remover is distinct from missing
    original.helm_dyes[1] = 217;
    original.chest_skin = 125;
    original.chest_dyes[0] = 300;
    original.outfit_id = 81;
    original.outfit_dyes[3] = 42;
    original.weapon_a_main = 321;
    original.visibility_flags = 0x14fa;
    const std::string link = ChatLink::EncodeWardrobe(original);
    // Real 2026 in-game wardrobe template sample: verify complete 97-byte
    // payload compatibility, not only our own encoder's generated links.
    const std::string gameLink =
        "[&D1gDMhwBAAEAAQABAHEdUAALAFAANwDgHFAACwA3ADcAHx5QAAsAYQX5BBAePAALAHIAPADCHQsANwALAFAAAx0LAFAAYQX5BAMAAQABAAEAAQA/EqISXxIAAGoZnR39fg==]";
    DecodedWardrobeLink gameDecoded{};
    assert(DecodeValid(gameLink, gameDecoded));
    assert(CanonicalLink(gameLink) == gameLink);
    DecodedWardrobeLink decoded{};
    assert(DecodeValid(link, decoded));
    assert(decoded.helm_dyes[0] == 1);
    assert(decoded.helm_dyes[1] == 217);
    assert(decoded.outfit_dyes[3] == 42);
    assert(decoded.visibility_flags == 0x14fa);
    {
        namespace E=Fashion::Edit;
        auto working=original;
        const auto& head=E::Slots[0];const auto& shoulder=E::Slots[1];
        assert(E::Compatible(head,"Armor","Helm","Heavy","Heavy"));
        assert(!E::Compatible(head,"Armor","Shoulders","Heavy","Heavy"));
        assert(!E::Compatible(head,"Armor","Helm","Light","Heavy"));
        assert(E::Compatible(head,"Armor","Helm","Clothing","Heavy"));
        assert(!E::Compatible(E::Slots[9],"Weapon","Greatsword","","Unknown"));
        assert(E::Compatible(E::Slots[13],"Weapon","Harpoon","","Unknown"));
        assert(E::Compatible(E::Slots[8],"Weapon","Harpoon","","Unknown"));
        assert(E::Compatible(E::Slots[8],"Weapon","Harpoon","","Unknown","Spear"));
        assert(!E::Compatible(E::Slots[9],"Weapon","Harpoon","","Unknown"));
        assert(!E::Compatible(E::Slots[8],"Weapon","Speargun","","Unknown"));
        assert(E::Compatible(E::Slots[8],"Weapon","LongBow","","Unknown","Longbow"));
        assert(!E::Compatible(E::Slots[8],"Weapon","Axe","","Unknown","Longbow"));
        assert(E::LinkIdentity(ChatLink::EncodeSkin(202),LINK_SKIN)==202);
        assert(!E::LinkIdentity(ChatLink::EncodeItem(202),LINK_SKIN));
        assert(!E::LinkIdentity(ChatLink::EncodeSkin(65536),LINK_SKIN));
        const auto outfitLink=ChatLink::EncodeEntity(LINK_OUTFIT,81);
        assert(E::LinkIdentity(outfitLink,LINK_OUTFIT)==81);
        assert(!E::LinkIdentity(outfitLink,LINK_SKIN));
        ChatLinkType type{};uint32_t id=0;
        assert(!ChatLink::DecodeCatalogIdentity(outfitLink,type,id));
        assert(!E::LinkIdentity(ChatLink::EncodeSkin(202)+"suffix",LINK_SKIN));
        assert(E::SetSkin(working,head,202,2,{"metal","","cloth"}));
        assert(working.helm_skin==202&&working.helm_dyes[0]==1&&working.helm_dyes[1]==0);
        assert(E::SetDye(working,head,2,217,E::Channel(2,{"metal","","cloth"},2)==1));
        assert(!E::SetDye(working,head,1,217,false));
        assert(!E::SetDye(working,shoulder,0,217,true));
        assert(!E::SetSkin(working,head,65536));
        auto expected=original;expected.helm_skin=202;expected.helm_dyes[1]=0;expected.helm_dyes[2]=217;
        assert(ChatLink::EncodeWardrobe(working)==ChatLink::EncodeWardrobe(expected));
        assert(E::SetSkin(working,head,0));
        assert(!working.helm_skin&&!working.helm_dyes[0]&&!working.helm_dyes[2]);
        assert(working.chest_skin==original.chest_skin&&working.outfit_id==original.outfit_id);
        assert(E::Channel(-1,{},0)==-1&&E::Channel(0,{},0)==0);
        // Count two with a hole still permits the third position. Retrieved
        // character-specific positives are separate from default applicability.
        assert(E::Channel(2,{"metal","","cloth"},2)==1);
        assert(E::Channel(2,{"metal","","cloth"},1)==0);
        const std::vector<int> observed{217,0,217,42,999};
        assert(DyeChannels::PositiveObserved(observed,0)==217);
        assert(DyeChannels::PositiveObserved(observed,1)==0);
        assert(DyeChannels::PositiveObserved(observed,2)==217);
        assert(DyeChannels::PositiveObserved(observed,3)==42);
        assert(DyeChannels::PositiveObserved(observed,4)==0);
        assert(DyeChannels::PositiveObserved({217},2)==0);
        assert(DyeChannels::PositiveObserved({-1},0)==0);
        using DC=DyeChannels::State;
        using J=nlohmann::json;
        const auto parsed=DyeChannels::ParseRetrieved(J::array({217,nullptr,1,217}));
        assert((parsed==std::vector<int>{217,0,1,217}));
        assert(DyeChannels::Observe(parsed,0).state==DC::Color);
        assert(DyeChannels::Observe(parsed,1).state==DC::Ambiguous);
        assert(DyeChannels::Observe(parsed,2).state==DC::Remover);
        assert(DyeChannels::Observe(parsed,3).id==217);
        const auto malformed=DyeChannels::ParseRetrieved(J::array({217,"bad",UINT64_MAX,1}));
        assert((malformed==std::vector<int>{217,-1,-1,1}));
        assert(DyeChannels::Observe(malformed,1).state==DC::Unknown);
        assert(DyeChannels::ParseRetrieved(J(malformed))==malformed);
        assert(DyeChannels::ParseRetrieved(J(parsed))==parsed);
        assert(DyeChannels::ParseRetrieved(J::array({1,2,3,4,5})).empty());
        assert(DyeChannels::ParseRetrieved(J::object()).empty());
        assert(DyeChannels::ParseRetrieved(J::array({1.5,-2,true,0}))==std::vector<int>({-1,-1,-1,0}));
        assert(DyeChannels::Observe(DyeChannels::ParseRetrieved(J::array({217})),1).state==DC::Unknown);
        working=original;
        assert(E::SetSkin(working,head,204));
        assert(working.helm_dyes[0]==1&&working.helm_dyes[1]==217); // no invented channel evidence
        assert(E::SetDye(working,head,0,0,true));
        assert(E::SetDye(working,head,0,1,true));
        assert(!E::SetDye(working,head,0,65536,true));
    }
    assert(!DecodeValid("[&Dw==]", decoded));
    assert(!DecodeValid("[&D1gD***]", decoded));
    assert(CanonicalLink(std::string("Link: ") + link) == link);
    Look captured;
    assert(MakeLiveLook(link,"Alt outfit","Character One",3,captured));
    assert(captured.name=="Alt outfit"&&captured.source_tab==3&&captured.source_character=="Character One");
    assert(captured.origin=="live_equipment"&&!captured.complete&&captured.characters.size()==1);
    assert(captured.wardrobe_link==link);
    assert(!MakeLiveLook(link,"Alt outfit","Character One",0,captured));
    DecodedWardrobeLink empty{};
    assert(!MakeLiveLook(ChatLink::EncodeWardrobe(empty),"Empty","Character One",2,captured));
    assert(captured.source_tab==3);
    const CharacterIdentity::Evidence birth{"2020-01-02T03:04:05Z","Guardian","Human"};
    captured.id="captured";
    captured.source_identity=CharacterIdentity::Provenance{"A","Character One",birth};
    assert(AssociateVerified(captured,*captured.source_identity));
    assert(!AssociateVerified(captured,{"A","Renamed",birth}));
    assert(AssociateVerified(captured,{"B","Character One",birth}));
    const auto encoded=ToJson(captured);
    Look decodedLook;
    assert(FromJson(encoded,decodedLook)&&ToJson(decodedLook)==encoded);
    assert(MatchesSearch(decodedLook,AlterEgo::Search::Words("Renamed"),{"Renamed"}));
    assert(!MatchesSearch(decodedLook,"Renamed"));
    auto invalidAssociation=encoded;
    invalidAssociation["character_associations"][0]["local_id"]=1;
    assert(!FromJson(invalidAssociation,decodedLook));
    Look look;
    look.name = "Test Wardrobe";
    look.weight = "Heavy";
    look.wardrobe_link = link;
    Associate(look, "Character One");
    Associate(look, "Character Two");
    Associate(look, "Character One");
    assert(look.characters.size() == 2);
    assert(MatchesSearch(look, "two"));
    assert(MatchesSearch(look, "HEAVY"));
    assert(!MatchesSearch(look, "Ranger"));
    const auto serialized = ToJson(look);
    assert(serialized.at("name") == "Test Wardrobe");
    Look restored;
    assert(FromJson(nlohmann::json::object({{"id","abc"}, {"name","Test Wardrobe"},
        {"wardrobe_link",link}, {"characters",look.characters}}), restored));
    assert(restored.characters.size() == 2);
    {
        BrowseProjection projection;
        std::vector<Look> looks{captured,look};
        auto identity=std::make_shared<int>(1);
        int calls=0;
        auto names=[&](const Look& row){++calls;return row.id=="captured"?std::vector<std::string>{"Renamed"}:std::vector<std::string>{};};
        assert(projection.Update(1,1,identity,looks,{"renamed"},"",names));
        assert(projection.visible==std::vector<size_t>{0}&&calls==2);
        for(int i=0;i<100;++i)assert(!projection.Update(1,1,identity,looks,{"renamed"},"",names));
        assert(calls==2);
        std::weak_ptr<int> old=identity;identity=std::make_shared<int>(2);
        assert(old.expired()); // cache does not retain account publication
        assert(projection.Update(1,1,identity,looks,{"renamed"},"",names));
        assert(projection.Update(1,1,identity,looks,{},"Heavy",names));
        assert(projection.visible==std::vector<size_t>{1});
        const int before=calls;identity=std::make_shared<int>(3);
        assert(!projection.Update(1,1,identity,looks,{},"Heavy",names)&&calls==before);
        looks.erase(looks.begin());
        assert(projection.Update(2,1,identity,looks,{},"Heavy",names)&&projection.visible==std::vector<size_t>{0});
        assert(projection.Update(2,2,identity,looks,{},"Heavy",names));
    }
    TestSupport::ScratchDirectory scratch("ae-fashion");
    const std::string file=scratch.path("fashion");
    Library lib;
    assert(lib.Load(file));
    const auto loadedRevision=lib.Revision();
    int first = lib.Add(look);
    assert(lib.Revision()!=loadedRevision);
    assert(first == 0);
    assert(lib.FindExact(link) == 0);
    Library reloaded;
    assert(reloaded.Load(file));
    assert(reloaded.looks.size() == 1);
    assert(reloaded.looks[0].characters.size() == 2);
    assert(reloaded.looks[0].wardrobe_link == link);
    const auto baseline=reloaded.looks[0];
    auto edited=baseline;edited.notes="Saved draft";
    auto editedWardrobe=original;assert(Fashion::Edit::SetSkin(editedWardrobe,Fashion::Edit::Slots[0],202,1,{"metal"}));
    edited.wardrobe_link=ChatLink::EncodeWardrobe(editedWardrobe);
    auto abandoned=baseline;abandoned.notes="Cancelled";
    assert(reloaded.looks[0].notes!=abandoned.notes);
    assert(reloaded.UpdateDraft(baseline,edited));
    assert(reloaded.looks[0].id==baseline.id&&reloaded.looks[0].notes=="Saved draft");
    // Stale Fashion drafts cannot overwrite the already committed edit.
    assert(!lib.UpdateDraft(baseline,abandoned));
    Library verified;assert(verified.Load(file));
    assert(verified.looks[0].notes=="Saved draft");
    assert(verified.looks[0].wardrobe_link==edited.wardrobe_link&&verified.looks[0].id==baseline.id);
    assert(verified.looks[0].complete==baseline.complete&&verified.looks[0].origin==baseline.origin);
    assert(!verified.RemoveDraft(baseline));
    const auto current=verified.looks[0];
    Look unrelated=look;unrelated.name="Other";assert(lib.Add(unrelated)==1); // stale projection cannot overwrite edited row
    assert(lib.looks[0].notes=="Saved draft");
    assert(verified.RemoveDraft(current));assert(verified.looks.size()==1&&verified.looks[0].name=="Other");
    assert(!verified.RemoveDraft(current));
    const auto other=verified.looks.front();
    assert(verified.DuplicateDraft(other,"Other - Copy")==1);
    const auto cloned=verified.looks.back();
    assert(cloned.id!=other.id&&cloned.wardrobe_link==other.wardrobe_link&&cloned.characters==other.characters);
    assert(cloned.notes==other.notes&&cloned.extension==other.extension&&cloned.complete==other.complete);
    assert(verified.RemoveDraft(cloned));
    // Reviewed optional-reference detachment must be atomic and must not
    // silently detach a newly linked Loadout or a differently named owner.
    auto& store=NativeLibrary::RuntimeStore();
    NativeLibrary::Snapshot before;std::string error;
    assert(store.Read(before,error));auto graph=before;
    const Composable::Json legacy={{"builds",Composable::Json::array({
        {{"id","owner"},{"name","Owner"},{"profession","Necromancer"},
         {"skills",{{"heal",0},{"utilities",{0,0,0}},{"elite",0}}}}
    })}};
    assert(Composable::SplitLegacy(legacy,graph.loadouts,error));
    auto* owner=Composable::FindLoadout(graph.loadouts,"owner");assert(owner);
    owner->fashion_id=other.id;
    assert(store.Commit(before,graph,error));
    const auto reviewed=Composable::FashionUsers(graph.loadouts,other.id);
    assert(reviewed.size()==1);
    assert(!verified.RemoveDraft(other)); // unreviewed references are protected
    assert(store.Read(before,error));graph=before;
    assert(Composable::DuplicateLoadout(graph.loadouts,"owner","second-owner","Second Owner",42,error));
    assert(store.Commit(before,graph,error));
    assert(!verified.RemoveDraft(other,reviewed)); // a reference was added
    assert(store.Read(before,error));
    assert(before.fashion.size()==1&&Composable::FashionUsers(before.loadouts,other.id).size()==2);
    const auto reviewedBoth=Composable::FashionUsers(before.loadouts,other.id);
    const auto originalGraph=before.loadouts;
    assert(verified.RemoveDraft(other,reviewedBoth));
    assert(store.Read(before,error)&&before.fashion.empty());
    assert(before.loadouts.loadouts.size()==2);
    for(auto& l:before.loadouts.loadouts)assert(l.fashion_id.empty());
    auto expectedGraph=originalGraph;
    for(auto& l:expectedGraph.loadouts)l.fashion_id.clear();
    assert(Composable::ToJson(before.loadouts)==Composable::ToJson(expectedGraph));
    NativeLibrary::RuntimeStore().Close();
    return 0;
}
