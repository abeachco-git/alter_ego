#include "../src/SkinSearchCore.h"
#include "../src/CommercePriceCore.h"
#include "../src/WikiArtworkCore.h"
#include "../src/WikiFreshness.h"
#include "../src/SkinFilters.h"
#include "../src/SkinBrowserCore.h"
#include "../src/SplitPanelCore.h"
#include "../src/CatalogRowCore.h"
#include "../src/LibraryModeFilter.h"
#include <cassert>
int case_skin_search(int, char**) {
    {
        namespace C=AlterEgo::CatalogEquipment;
        assert(C::CategoryDisplayLabel("CraftingMaterial")=="Crafting Material");
        assert(C::CategoryDisplayLabel("UpgradeComponent")=="Upgrade Component");
        assert(C::CategoryDisplayLabel("Back")=="Back Item");
        assert(C::SubtypeDisplayLabel("Armor","HelmAquatic")=="Aquatic Headgear");
        assert(C::SubtypeDisplayLabel("Weapon","ShortBow")=="Short Bow");
        assert(C::CategoryDisplayLabel("FutureKind")=="FutureKind");
        assert(C::TypeKey("Armor","HelmAquatic")=="HelmAquatic");
        assert(C::Allows({"CraftingMaterial"},"CraftingMaterial"));
        assert(!C::Allows({"CraftingMaterial"},"Crafting Material"));
    }
    {
        using AlterEgo::GroupBrowse::SetBranch;
        using AlterEgo::GroupBrowse::SetTree;
        using AlterEgo::GroupBrowse::SetExpanded;
        using Skinventory::Browser::Node;
        std::vector<Node> roots(2);
        roots[0].key="armor";roots[0].children.resize(1);roots[0].children[0].key="helm";
        roots[1].key="weapon";roots[1].children.resize(1);roots[1].children[0].key="sword";
        std::set<std::string> state{"unrelated"};
        const auto eligible=[](const Node&){return true;};
        assert(SetBranch(state,roots[0],true,eligible));
        assert(state==std::set<std::string>({"armor","helm","unrelated"}));
        assert(SetTree(state,roots,true,eligible));
        assert(state.size()==5);
        assert(SetBranch(state,roots[0],false,eligible));
        assert(state==std::set<std::string>({"weapon","sword","unrelated"}));
        assert(SetTree(state,roots,false,eligible)&&state==std::set<std::string>{"unrelated"});
        assert(!SetExpanded(state,"weapon",false,true,true));
        assert(SetExpanded(state,"default-open",true,false));
        assert(SetExpanded(state,"default-open",true,true));
        assert(!SetExpanded(state,"default-open",true,true));
    }
    using Skinventory::SkinQuoteCoverage;
    using Skinventory::ClassifySkinQuote;
    assert(ClassifySkinQuote({},100,3600)==SkinQuoteCoverage::Missing);
    assert(ClassifySkinQuote(Skinventory::PriceInfo{},100,3600)==SkinQuoteCoverage::NoMapping);
    { Skinventory::PriceInfo p;p.fetched_at_unix=100;
      assert(ClassifySkinQuote(p,100,3600)==SkinQuoteCoverage::Current); // verified no listing
      assert(ClassifySkinQuote(p,3700,3600)==SkinQuoteCoverage::Stale);
      assert(ClassifySkinQuote(p,99,3600)==SkinQuoteCoverage::Stale); }
    assert(Skinventory::DescribePriceStatus({},false,0,100,3600)=="Price not retrieved");
    assert(Skinventory::DescribePriceStatus({},true,0,100,3600)=="Queued or refreshing");
    assert(Skinventory::DescribePriceStatus({},false,160,100,3600)=="Refresh failed; retry in 1m");
    { Skinventory::PriceInfo p; p.fetched_at_unix=100;
      assert(Skinventory::DescribePriceStatus(p,false,0,100,3600)=="Fresh; next eligible in 60m");
      assert(Skinventory::DescribePriceStatus(p,false,0,3700,3600)=="Price stale"); }
 using namespace Skinventory;
 using namespace AlterEgo::LibraryFilter;
 const auto label=[](const std::string& s){return s;};
 const std::vector<std::string> both{"Raid","Fractal"};
 assert(Matches(std::set<std::string>{"Raid","PvP"},both,std::string("PvE"),label));
 assert(!Matches(std::set<std::string>{"PvP"},both,std::string("PvP"),label));
 assert(Matches(std::set<std::string>{"Other"},{},std::string("Other"),label));
 assert(!Matches(std::set<std::string>{"Other"},{},std::string("PvE"),label));
 assert(Matches(std::set<std::string>{},both,std::string("PvE"),label));
 assert(Legacy(4)==std::set<std::string>{"Raid"});
 assert(Legacy(0).empty()&&Legacy(99).empty());
 SkinInfo heavy;heavy.id=1;heavy.name="Heavy Helm";heavy.type="Armor";heavy.weight_class="Heavy";heavy.subtype="Helm";
 SkinInfo medium=heavy;medium.id=2;medium.name="Medium Helm";medium.weight_class="Medium";
 SkinInfo light=heavy;light.id=3;light.name="Light Helm";light.weight_class="Light";
 SkinInfo bow=heavy;bow.id=4;bow.name="Bow";bow.type="Weapon";bow.subtype="ShortBow";
 SkinInfo unnamed=heavy;unnamed.id=5;unnamed.name.clear();
 std::vector<SkinInfo> rows{heavy,medium,light,bow,unnamed,heavy};
 std::unordered_set<uint32_t> owned{1,5};
 SkinFilters filters;filters.category={"Armor"};filters.weight={"Heavy","Medium"};
 auto result=FilterSkins(rows,owned,filters,{},true,true,true);
 assert(result.scope.total==2&&result.scope.owned==1&&result.displayed.size()==2);
 result=FilterSkins(rows,owned,filters,Search::Words("medium"),true,false,true);
 assert(result.scope.total==2&&result.scope.owned==1&&result.searchMatches==1&&result.displayed.size()==1);
 filters={};result=FilterSkins(rows,owned,filters,{},true,true,true);
 assert(result.scope.total==4&&result.scope.owned==1);
 auto facets=CountFacets(rows,owned,true);assert(facets.category.at("Armor").total==3&&facets.weight.at("Heavy").total==1);
 filters.weapon={"Short Bow"};assert(filters.Matches(bow)&&!filters.Matches(heavy));
 filters.weight={"Heavy"};assert(filters.Matches(bow)&&filters.Matches(heavy)&&!filters.Matches(light));
 filters.category={"Armor"};filters.Prune();assert(filters.weapon.empty());
 // Browser presentation: existing encodings, new default, search admission,
 // direct reveal, filtered groups and temporary search expansion.
 namespace B=Skinventory::Browser;
 assert(B::NormalizeMode(0)==B::List&&B::NormalizeMode(1)==B::Grid&&B::NormalizeMode(2)==B::Groups&&B::NormalizeMode(-1)==B::Groups);
 assert(!B::Prepare(B::List,"",false,0).show);
 assert(!B::Prepare(B::List,"ab",false,0).show);
 assert(B::Prepare(B::List,"a b c",false,0).show);
 assert(B::Prepare(B::List,"ab",true,0).show&&B::Prepare(B::List,"ab",true,0).words.empty());
 assert(B::Prepare(B::Groups,"",false,0).show&&B::Prepare(B::Groups,"ab",false,0).words.empty());
 assert(B::Prepare(B::Grid,"ab",false,0).show&&!B::Prepare(B::Grid,"ab",false,0).words.empty());
 assert(B::Prepare(B::List,"1",false,1).show&&!B::Prepare(B::List,"1",false,0).show);
 assert(!B::HasFilter({},false,false,true)&&B::HasFilter({},true,false,true));
 assert(B::HasFilter(filters,false,true,true));
 SkinInfo back=heavy;back.id=6;back.type="Back";back.subtype="Back";back.name="Back skin";
 SkinInfo gather=heavy;gather.id=7;gather.type="Gathering";gather.subtype="Logging";gather.name="Axe skin";
 rows.push_back(back);rows.push_back(gather);
 auto all=FilterSkins(rows,owned,{}, {},true,true,true,true);
 auto roots=B::BuildGroups(rows,all);
 assert(roots.size()==4&&roots[0].label=="Armor"&&roots[1].label=="Weapons"&&roots[2].label=="Back"&&roots[3].label=="Gathering");
 assert(roots[0].count.total==3&&roots[0].count.owned==1&&roots[0].children.size()==1);
 assert(roots[0].children[0].label=="Helm"&&roots[1].children[0].label=="Short Bow");
 assert(roots[2].children.empty()&&roots[2].leaves.size()==1&&roots[3].children[0].label=="Logging Axe");
 std::set<std::string> expansion;std::vector<B::Line> lines;
 B::Flatten(roots,expansion,false,lines);assert(lines.size()==4);
 lines.clear();B::Flatten(roots,expansion,true,lines);assert(lines.size()==13&&expansion.empty());
 assert(B::Reveal(roots,0,expansion)&&expansion.size()==2);
 lines.clear();B::Flatten(roots,expansion,false,lines);assert(lines.size()==8);
 const auto match=FilterSkins(rows,owned,{},Search::Words("4"),true,true,true,true);
 const auto matchingGroups=B::BuildGroups(rows,match);
 const auto skinLink=AlterEgo::ChatLink::EncodeEntity(AlterEgo::LINK_SKIN,4);
 for(int mode:{B::List,B::Groups,B::Grid}){
     const auto prepared=B::Prepare(mode,skinLink,false,0);
     assert(prepared.show&&prepared.HasQuery()&&prepared.words.empty());
     const auto exact=FilterSkins(rows,owned,{},prepared.words,true,true,true,true,prepared.link);
     assert(exact.displayed.size()==1&&exact.displayed.front().first==4);
     const auto wrong=B::Prepare(mode,AlterEgo::ChatLink::EncodeEntity(AlterEgo::LINK_ITEM,4),false,0);
     assert(FilterSkins(rows,owned,{},wrong.words,true,true,true,true,wrong.link).displayed.empty());
     const auto malformed=B::Prepare(mode,"[&?",false,0);
     assert(malformed.show&&malformed.HasQuery());
     assert(FilterSkins(rows,owned,{},malformed.words,true,true,true,true,malformed.link).displayed.empty());
     SkinFilters armorOnly;armorOnly.category={"Armor"};
     assert(FilterSkins(rows,owned,armorOnly,prepared.words,true,true,true,true,prepared.link).displayed.empty());
     assert(FilterSkins(rows,owned,{},prepared.words,true,true,false,true,prepared.link).displayed.empty());
 }
 assert(match.displayed.size()==1&&match.displayed.front().first==4&&matchingGroups.size()==1&&matchingGroups[0].label=="Weapons");
 // A fractional font size must not introduce cumulative clipper/cursor drift.
 assert(AlterEgo::UI::CatalogRowPitch(13.f)==22.f);
 assert(AlterEgo::UI::CatalogRowPitch(16.f)==22.f);
 assert(AlterEgo::UI::CatalogRowPitch(16.25f)==23.f);
 assert(AlterEgo::UI::CatalogRowPitch(23.75f)==30.f);
 for(float font:{13.f,16.25f,23.75f}){
     const auto pitch=AlterEgo::UI::CatalogRowPitch(font);
     float y=17.f;
     for(int i=0;i<1000;++i)y=std::floor(y+pitch);
     assert(y==17.f+1000*pitch);
 }
 // Grid line has one 36px tile line and exactly 3px spacing;
 // no extra dummy/newline. Verify alignment after long scroll seeks.
 const auto gridPitch=AlterEgo::UI::CatalogGridPitch(36.f,3.f);
 assert(gridPitch==39.f);
 for(int cols:{1,2,5,10}){
     float y=17.f;
     for(int row=0;row<1000;++row){
         // SameLine restores the preceding tile's Y for every column.
         for(int col=0;col<cols;++col)assert(std::floor(y+36.f+3.f)==y+gridPitch);
         y=std::floor(y+36.f+3.f);
     }
     assert(y==17.f+1000*gridPitch);
 }
 assert(AlterEgo::UI::CatalogCenteredScroll(0,39.f,400.f)==0.f);
 assert(AlterEgo::UI::CatalogCenteredScroll(100,39.f,400.f)==3719.5f);
 assert(AlterEgo::UI::CatalogCenteredScroll(100,23.f,400.f)==2111.5f);
 assert(AlterEgo::UI::FitSplitWidth(420,1000,24,200,240)==420);
 assert(AlterEgo::UI::FitSplitWidth(420,300,24,200,240)==138);
 assert(AlterEgo::UI::FitSplitWidth(420,1000,24,200,240)==420);
 assert(SkinCategorySubtype("Weapon","ShortBow")=="Short Bow");
 assert(SkinCategorySubtype("Weapon","Shortbow")=="Short Bow");
 assert(SkinCategorySubtype("Weapon","Short Bow")=="Short Bow");
 assert(SkinCategorySubtype("Weapon","Speargun")=="Harpoon Gun");
 assert(SkinCategorySubtype("Weapon","Harpoon Gun")=="Harpoon Gun");
 assert(SkinCategorySubtype("Weapon","LongBow")=="Longbow");
 assert(SkinCategorySubtype("Weapon","Longbow")=="Longbow");
 assert(SkinCategorySubtype("Weapon","Harpoon")=="Spear");
 assert(SkinCategorySubtype("Weapon","Spear")=="Spear");
 assert(SkinCategorySubtype("Armor","Helm")=="Helm");
 assert(SkinCategorySubtype("Weapon","Axe")=="Axe");
 assert(Search::Matches("Volcanic Stormcaller Sword",Search::Words("storm sword")));
 assert(Search::Matches("Volcanic Stormcaller Sword",Search::Words("stromcaller")));
 assert(!Search::Matches("Volcanic Stormcaller Sword",Search::Words("axe")));
 assert(AlterEgo::Search::MatchesFields(Search::Words("  NECRO  fractal "),{"Fractal Power","Necromancer"}));
 assert(!AlterEgo::Search::MatchesFields(Search::Words("necro raid"),{"Fractal Power","Necromancer"}));
 assert(Search::Matches("Superior Scholar Rune",Search::Words("schloar rune")));
 assert(!Search::Matches("Superior Scholar Rune",Search::Words("schloar rune"),false));
 assert(Search::Matches("Éclair",Search::Words("Éclair")));
 assert(!Search::Matches("Éclair",Search::Words("Écliar")));
 PriceInfo a,b;
 a.item_id=5;a.tradeable=true;a.sell_price=100;a.sell_quantity=2;
 b.item_id=4;b.tradeable=true;b.sell_price=50;b.sell_quantity=0;
 assert(BetterPrice(a,b));assert(!BetterPrice(b,a));
 b.sell_quantity=1;assert(BetterPrice(b,a));assert(!BetterPrice(a,b));
 a.sell_price=50;assert(BetterPrice(b,a));
 // Exercise the same batch-selection function used at both dispatch and
 // post-claim recheck. Empty output previously caused every fetch to vanish.
 {
     const int64_t now=7200,ttl=3600;
     std::unordered_map<uint32_t,PriceInfo> cache;
     const std::vector<uint32_t> batch{1,2,3,4,5,0};
     assert((SelectPriceRequests(batch,cache,false,now,ttl)==std::vector<uint32_t>{1,2,3,4,5}));
     assert((SelectPriceRequests({1},cache,true,now,ttl)==std::vector<uint32_t>{1}));
     cache[1].fetched_at_unix=now;cache[2].fetched_at_unix=now-ttl;
     cache[3].fetched_at_unix=now+1;cache[4].fetched_at_unix=0;
     cache[5].fetched_at_unix=now-ttl+1;
     assert((SelectPriceRequests(batch,cache,false,now,ttl)==std::vector<uint32_t>{2,3,4}));
     assert((SelectPriceRequests(batch,cache,true,now,ttl)==std::vector<uint32_t>{1,2,3,4,5}));
     assert(SelectPriceRequests({1,5},cache,false,now,ttl).empty());
     const auto planned=SelectPriceRequests({2},cache,false,now,ttl);
     assert((planned==std::vector<uint32_t>{2}));
     cache[2].fetched_at_unix=now; // another owner publishes before claim
     assert(SelectPriceRequests(planned,cache,false,now,ttl).empty());
     assert((SelectPriceRequests(planned,cache,true,now,ttl)==std::vector<uint32_t>{2}));
     std::vector<uint32_t> bulk;for(uint32_t id=100;id<300;++id)bulk.push_back(id);
     assert(SelectPriceRequests(bulk,cache,false,now,ttl)==bulk);
 }
 const std::string record=R"({"id":1,"buys":{"unit_price":100,"quantity":20},"sells":{"unit_price":120,"quantity":3}})";
 auto prices=ParseCommercePrices(200,"["+record+"]",{1},100);
 assert(prices.size()==1&&prices.at(1).buy_price==100&&prices.at(1).sell_price==120);
 assert(ParseCommercePrices(200,"["+record+"]",{1,2},100).empty());
 prices=ParseCommercePrices(206,"["+record+"]",{1,2},100);
 assert(prices.size()==2&&prices.at(1).tradeable&&!prices.at(2).tradeable);
 assert(ParseCommercePrices(206,"[]",{1,2},100).empty());
 assert(ParseCommercePrices(206,"["+record+"]",{1},100).empty());
 assert(ParseCommercePrices(200,"["+record+","+record+"]",{1},100).empty());
 assert(ParseCommercePrices(200,"["+record+"]",{2},100).empty());
 assert(ParseCommercePrices(429,"[]",{1},100).empty());
 assert(ParseCommercePrices(404,R"({"text":"Not found"})",{1},100).empty());
 assert(!ParseCommercePrices(404,R"({"text":"all ids provided are invalid"})",{1},100).at(1).tradeable);
 {
     using D=HttpDisposition;using O=PriceRetrievalOutcome;
     const HttpResponse deferred{0,{},false,D::Deferred};
     const HttpResponse cancelledBefore{0,{},false,D::Cancelled};
     const HttpResponse cancelledAfter{0,{},true,D::Cancelled};
     const HttpResponse setup{0,{},false,D::SetupFailure};
     const HttpResponse failed{503,{},true,D::Attempted};
     const HttpResponse successful{200,"["+record+"]",true,D::Attempted};
     for(const auto& neutral:{HttpResponse{},deferred,cancelledBefore,cancelledAfter}){
         assert(ClassifyPriceRetrieval(neutral,false,true)==O::Neutral);
         assert(!neutral.CompletedTransportAttempt()&&!neutral.HasFailureEvidence());
     }
     assert(ClassifyPriceRetrieval(setup,false,true)==O::Failed&&!setup.CompletedTransportAttempt());
     assert(ClassifyPriceRetrieval(failed,false,true)==O::Failed&&failed.CompletedTransportAttempt());
     assert(ClassifyPriceRetrieval(successful,false,true)==O::Failed);
     assert(ClassifyPriceRetrieval(successful,true,false)==O::Failed);
     assert(ClassifyPriceRetrieval(successful,true,true)==O::Published);
     PriceRefreshProgress progress;
     progress.Begin(2,true);progress.Begin(1,false);
     progress.Batch(2,1,1);progress.Finish(false,false);
     progress.Batch(1,0,0);progress.Finish(false,true);
     assert(progress.retainedFailure&&progress.done==3&&progress.failed==1);
     progress.Begin(1,true);progress.Finish(false,true); // launch rejected
     assert(progress.retainedFailure);
     progress.Begin(2,true);progress.Batch(2,1,0);progress.Finish(false,true);
     assert(progress.retainedFailure);
     progress.Begin(2,true);progress.Batch(2,2,0);progress.Finish(false,true);
     assert(!progress.retainedFailure);
 }
 assert(EstimateInstantSale(250,3420)==726750);
 assert(EstimateInstantSale(1,1)==0);
  {
      PriceInfo p;p.item_id=42;p.tradeable=true;p.fetched_at_unix=100;p.buy_price=1000;p.buy_quantity=3;p.sell_price=2000;p.sell_quantity=4;
      const auto q=ProjectItemMarketQuote(p,42,160,3600);
      assert(q&&q->buyFromTP==2000&&q->sellToTP==1000&&q->netInstantSale==850&&q->age=="Updated 1m ago");
      assert(!ProjectItemMarketQuote(p,41,160,3600));
      const auto listing=ProjectMarketListing(p,42,160,3600);
      assert(listing&&listing->item==42&&listing->observed==100&&!listing->stale&&listing->buyFromTP==q->buyFromTP&&listing->sellToTP==q->sellToTP);
      assert(ProjectMarketListing(p,42,3700,3600)->stale);
      assert(ProjectMarketListing(p,42,99,3600)->future&&ProjectItemMarketQuote(p,42,99,3600)->age=="Price age unknown (stale)");
      auto invalid=p;invalid.fetched_at_unix=0;
      assert(!ProjectItemMarketQuote(invalid,42,160,3600)&&!ProjectMarketListing(invalid,42,160,3600));
      invalid=p;invalid.sell_quantity=0;
      assert(!ProjectMarketListing(invalid,42,160,3600)->buyFromTP&&ProjectMarketListing(invalid,42,160,3600)->sellToTP==1000);
      invalid=p;invalid.sell_price=0;invalid.buy_price=0;
      assert(!ProjectMarketListing(invalid,42,160,3600)->buyFromTP&&!ProjectMarketListing(invalid,42,160,3600)->sellToTP);
      auto other=p;other.item_id=43;other.sell_price=2500;other.fetched_at_unix=50;
      const auto mapped=SelectSkinPrice({42,43},{{42,p},{43,other}});
      assert(mapped&&mapped->item_id==42&&mapped->fetched_at_unix==50);
      assert(ProjectMarketListing(*mapped,42,3650,3600)->stale);
      assert(!SelectSkinPrice({42,43},{{42,p}}));
      auto mismatch=other;mismatch.item_id=44;
      assert(!SelectSkinPrice({42,43},{{42,p},{43,mismatch}}));
      other.fetched_at_unix=200;
      const auto mixedClock=SelectSkinPrice({42,43},{{42,p},{43,other}});
      assert(mixedClock&&mixedClock->item_id==42&&mixedClock->fetched_at_unix==100&&mixedClock->newest_candidate_at_unix==200);
      assert(ClassifySkinQuote(mixedClock,160,3600)==SkinQuoteCoverage::Stale);
      assert(ProjectMarketListing(*mixedClock,42,160,3600)->future);
      assert(ProjectItemMarketQuote(*mixedClock,42,160,3600)->age=="Price age unknown (stale)");
      assert(ClassifySkinQuote(mixedClock,200,3600)==SkinQuoteCoverage::Current);
      assert(ProjectItemMarketQuote(p,42,3700,3600)->age=="Updated 1h ago (stale)");
      p.buy_quantity=0;
      assert(!ProjectItemMarketQuote(p,42,160,3600)->sellToTP&&!ProjectItemMarketQuote(p,42,160,3600)->netInstantSale);
      p.tradeable=false;
      assert(!ProjectItemMarketQuote(p,42,160,3600));
  }
 assert(!EstimateInstantSale(9223372036854775807LL,2));
    {
        namespace W=AlterEgo::WikiArtwork;
        const auto q=W::Query(200,R"({"query":{"pages":{"7":{"pageid":7,"images":[{"title":"File:Other.jpg"},{"title":"File:Abaddon Pistol.png"},{"title":"File:Abaddon Pistol.jpg"},{"title":"File:Abaddon Pistol icon.png"}]}}}})");
        assert(W::BestFile(q,"Abaddon Pistol")=="File:Abaddon Pistol.jpg");
        const auto armor=W::Query(200,R"({"query":{"pages":{"7":{"pageid":7,"images":[{"title":"File:Condition Damage.png"},{"title":"File:Accursed Leggings.png"},{"title":"File:Accursed armor human female front.jpg"},{"title":"File:Accursed armor human female back.jpg"}]}}}})");
        const auto g=W::ReadGallery("{{Armor infobox\n| set = [[Accursed armor]]\n}}\n<gallery>\nFile:Accursed armor human female front.jpg|Front\n</gallery>");
        assert(g.set=="Accursed armor"&&g.files.size()==1);
        assert(W::ReadGallery("{{Armor gallery|set=Accursed armor}}").set=="Accursed armor");
        auto files=W::RankedFiles(armor,"Accursed Leggings",g);
        assert(files.front()=="File:Accursed armor human female front.jpg");
        assert(std::find(files.begin(),files.end(),"File:Condition Damage.png")==files.end());
        auto onlyStat=W::Query(200,R"({"query":{"pages":{"7":{"pageid":7,"images":[{"title":"File:Condition Damage.png"},{"title":"File:Gold coin.png"}]}}}})");
        assert(W::BestFile(onlyStat,"Accursed Leggings").empty());
        const auto gallery=W::ReadGallery("{{Skin infobox\n|gallery1 = Exact.jpg\n}}");
        assert(gallery.files.size()==1&&gallery.files[0]=="File:Exact.jpg");
        const auto full=W::Query(200,R"({"query":{"pages":{"7":{"pageid":7,"title":"File:Accursed armor human female front.jpg","imageinfo":[{"url":"https://wiki.guildwars2.com/images/a/ab/Accursed_armor.jpg","width":420,"height":802,"sha1":"abc123"}]}}}})");
        auto source=W::ImageSource(full,"Accursed Leggings",100);
        assert(source&&W::ValidSource(*source)&&!W::Due(*source,100));
        auto restored=W::ReadSource(W::SourceJson(*source));assert(W::SameRevision(restored,*source));
        assert(W::Due(restored,100+AlterEgo::WikiFreshness::ArtworkInterval));
        restored.version=1;assert(W::Due(restored,101));
        assert(!W::SafeRevision("../x")&&!W::PreviewSize(64,64)&&W::PreviewSize(40,400));
        auto tiny=full;tiny["query"]["pages"]["7"]["imageinfo"][0]["width"]=64;tiny["query"]["pages"]["7"]["imageinfo"][0]["height"]=64;
        assert(!W::ImageSource(tiny,"Accursed Leggings",100));
        const auto missing=W::Query(200,R"({"query":{"pages":{"-1":{"missing":""}}}})");
        assert(W::ImageUrl(missing).empty()&&W::BestFile(missing,"Missing").empty());
        const auto img=W::Query(200,R"({"query":{"pages":{"7":{"pageid":7,"imageinfo":[{"url":"https://wiki.guildwars2.com/images/a/ab/Abaddon_Pistol.jpg"}]}}}})");
        assert(!W::ImageUrl(img).empty());
        for(int status:{0,403,429,503}){bool failed=false;try{W::Query(status,"{}");}catch(...){failed=true;}assert(failed);}
        bool failed=false;try{W::Query(200,R"({"error":{"code":"maxlag"}})");}catch(...){failed=true;}assert(failed);
        failed=false;try{W::BestFile(W::Query(200,R"({"continue":{"imcontinue":"more"},"query":{"pages":{"7":{"pageid":7}}}})"),"Missing");}catch(...){failed=true;}assert(failed);
        using AlterEgo::WikiFreshness::ArtworkRemaining;
        assert(ArtworkRemaining(100,101,false)==899&&ArtworkRemaining(100,1000,false)==0);
        assert(ArtworkRemaining(100,1000,true)>0&&ArtworkRemaining(100,99,true)==0);
        using AlterEgo::WikiFreshness::CurrencyArtworkDue;
        // Cached acquisition metadata is deliberately not an input. After a
        // selective artwork reset an absent key may be admitted immediately.
        assert(CurrencyArtworkDue(false,false,0,0,1000));
        assert(!CurrencyArtworkDue(true,false,0,0,1000));
        assert(!CurrencyArtworkDue(false,true,0,0,1000));
        assert(!CurrencyArtworkDue(false,false,1000,0,1001));
        assert(CurrencyArtworkDue(false,false,1000,0,1900));
        assert(!CurrencyArtworkDue(false,false,0,1000,1900));
        assert(CurrencyArtworkDue(false,false,0,1000,1000+7*86400));
    }
    return 0;
}
