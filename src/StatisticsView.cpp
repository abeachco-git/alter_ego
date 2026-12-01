#include "StatisticsView.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "RefreshStatusCore.h"
#include "CompletionTheme.h"
#include <cstdio>
namespace AlterEgo::StatisticsView {
using namespace Statistics;
static std::string Hours(int64_t n){if(n<0)return "Unknown";char b[64];std::snprintf(b,sizeof(b),"%.1fh",double(n)/3600.0);return b;}
static std::string Decimal(double n){char b[64];std::snprintf(b,sizeof(b),"%.2f",n);return b;}
static std::string AgeText(const Row& r){return !r.Core()||r.birthday.days<0?"Unknown":r.birthday.years?std::to_string(r.birthday.years)+"y "+std::to_string(r.birthday.remainder)+"d":std::to_string(r.birthday.days)+"d";}
static std::string Days(int n){return n<0?"Unknown":n==0?"Today":std::to_string(n)+"d";}
static std::string Count(int64_t n){return n<0?"Unknown":std::to_string(n);}
static std::string RateText(std::optional<double> n){return n?Decimal(*n):"Unknown";}
static std::string Login(const Row& r){return r.login>0?RefreshStatus::Age(r.login,std::time(nullptr)):"Unknown";}
static void CharacterName(const Row& r,bool all,const Actions& a){
    ImGui::PushID(r.account.c_str());ImGui::PushID(r.name.c_str());
    const std::string label=r.name+(all&&!r.label.empty()?" ("+r.label+")":"");
    if(r.id>0&&r.Core()){
        ImGui::PushStyleColor(ImGuiCol_Text,a.color(r.profession));
        if(ImGui::Selectable(label.c_str(),false))a.open(r);
        ImGui::PopStyleColor();
    }else ImGui::TextUnformatted(label.c_str());
    if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",label.c_str());
    UI::EntityContext("##stat_character",[&]{CopyNameMenuItem(r.name);});
    ImGui::PopID();ImGui::PopID();
}
static void Cell(int col,const std::string& s,bool right=false){
    ImGui::TableSetColumnIndex(col);
    if(right){const float dx=ImGui::GetContentRegionAvail().x-ImGui::CalcTextSize(s.c_str()).x;if(dx>0)ImGui::SetCursorPosX(ImGui::GetCursorPosX()+dx);}
    ImGui::TextUnformatted(s.c_str());
}
static bool Section(int bit,const char* title,int& expanded,const Actions& a){
    ImGui::Spacing();ImGui::Separator();
    ImGui::PushID(bit);
    bool open=(expanded&(1<<bit))!=0;
    bool toggle=CompletionTheme::CenteredSectionToggle(open,title);
    CompletionTheme::SectionHeading(title,nullptr);
    const auto target=CompletionTheme::BeginHeadingTarget("##section_heading_target");
    toggle=ImGui::IsItemClicked(ImGuiMouseButton_Left)||toggle;
    CompletionTheme::EndHeadingTarget(target);
    if(toggle){expanded^=1<<bit;a.save();open=!open;}
    ImGui::PopID();
    return open;
}
static constexpr ImGuiTableFlags TableFlags=ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_Resizable|ImGuiTableFlags_SizingStretchProp;
static void Pair(const char* label,const std::string& value){ImGui::TableNextRow();Cell(0,label);Cell(1,value,true);}
static void Bars(std::vector<Group> groups,int64_t total,bool hours,const Actions& a){
    const auto value=[&](const Group& g){return hours?g.totals.seconds:int64_t(g.totals.count);};
    std::stable_sort(groups.begin(),groups.end(),[&](const auto& x,const auto& y){return value(x)!=value(y)?value(x)>value(y):x.name<y.name;});
    const int64_t maxValue=groups.empty()?0:value(groups.front());
    if(!total||!maxValue){ImGui::TextDisabled("No positive reported values.");return;}
    for(const auto& g:groups){
        if(hours&&!g.totals.playCount)continue;
        const auto n=value(g);const auto color=hours?a.color(g.name):ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram);
        if(hours){a.professionIcon(g.name);ImGui::TextColored(color,"%s",g.name.c_str());}
        else ImGui::TextUnformatted(g.name.c_str());
        const auto desc=(hours?Hours(n):Count(n))+" / "+Decimal(double(n)*100.0/total)+"%";
        const float right=ImGui::GetWindowContentRegionMax().x-ImGui::CalcTextSize(desc.c_str()).x;
        if(right>ImGui::GetItemRectMax().x-ImGui::GetWindowPos().x+ImGui::GetStyle().ItemSpacing.x){ImGui::SameLine();if(right>ImGui::GetCursorPosX())ImGui::SetCursorPosX(right);}
        ImGui::TextUnformatted(desc.c_str());
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram,color);
        ImGui::ProgressBar(float(double(n)/maxValue),ImVec2(-1,ImGui::GetTextLineHeight()*.55f),"");
        ImGui::PopStyleColor();
    }
}
static std::pair<int,bool> Sort(int fallback,bool asc){
    if(auto* specs=ImGui::TableGetSortSpecs();specs&&specs->SpecsCount>0){const auto& s=specs->Specs[0];specs->SpecsDirty=false;return {int(s.ColumnUserID),s.SortDirection==ImGuiSortDirection_Ascending};}
    return {fallback,asc};
}
static void CharacterTable(const std::vector<Row>& rows,bool all,const Actions& a){
    if(!ImGui::BeginTable("##character_statistics",7,TableFlags|ImGuiTableFlags_Sortable))return;
    ImGui::TableSetupColumn("Character",ImGuiTableColumnFlags_WidthStretch,2,Name+1);
    ImGui::TableSetupColumn("Profession",0,0,Profession+1);ImGui::TableSetupColumn("Age",0,0,Age+1);
    ImGui::TableSetupColumn("Hours",ImGuiTableColumnFlags_DefaultSort|ImGuiTableColumnFlags_PreferSortDescending,0,Playtime+1);
    ImGui::TableSetupColumn("Deaths",ImGuiTableColumnFlags_PreferSortDescending,0,Deaths+1);
    ImGui::TableSetupColumn("Deaths/hr",ImGuiTableColumnFlags_PreferSortDescending,0,DeathRate+1);
    ImGui::TableSetupColumn("Last login",ImGuiTableColumnFlags_PreferSortDescending,0,LastLogin+1);
    ImGui::TableHeadersRow();const auto [col,asc]=Sort(Playtime+1,false);
    for(const auto* r:Ordered(rows,col-1,asc)){
        ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);CharacterName(*r,all,a);
        Cell(1,r->Core()&&!r->profession.empty()?r->profession:"Unknown");Cell(2,AgeText(*r),true);
        Cell(3,Hours(r->Core()?r->seconds:-1),true);Cell(4,Count(r->Core()?r->deaths:-1),true);Cell(5,RateText(Rate(*r)),true);Cell(6,Login(*r),true);
    }ImGui::EndTable();
}
static void ProfessionTable(std::vector<Group> groups,const Actions& a){
    if(!ImGui::BeginTable("##profession_statistics",5,TableFlags|ImGuiTableFlags_Sortable))return;
    ImGui::TableSetupColumn("Profession",0,0,1);ImGui::TableSetupColumn("Characters",0,0,2);
    ImGui::TableSetupColumn("Hours",ImGuiTableColumnFlags_DefaultSort|ImGuiTableColumnFlags_PreferSortDescending,0,3);
    ImGui::TableSetupColumn("Deaths",ImGuiTableColumnFlags_PreferSortDescending,0,4);
    ImGui::TableSetupColumn("Deaths/hr",ImGuiTableColumnFlags_PreferSortDescending,0,5);
    ImGui::TableHeadersRow();const auto [col,asc]=Sort(3,false);
    auto metric=[&](const Group& g)->std::optional<double>{const auto& t=g.totals;if(col==2)return double(t.count);if(col==3&&t.playCount)return double(t.seconds);if(col==4&&t.deathCount)return double(t.deaths);if(col==5)return t.Rate();return std::nullopt;};
    std::stable_sort(groups.begin(),groups.end(),[&](const auto& x,const auto& y){
        if(col==1)return asc?x.name<y.name:x.name>y.name;
        const auto xv=metric(x),yv=metric(y);if(bool(xv)!=bool(yv))return bool(xv);
        if(xv&&*xv!=*yv)return asc?*xv<*yv:*xv>*yv;return x.name<y.name;
    });
    for(const auto& g:groups){
        ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);a.professionIcon(g.name);ImGui::TextColored(a.color(g.name),"%s",g.name.c_str());
        Cell(1,Count(g.totals.count),true);Cell(2,Hours(g.totals.playCount?g.totals.seconds:-1),true);
        Cell(3,Count(g.totals.deathCount?g.totals.deaths:-1),true);Cell(4,RateText(g.totals.Rate()),true);
    }ImGui::EndTable();
}
void Render(const std::vector<Row>& rows,size_t unknownAccounts,bool all,int& expanded,const Actions& a){
    const auto report=Summarize(rows);const auto& t=report.totals;
    ImGui::TextWrapped("Cached current roster: %zu of %zu characters with verified details; %zu with crafting data.",t.known,t.count,report.craftKnown);
    if(unknownAccounts)ImGui::TextWrapped("%zu account(s) have an unavailable or unverified roster.",unknownAccounts);
    ImGui::TextWrapped("Totals exclude deleted characters and unknown data. Login is locally observed.");
    if(rows.empty())ImGui::TextDisabled("No verified roster entries are available in this scope.");
    if(Section(0,"Overview",expanded,a)&&ImGui::BeginTable("##overview",2,TableFlags)){
        Pair("Known roster characters",Count(t.count));Pair("Level 80",t.known?Count(t.level80):"Unknown");Pair("Reported playtime",Hours(t.playCount?t.seconds:-1));
        Pair("Reported deaths",Count(t.deathCount?t.deaths:-1));Pair("Average age",t.ageCount?Decimal(double(t.ageDays)/t.ageCount/365.2425)+"y":"Unknown");Pair("Deaths per hour",RateText(t.Rate()));ImGui::EndTable();
    }
    if(Section(1,"Upcoming Birthdays",expanded,a)){
        ImGui::TextDisabled("Next annual anniversary (local calendar), soonest first.");
        if(ImGui::BeginTable("##birthdays",3,TableFlags)){
            ImGui::TableSetupColumn("Character",ImGuiTableColumnFlags_WidthStretch,2);ImGui::TableSetupColumn("Turning");ImGui::TableSetupColumn("Upcoming");ImGui::TableHeadersRow();
            for(const auto* r:Ordered(rows,Birthday,true)){if(!Value(*r,Birthday))continue;ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);CharacterName(*r,all,a);Cell(1,Count(r->birthday.turning)+"y",true);Cell(2,Days(r->birthday.until),true);}
            ImGui::EndTable();
        }
    }
    if(Section(2,"Character Records",expanded,a)&&ImGui::BeginTable("##records",3,TableFlags)){
        struct Record {const char* label;int col;bool asc;};
        const Record records[]={{"Oldest",Age,false},{"Youngest",Age,true},{"Most played",Playtime,false},{"Least played",Playtime,true},{"Most deaths",Deaths,false},{"Least deaths",Deaths,true},{"Longest inactive",LastLogin,true}};
        for(const auto& rec:records){
            const auto ordered=Ordered(rows,rec.col,rec.asc);ImGui::TableNextRow();Cell(0,rec.label);ImGui::TableSetColumnIndex(1);
            if(ordered.empty()||!Value(*ordered.front(),rec.col)){ImGui::TextDisabled("Unknown");continue;}
            const auto& r=*ordered.front();ImGui::PushID(rec.label);CharacterName(r,all,a);ImGui::PopID();
            Cell(2,rec.col==Age?AgeText(r):rec.col==Playtime?Hours(r.seconds):rec.col==Deaths?Count(r.deaths):Login(r),true);
        }ImGui::EndTable();
    }
    if(Section(3,"Playtime by Profession",expanded,a))Bars(report.professions,t.seconds,true,a);
    if(Section(4,"Character Statistics",expanded,a))CharacterTable(rows,all,a);
    if(Section(5,"Profession Statistics",expanded,a))ProfessionTable(report.professions,a);
    if(Section(6,"Race Distribution",expanded,a))Bars(report.races,int64_t(t.count),false,a);
    if(Section(7,"Crafting Disciplines",expanded,a)&&ImGui::BeginTable("##crafts",3,TableFlags|ImGuiTableFlags_Sortable)){
        ImGui::TableSetupColumn("Discipline",ImGuiTableColumnFlags_DefaultSort,0,1);ImGui::TableSetupColumn("Character",0,0,2);
        ImGui::TableSetupColumn("Level",ImGuiTableColumnFlags_PreferSortDescending,0,3);ImGui::TableHeadersRow();
        struct CraftRow {const Row* row;const Craft* craft;};std::vector<CraftRow> list;
        for(const auto& r:rows)if(r.craftStamp>0)for(const auto& craft:r.crafts)list.push_back({&r,&craft});
        const auto [col,asc]=Sort(1,true);
        std::stable_sort(list.begin(),list.end(),[&](const auto& x,const auto& y){
            if(col==3){const auto a=x.craft->level,b=y.craft->level;if((a>=0)!=(b>=0))return a>=0;if(a!=b)return asc?a<b:a>b;}
            if(col==2&&x.row->name!=y.row->name)return asc?x.row->name<y.row->name:x.row->name>y.row->name;
            if(x.craft->name!=y.craft->name)return asc?x.craft->name<y.craft->name:x.craft->name>y.craft->name;
            return IdentityLess(*x.row,*y.row);
        });
        for(const auto& cr:list){ImGui::PushID(cr.craft->name.c_str());ImGui::TableNextRow();Cell(0,cr.craft->name);ImGui::TableSetColumnIndex(1);CharacterName(*cr.row,all,a);Cell(2,Count(cr.craft->level),true);ImGui::PopID();}
        ImGui::EndTable();
    }
}
}
