#include "../src/AchievementNamesCore.h"
#include <cassert>
#include <map>
using namespace AlterEgo::AchievementNames;

template<class F> static bool rejects(F f) {
    try { f(); return false; } catch (const std::exception&) { return true; }
}
int case_achievement_names(int,char**) {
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
    return 0;
}
