#include "../src/AchievementNamesCore.h"
#include "../src/AchievementDefinitionCore.h"
#include "../src/AchievementPresentationCore.h"
#include "../src/AchievementBrowserProjection.h"
#include "../src/ArtworkRequest.h"
#include "../src/VisibleItemDemand.h"
#include "../src/CatalogRowCore.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <map>
#include <set>
using namespace AlterEgo::AchievementNames;

template<class F> static bool rejects(F f) {
    try { f(); return false; } catch (const std::exception&) { return true; }
}
int case_achievement_names(int,char**) {
    {
        using namespace AlterEgo::UI;
        assert(CatalogGuildJenSearchUrl("").empty());
        assert(CatalogGuildJenSearchUrl("Up in Arms")=="https://guildjen.com/?s=Up%20in%20Arms");
        assert(CatalogGuildJenSearchUrl("A&B? #+/%")=="https://guildjen.com/?s=A%26B%3F%20%23%2B%2F%25");
        assert(CatalogGuildJenSearchUrl("\xC3\xA9")=="https://guildjen.com/?s=%C3%A9");
        assert(CatalogWikiSearchUrl("A&B")=="https://wiki.guildwars2.com/wiki/Special:Search?search=A%26B");
    }
    {
        using namespace AlterEgo::AchievementView;
        AchFrame frame;
        auto groups=std::make_shared<AchGroupsFrame>();
        groups->groups={{"daily","Daily","",0,{1,2,3}},{"guide","Character Adventure Guide","",1,{1}}};
        groups->categories.emplace(1,AchCategoryDef{1,"One","",2,"",{10,11}});
        groups->categories.emplace(2,AchCategoryDef{2,"Two","",1,"",{12}});
        groups->categories.emplace(3,AchCategoryDef{3,"Hidden","",0,"",{13}});
        groups->hiddenCats.insert(3);frame.groups=groups;
        auto progress=std::make_shared<std::unordered_map<uint32_t,AchProgress>>();
        (*progress)[12].done=true;frame.progress=progress;
        frame.activeDaily={3};frame.activeMain={2};
        BrowserTreeProjection tree;
        assert(tree.Update(frame,1,false));
        assert(tree.groups.size()==1&&(tree.groups[0].categories==std::vector<uint32_t>{3,2,1}));
        assert(tree.groups[0].stats.total==3&&tree.groups[0].stats.done==1);
        assert(tree.eventStats.done==1&&tree.Stats(3).total==1);
        for(int i=0;i<100;++i)assert(!tree.Update(frame,1,false));
        assert(tree.Update(frame,1,true));
        assert((tree.groups[0].categories==std::vector<uint32_t>{3,1})&&tree.activeMain.empty());
        assert(tree.Update(frame,2,true));
        frame.activeDaily.clear();assert(tree.Update(frame,2,true));
        CategoryMembershipProjection membership;
        int calls=0;
        const auto matches=[&](unsigned filters,const AchFrame&,uint32_t id){++calls;return !filters||id==11;};
        assert(membership.Update(frame,1,1,false,0,matches)&&calls==2);
        for(int i=0;i<100;++i)assert(!membership.Update(frame,1,1,false,0,matches));
        assert(calls==2);
        assert(membership.Update(frame,1,1,false,1,matches)&&membership.ids==std::vector<uint32_t>{11});
        auto next=std::make_shared<std::unordered_map<uint32_t,AchProgress>>(*progress);
        (*next)[11].done=true;frame.progress=next;++frame.progressRevision;
        assert(membership.Update(frame,1,1,true,1,matches)&&membership.ids.empty());
        assert(tree.Update(frame,2,true));
    }
    {
        using namespace AlterEgo::AchievementView;
        AchFrame frame;
        auto catalog=std::make_shared<AchCatalogFrame>();
        auto groups=std::make_shared<AchGroupsFrame>();
        frame.catalog=catalog;frame.groups=groups;
        for(uint32_t id=100;id<10100;++id)catalog->names[id]="A long test of arms "+std::to_string(id);
        catalog->names[10]="Up in Arms";
        catalog->names[11]="Up in Arms";
        catalog->names[12]="Up in Arms Again";
        catalog->names[13]="Return to Up in Arms";
        catalog->names[14]="Arms up in the air";
        catalog->names[15]="Unrelated";
        catalog->names[16]="Up in Arms";
        groups->idToCategory[16]=1;groups->hiddenCats.insert(1);
        auto def=std::make_shared<AchDef>();def->description="Complete Up in Arms";
        catalog->defs[15]=def;
        const auto all=[](uint32_t){return true;};
        const auto words=AlterEgo::Search::Words("  UP   in Arms ");
        auto result=RankAchievementSearch(frame,words,50,all);
        assert(result.ids.size()==6&&!result.truncated);
        assert((result.ids==std::vector<uint32_t>{10,11,12,13,14,15}));
        auto filtered=RankAchievementSearch(frame,words,2,[](uint32_t id){return id!=10;});
        assert(filtered.truncated&&(filtered.ids==std::vector<uint32_t>{11,12}));
        auto broad=RankAchievementSearch(frame,AlterEgo::Search::Words("arms"),50,all);
        assert(broad.truncated&&broad.ids.size()==50&&broad.ids.front()==14);
        auto exactLimit=RankAchievementSearch(frame,words,6,all);
        assert(!exactLimit.truncated&&exactLimit.ids.size()==6);
        assert(RankAchievementSearch(frame,{},50,all).ids.empty());
        assert(!RankAchievementSearch(frame,AlterEgo::Search::Words("up"),50,all).ids.empty());
        auto typo=RankAchievementSearch(frame,AlterEgo::Search::Words("unrealted"),50,all);
        assert((typo.ids==std::vector<uint32_t>{15}));
        // A precise result beats every weaker name even beyond the old 50-row cutoff.
        catalog->names[20000]="Arms";
        auto late=RankAchievementSearch(frame,AlterEgo::Search::Words("arms"),50,all);
        assert(late.truncated&&late.ids.front()==20000);
        const auto started=std::chrono::steady_clock::now();
        size_t resultCount=0;
        for(int i=0;i<20;++i){
            const auto q=AlterEgo::Search::Words(i%2?"up in arms":"arms");
            resultCount+=RankAchievementSearch(frame,q,50,all).ids.size();
        }
        const auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-started).count();
        assert(resultCount==560);
        std::printf("C2 achievement search: %zu synthetic names, 20 queries, %.3f ms/query\n",catalog->names.size(),double(elapsed)/20000.0);
    }
    const auto ids=ParseIds(Json::array({3,1,2}));
    assert(ids==std::vector<uint32_t>({1,2,3}));
    const std::map<uint32_t,std::string> names{{1,"Known"},{2,""},{4,"Historical"}};
    assert(Plan(ids,names,false)==std::vector<uint32_t>({3}));
    assert(Plan(ids,names,true)==ids);
    std::map<uint32_t,std::string> published;
    ObserveCommittedName(published,1,"Previously named");
    ObserveCommittedName(published,1,"");
    ObserveCommittedName(published,2,"");
    ObserveCommittedName(published,0,"Invalid ID");
    assert(published.size()==2&&published.at(1).empty());
    assert(Plan(ids,published,false)==std::vector<uint32_t>({3}));
    assert(!SearchableName(published.at(1)));
    assert(DisplayName(1,published.at(1))=="Achievement #1");
    ObserveCommittedName(published,1,"New name");
    assert(SearchableName(published.at(1))&&DisplayName(1,published.at(1))=="New name");
    assert(rejects([]{ParseIds(Json::array());}));
    assert((ParseIds(Json::array({2,1,1,2}))==std::vector<uint32_t>{1,2}));
    assert(rejects([]{ParseIds(Json::array({-1}));}));
    assert(rejects([]{ParseIds(Json::array({4294967296ull}));}));
    assert(rejects([]{ParseIds(Json::array({1.5}));}));
    const auto good=Json::array({{{"id",2},{"name","Second"}},{{"id",1},{"name","First"}}});
    ValidateBatch({1,2},good);
    assert(rejects([&]{ValidateBatch({1,2,3},good);}));
    assert(rejects([&]{ValidateBatch({1,3},good);}));
    auto bad=good;bad[1]["id"]=2;assert(rejects([&]{ValidateBatch({1,2},bad);}));
    bad=good;bad[1]["name"]="";ValidateBatch({1,2},bad);
    bad[1]["name"]=nullptr;assert(rejects([&]{ValidateBatch({1,2},bad);}));
    const auto categories=Json::array({{{"id",1},{"name","Category"},{"achievements",Json::array({5,6})}},
        {{"id",2},{"name","Ungrouped"},{"achievements",Json::array()}}});
    const auto groups=Json::array({{{"id","g"},{"name","Group"},{"categories",Json::array({1})}}});
    ValidateGroupCatalog(groups,categories);
    auto projected=ProjectGroupCatalog(groups,categories);
    assert(projected.at("groups").at(0).at("id")=="g");
    assert(projected.at("categories").at("1").at("achievements")==Json::array({5,6}));
    assert(projected.at("categories").at("2").at("icon_url")=="");
    auto detailed=categories;detailed[0]["icon"]="icon";detailed[0]["order"]=7;
    auto enriched=ProjectGroupCatalog(groups,detailed);
    assert(enriched.at("categories").at("1").at("icon_url")=="icon");
    assert(enriched.at("categories").at("1").at("order")==7);
    ValidateCatalogIdentities<uint32_t>(Json::array({2,1}),categories);
    ValidateCatalogIdentities<std::string>(Json::array({"g"}),groups);
    assert(rejects([&]{ValidateCatalogIdentities<uint32_t>(Json::array({1,3}),categories);}));
    assert(rejects([&]{ValidateCatalogIdentities<uint32_t>(Json::array({1}),categories);}));
    assert(rejects([&]{ValidateCatalogIdentities<std::string>(Json::array({"other"}),groups);}));
    assert(rejects([&]{ValidateGroupCatalog(groups,Json::array());}));
    auto brokenGroups=groups;brokenGroups[0]["categories"]=Json::array({3});
    assert(rejects([&]{ValidateGroupCatalog(brokenGroups,categories);}));
    auto brokenCategories=categories;brokenCategories[1]["id"]=1;
    assert(rejects([&]{ValidateGroupCatalog(groups,brokenCategories);}));
    brokenCategories=categories;brokenCategories[0]["achievements"]=Json::array({5,5});
    assert(rejects([&]{ValidateGroupCatalog(groups,brokenCategories);}));
    auto partial=NormalizeGroupCatalog(Json::array({"g","g"}),groups,Json::array({1,2}),Json::array({categories[1]}));
    assert(!partial.complete&&partial.observedGroups==Json::array({"g"})&&partial.observedCategories==Json::array({2}));
    assert(partial.projection.at("groups")[0].at("categories")==Json::array({1}));
    auto merged=MergeGroupProjection(projected,partial.projection,false);
    assert(merged.at("categories").size()==2&&merged.at("groups").size()==1);
    auto conflict=groups;auto altered=groups[0];altered["name"]="Conflicting";conflict.push_back(altered);
    auto isolated=NormalizeGroupCatalog(Json::array({"g"}),conflict,Json::array({1,2}),categories);
    assert(!isolated.complete&&isolated.observedGroups.empty()&&isolated.observedCategories.size()==2);
    assert(!DefinitionFresh(0,100));
    assert(DefinitionFresh(100000000,100+DefinitionFreshness-1));
    assert(!DefinitionFresh(100000000,100+DefinitionFreshness));
    assert(!DefinitionFresh(101000000,100));
    CategoryDemand demand{"A",7,9,11,4,false};
    assert(demand.Matches("A",7,9,11,4));
    assert(!demand.Matches("B",7,9,11,4));
    assert(!demand.Matches("A",8,9,11,4));
    assert(!demand.Matches("A",7,10,11,4));
    assert(!demand.Matches("A",7,9,12,4));
    assert(!demand.Matches("A",7,9,11,5));
    assert(Due(0,100,0,false));
    assert(!Due(0,100,200,true));
    assert(!Due(100,100+RefreshInterval-1,0,true));
    assert(Due(100,100+RefreshInterval,0,true));
    assert(!Due(100,100+RefreshInterval,0,false));
    assert(Due(200,100,0,true));
    using namespace AlterEgo::AchievementDefinitions;
    const Json source={{"id",7},{"name",""},{"description","Description"},{"requirement","Requirement"},
        {"flags",Json::array({"Repeatable"})},{"tiers",Json::array({{{"count",1},{"points",2}},{{"count",5},{"points",3}}})},
        {"point_cap",-1},{"locked_text","Unlock me"},{"prerequisites",Json::array({8})},
        {"rewards",Json::array({{{"type","Item"},{"id",42},{"count",0}},{{"type","Mastery"},{"region","Tyria"}}})},
        {"bits",Json::array({Json::object(),{{"type","Item"},{"id",42}}})}};
    const auto live=ParseApi(source);
    const auto disk=DecodeStored(EncodeObservation(live,source));
    assert(live.tiers&&disk.tiers&&disk.tiers->size()==2&&disk.tiers->at(1).points==3);
    assert(disk.point_cap&&*disk.point_cap==-1&&disk.locked_text&&*disk.locked_text=="Unlock me");
    assert(disk.rewards&&disk.rewards->size()==2&&disk.rewards->at(0).count==0&&disk.rewards->at(1).region=="Tyria");
    assert(disk.prerequisites==std::vector<uint32_t>{8}&&disk.bits.size()==2&&disk.bits[0].type.empty());
    assert(HasFlag(disk,"Repeatable")&&disk.name.empty()&&disk.total_ap==5);
    auto sparse=source;sparse.erase("rewards");sparse.erase("point_cap");sparse.erase("locked_text");
    auto missing=DecodeStored(EncodeObservation(ParseApi(sparse),sparse));
    assert(!missing.rewards&&!missing.point_cap&&!missing.locked_text);
    namespace AP=AlterEgo::AchievementPresentation;
    unsigned offered=0;
    std::set<std::string> chipIds;
    for(const auto& option:AP::FilterOptions){
        assert(option.flag && (option.flag&(option.flag-1))==0 && !(offered&option.flag));
        assert(*option.id && *option.label && chipIds.insert(option.id).second);
        offered|=option.flag;
    }
    assert(offered==AP::AllFilters);
    // The shared multiselect is a presentation adapter, not a new filter model.
    for(unsigned mask=0;mask<=AP::AllFilters;++mask){
        auto ids=AP::SelectedFilterIds(mask);
        assert(AP::FilterMaskForIds(ids)==mask);
        ids.insert("unknown_future_filter");
        assert(AP::FilterMaskForIds(ids)==mask);
    }
    auto chosen=AP::SelectedFilterIds(AP::Mastery|AP::Item|AP::Locked);
    chosen.erase("mastery");
    assert(AP::FilterMaskForIds(chosen)==(AP::Item|AP::Locked));
    chosen.clear();assert(AP::FilterMaskForIds(chosen)==0);
    unsigned selected=AP::Mastery|AP::Item|AP::Locked;
    selected&=~AP::FilterOptions[2].flag;
    assert(selected==(AP::Item|AP::Locked));
    auto ordinary=disk;ordinary.flags.clear();
    AP::Progress evidence;evidence.done=false;evidence.current=1;
    auto points=AP::Calculate(ordinary,evidence);
    assert(points.earned==2&&points.remaining==3&&points.total==5);
    assert(AP::Calculate(ordinary,{}).remaining==std::nullopt);
    evidence.done=true;evidence.current.reset();
    assert(AP::Calculate(ordinary,evidence).earned==5);
    evidence.done=false;evidence.current=1;evidence.repeated=2;
    auto repeat=disk;repeat.point_cap=12;
    points=AP::Calculate(repeat,evidence);
    assert(points.earned==12&&points.remaining==0&&points.total==12);
    repeat.point_cap=-1;
    assert(!AP::Calculate(repeat,evidence).remaining);
    repeat.flags.push_back("Weekly");
    assert(!AP::Calculate(repeat,evidence).applicable);
    evidence.unlocked=false;
    assert(AP::Matches(AP::Mastery|AP::Item|AP::Locked|AP::RemainingAP,&ordinary,evidence,false,true));
    assert(!AP::Matches(AP::Locked,&ordinary,{},false,true));
    assert(!AP::Matches(AP::Title,&ordinary,evidence,false,true));
    assert(!AP::Matches(AP::RemainingAP,nullptr,evidence,false,true));
    AP::CategoryPoints category;category.Add(&ordinary,evidence);category.Add(nullptr,{});category.Add(&repeat,evidence);
    assert(category.known==1&&category.unknown==1&&category.recurring==1&&category.remaining==3);
    std::map<std::string,uint32_t> reverse;
    AP::ObserveName(reverse,"Duplicate",2);AP::ObserveName(reverse,"Duplicate",3);
    AP::ObserveName(reverse,"Parent: Unique",4);
    assert(AP::UniqueTextMatch(reverse,"Duplicate","Parent")==0);
    assert(AP::UniqueTextMatch(reverse,"Unique","Parent")==4);
    AP::ObserveName(reverse,"Unique",5);
    assert(AP::UniqueTextMatch(reverse,"Unique","Parent")==0);
    auto lookup=[](AP::ObjectiveKind kind,uint32_t id)->std::string{return kind==AP::ObjectiveKind::Miniature&&id==42?"Mini Name":"";};
    auto match=[](const std::string& text)->uint32_t{return text=="Unique"?7:0;};
    const auto mini=AP::ResolveObjective(Bit{"Minipet",42,""},1,lookup,match);
    assert(mini.kind==AP::ObjectiveKind::Miniature&&mini.id==42&&mini.label=="Mini Name");
    const auto item=AP::ResolveObjective(Bit{"Item",42,""},1,lookup,match);
    assert(item.kind==AP::ObjectiveKind::Item&&item.id==42&&item.label=="Item #42");
    // Cold/partial seed: visible reward and item objective IDs share a batch.
    AlterEgo::VisibleItemDemand itemDemand;
    itemDemand.Observe(84450,true,false); // reward
    itemDemand.Observe(item.id,true,false); // objective
    itemDemand.Observe(84450,true,false); // same item in another expanded entry
    itemDemand.Observe(104470,false,false); // clipped or hidden
    itemDemand.Observe(104492,true,true); // already cached
    itemDemand.Observe(0,true,false); // no exact identity
    assert((itemDemand.Ids()==std::vector<uint32_t>{84450,42}));
    AlterEgo::VisibleItemDemand nextFrame;
    nextFrame.Observe(84450,true,true); // published metadata ends missing demand
    assert(nextFrame.Ids().empty());
    const auto unknown=AP::ResolveObjective(Bit{},2,lookup,match);
    assert(unknown.kind==AP::ObjectiveKind::Unknown&&unknown.id==0&&unknown.label=="Step 3");
    const auto related=AP::ResolveObjective(Bit{"Text",0,"Unique"},3,lookup,match);
    assert(related.kind==AP::ObjectiveKind::Achievement&&related.id==7);
    assert(AP::ObjectiveState(false,false)==AP::BitState::Unknown);
    assert(AP::ObjectiveState(false,true)==AP::BitState::Incomplete);
    assert(AP::ObjectiveState(true,false)==AP::BitState::Complete);
    // Shiverpeak Explorer: surplus blank text slots must not become
    // synthetic remaining objectives. Keep the original account bit ordinals.
    {
        auto explorer=ordinary;
        explorer.max_count=175;
        explorer.bits.assign(177,Bit{"Text",0,"Named area"});
        explorer.bits[80]=Bit{"Text",0,""};
        explorer.bits[159]=Bit{"Text",0,""};
        explorer.bits[160]=Bit{"Text",0,"De Molish Post"};
        const auto visible=AP::VisibleObjectives(explorer);
        assert(visible.count==175&&!visible.Includes(explorer.bits[80])&&!visible.Includes(explorer.bits[159]));
        size_t complete=0,remaining=0;
        for(size_t i=0;i<explorer.bits.size();++i){
            if(!visible.Includes(explorer.bits[i]))continue;
            const auto state=AP::ObjectiveState(i!=160,true);
            complete+=state==AP::BitState::Complete;
            remaining+=state==AP::BitState::Incomplete;
        }
        assert(complete==174&&remaining==1&&visible.Includes(explorer.bits[160]));
        assert(explorer.bits.size()==177&&explorer.bits[160].text=="De Molish Post");
        explorer.max_count=177;
        assert(AP::VisibleObjectives(explorer).count==177);
        explorer.max_count=176;
        assert(AP::VisibleObjectives(explorer).count==177);
        explorer.max_count=0;
        assert(AP::VisibleObjectives(explorer).count==177);
        explorer.max_count=175;
        explorer.bits[80]=Bit{"Item",42,""};
        explorer.bits[159]=Bit{};
        assert(AP::VisibleObjectives(explorer).count==177);
        explorer.bits[80]=Bit{"Text",42,""};
        assert(AP::VisibleObjectives(explorer).count==177);
        explorer.bits[80]=Bit{"Text",0,""};
        assert(AP::VisibleObjectives(explorer).count==176);
        assert(AP::VisibleObjectives(explorer).Includes(explorer.bits[159]));
    }
    // Tropical Explorer: completed fixed-count achievement may have no bits.
    auto all=ordinary;all.max_count=4;all.bits.resize(4);
    assert(AP::ObjectiveState(all,true,false,false)==AP::BitState::Complete);
    assert(AP::ObjectiveState(all,true,false,true)==AP::BitState::Complete);
    assert(AP::ObjectiveState(all,false,false,true)==AP::BitState::Incomplete);
    assert(AP::ObjectiveState(all,false,false,false)==AP::BitState::Unknown);
    auto subset=all;subset.max_count=3;
    assert(AP::ObjectiveState(subset,true,false,true)==AP::BitState::Unknown);
    assert(AP::ObjectiveState(subset,true,true,false)==AP::BitState::Complete);
    auto cyclic=all;cyclic.flags={"Repeatable"};
    assert(AP::ObjectiveState(cyclic,true,false,true)==AP::BitState::Incomplete);
    cyclic.flags={"Weekly"};
    assert(AP::ObjectiveState(cyclic,true,false,false)==AP::BitState::Unknown);
    AP::Progress finished;finished.done=true;
    assert(AP::TierState(all,finished,4)==AP::BitState::Complete);
    assert(AP::TierState(repeat,finished,4)==AP::BitState::Unknown);
    finished.done=false;finished.current=2;
    assert(AP::TierState(all,finished,2)==AP::BitState::Complete);
    assert(AP::TierState(all,finished,4)==AP::BitState::Incomplete);
    {
        // Sparse full-account data must not turn known zeroes into unknowns.
        const auto unstarted=AP::ResolveProgress(true,nullptr,nullptr);
        assert(unstarted.done==false&&unstarted.current==0&&unstarted.repeated==0&&!unstarted.unlocked);
        const auto noSnapshot=AP::ResolveProgress(false,nullptr,nullptr);
        assert(!noSnapshot.done&&!noSnapshot.current);
        // Unqualified legacy projection supplies no field-presence evidence.
        AP::Progress projection;
        assert(!AP::ResolveProgress(false,nullptr,&projection).current);
        AP::Progress sparseRow;sparseRow.done=false;
        assert(!AP::ResolveProgress(true,&sparseRow,&projection).current);
        auto fish=all;fish.bits.clear();fish.max_count=25;fish.total_ap=7;
        fish.tiers=std::vector<Tier>{{1,1},{5,1},{10,2},{25,3}};
        assert(AP::ObjectiveCount(fish,unstarted,25)==0);
        assert(AP::Calculate(fish,unstarted).earned==0&&AP::Calculate(fish,unstarted).remaining==7);
        for(const auto& tier:*fish.tiers)assert(AP::TierState(fish,unstarted,tier.count)==AP::BitState::Incomplete);
        auto bee=fish;bee.max_count=1;bee.total_ap=3;bee.tiers=std::vector<Tier>{{1,3}};
        assert(AP::ObjectiveCount(bee,unstarted,1)==0&&AP::Calculate(bee,unstarted).remaining==3);
        auto skimming=fish;skimming.max_count=20;skimming.total_ap=2;skimming.tiers=std::vector<Tier>{{1,1},{20,1}};
        AP::Progress partialProgress;partialProgress.done=false;partialProgress.current=3;
        const auto observed=AP::ResolveProgress(true,&partialProgress,&projection);
        assert(AP::ObjectiveCount(skimming,observed,20)==3&&AP::Calculate(skimming,observed).remaining==1);
        assert(AP::ResolvedObjectiveState(all,unstarted,false,false)==AP::BitState::Incomplete);
        assert(AP::ResolvedObjectiveState(all,noSnapshot,false,false)==AP::BitState::Unknown);
        assert(AP::Matches(AP::Incomplete|AP::RemainingAP,&fish,unstarted,false,true));
        AP::CategoryPoints zeroCategory;zeroCategory.Add(&fish,unstarted);zeroCategory.Add(&bee,unstarted);
        assert(zeroCategory.unknown==0&&zeroCategory.remaining==10);
        projection.current=4;projection.done=true;
        const auto optimistic=AP::ResolveProgress(true,&partialProgress,&projection);
        assert(optimistic.current==4&&optimistic.done==true);
        AP::Progress prior;prior.current=9;prior.repeated=2;prior.done=true;
        AP::Progress rollover;rollover.current=0;rollover.repeated=3;rollover.done=false;
        auto resolved=AP::ResolveProgress(true,&prior,&rollover);
        assert(resolved.current==0&&resolved.repeated==3&&resolved.done==false);
        resolved=AP::ResolveProgress(true,&rollover,&prior);
        assert(resolved.current==0&&resolved.repeated==3&&resolved.done==false);
        AP::Progress advance=rollover;advance.current=1;
        resolved=AP::ResolveProgress(true,&rollover,&advance);
        assert(resolved.current==1&&resolved.repeated==3&&resolved.done==false);
        assert(AP::RetainLocalProgress(200,100,3,0,false,2,9,true));
        assert(!AP::RetainLocalProgress(100,200,3,0,false,2,9,true));
        assert(!AP::RetainLocalProgress(200,100,2,9,true,3,0,false));
        assert(AP::RetainLocalProgress(200,100,3,1,false,3,0,false));
        assert(!AP::RetainLocalProgress(100,200,0,9,true,0,0,false));
        assert(!AP::RetainLocalProgress(100,0,0,9,true,0,0,false));
        assert(AP::ObservationInPeriod(100000001,101000000,100));
        assert(!AP::ObservationInPeriod(99999999,100000001,100));
        assert(!AP::ObservationInPeriod(0,100000001,100));
        AP::Progress knownZero;knownZero.current=0;knownZero.repeated=0;knownZero.done=false;
        resolved=AP::ResolveProgress(false,nullptr,&knownZero);
        assert(resolved.current==0&&resolved.repeated==0&&resolved.done==false);
        auto older=rollover;older.current=1;older.done=false;
        auto completed=rollover;completed.current=5;completed.done=true;
        resolved=AP::ResolveProgress(true,&completed,&older);
        assert(resolved.current==5&&resolved.done==true);
    }
    using namespace AlterEgo::ArtworkRequest;
    assert(AchievementKey(42)!=MiniatureKey(42)&&MiniatureKey(42)!=SkinKey(42));
    assert(AchievementKey(42)!=(0x40000000u|42)&&MiniatureKey(42)!=(0x40000000u|42));
    assert(AchievementKey(0)==0&&MiniatureKey(0x1000000u)==0);
    return 0;
}
