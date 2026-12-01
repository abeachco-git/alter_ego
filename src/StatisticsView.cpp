#include "StatisticsView.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "RefreshStatusCore.h"
#include "CompletionTheme.h"
#include <cstdio>
namespace AlterEgo::StatisticsView {
using namespace Statistics;
static std::string GroupDigits(std::string s){
    const auto dot=s.find('.');size_t end=dot==std::string::npos?s.size():dot;
    while(end>3){end-=3;s.insert(end,",");}return s;
}
static std::string Hours(int64_t n){if(n<0)return "Unknown";char b[64];std::snprintf(b,sizeof(b),"%.1f",double(n)/3600.0);return GroupDigits(b)+"h";}
static std::string Decimal(double n){char b[64];std::snprintf(b,sizeof(b),"%.2f",n);return b;}
static std::string AgeText(const Row& r){return !r.Core()||r.birthday.days<0?"Unknown":r.birthday.years?std::to_string(r.birthday.years)+"y "+std::to_string(r.birthday.remainder)+"d":std::to_string(r.birthday.days)+"d";}
static std::string Days(int n){return n<0?"Unknown":n==0?"Today":std::to_string(n)+"d";}
static std::string Count(int64_t n){return n<0?"Unknown":GroupDigits(std::to_string(n));}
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
    ImGui::Separator();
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
static float Em(float n){return n*ImGui::GetFontSize();}
static void Fixed(const char* label,float em,ImGuiTableColumnFlags flags=0,ImGuiID id=0){ImGui::TableSetupColumn(label,flags|ImGuiTableColumnFlags_WidthFixed,Em(em),id);}
static bool WideTable(const char* id,int cols,size_t rows,float minEm){
    const float width=Em(minEm);const float available=ImGui::GetContentRegionAvail().x;
    if(available>=width)return ImGui::BeginTable(id,cols,TableFlags|ImGuiTableFlags_Sortable);
    const float height=(rows+1)*(ImGui::GetTextLineHeightWithSpacing()+2*ImGui::GetStyle().CellPadding.y)+ImGui::GetStyle().ScrollbarSize+4;
    return ImGui::BeginTable(id,cols,TableFlags|ImGuiTableFlags_Sortable|ImGuiTableFlags_ScrollX,ImVec2(0,height),width);
}
static bool CompactTable(const char* id,int cols,float em,ImGuiTableFlags extra=0){
    return ImGui::BeginTable(id,cols,TableFlags|extra,ImVec2(std::min(ImGui::GetContentRegionAvail().x,Em(em)),0));
}
static void Pair(const char* label,const std::string& value){ImGui::TableNextRow();Cell(0,label);Cell(1,value,true);}
static void Bars(const char* id,std::vector<Group> groups,int64_t total,bool hours,const Actions& a){
    const auto value=[&](const Group& g){return hours?g.totals.seconds:int64_t(g.totals.count);};
    std::stable_sort(groups.begin(),groups.end(),[&](const auto& x,const auto& y){return value(x)!=value(y)?value(x)>value(y):x.name<y.name;});
    if(total<=0){ImGui::TextDisabled("No positive reported values.");return;}
    const float available=ImGui::GetContentRegionAvail().x;
    if(!ImGui::BeginTable(id,3,ImGuiTableFlags_SizingStretchProp,ImVec2(std::min(available,Em(58)),0)))return;
    Fixed("Name",std::min(11.f,available/ImGui::GetFontSize()*.32f));
    ImGui::TableSetupColumn("Share",ImGuiTableColumnFlags_WidthStretch);
    Fixed("Value",hours?12.f:9.f);
    for(const auto& g:groups){
        if(hours&&!g.totals.playCount)continue;
        const auto n=value(g);const auto color=hours?a.color(g.name):ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram);
        ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);
        if(hours&&g.name!="Unknown"){a.professionIcon(g.name);ImGui::TextColored(color,"%s",g.name.c_str());}
        else ImGui::TextUnformatted(g.name.c_str());
        ImGui::TableSetColumnIndex(1);ImGui::PushStyleColor(ImGuiCol_PlotHistogram,color);
        ImGui::ProgressBar(float(double(n)/total),ImVec2(-1,ImGui::GetTextLineHeight()*.65f),"");
        ImGui::PopStyleColor();
        Cell(2,(hours?Hours(n):Count(n))+" / "+Decimal(double(n)*100.0/total)+"%",true);
    }
    ImGui::EndTable();
}
static std::pair<int,bool> Sort(int fallback,bool asc){
    if(auto* specs=ImGui::TableGetSortSpecs();specs&&specs->SpecsCount>0){const auto& s=specs->Specs[0];specs->SpecsDirty=false;return {int(s.ColumnUserID),s.SortDirection==ImGuiSortDirection_Ascending};}
    return {fallback,asc};
}
static void CharacterTable(const std::vector<Row>& rows,bool all,const Actions& a){
    if(!WideTable("##character_statistics_v2",9,rows.size(),78))return;
    ImGui::TableSetupColumn("Character",ImGuiTableColumnFlags_WidthStretch,1,Name+1);
    Fixed("Profession",10,0,Profession+1);Fixed("Level",4,0,Level+1);Fixed("Age",7,0,Age+1);
    Fixed("Birthday in",8,0,Birthday+1);Fixed("Hours",7,ImGuiTableColumnFlags_DefaultSort|ImGuiTableColumnFlags_PreferSortDescending,Playtime+1);
    Fixed("Deaths",6,ImGuiTableColumnFlags_PreferSortDescending,Deaths+1);Fixed("Deaths/hr",7,ImGuiTableColumnFlags_PreferSortDescending,DeathRate+1);
    Fixed("Last login",8,ImGuiTableColumnFlags_PreferSortDescending,LastLogin+1);
    ImGui::TableHeadersRow();const auto [col,asc]=Sort(Playtime+1,false);
    for(const auto* r:Ordered(rows,col-1,asc)){
        ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);CharacterName(*r,all,a);
        Cell(1,r->Core()&&!r->profession.empty()?r->profession:"Unknown");Cell(2,Count(r->Core()?r->level:-1),true);Cell(3,AgeText(*r),true);
        Cell(4,Days(r->Core()?r->birthday.until:-1),true);
        if(r->Core()&&r->birthday.until>=0&&ImGui::IsItemHovered()){
            const auto born=CharacterCalendar::Parse(r->created);
            const auto next=CharacterCalendar::Anniversary(born,born.year+r->birthday.turning);
            ImGui::SetTooltip("Turning %d on %04d-%02d-%02d (local calendar)",r->birthday.turning,next.year,next.month,next.day);
        }
        Cell(5,Hours(r->Core()?r->seconds:-1),true);Cell(6,Count(r->Core()?r->deaths:-1),true);Cell(7,RateText(Rate(*r)),true);Cell(8,Login(*r),true);
    }ImGui::EndTable();
}
static void CapacityTable(const std::vector<Row>& rows,bool all,const Actions& a){
    if(!WideTable("##character_capacity",7,rows.size()+1,66))return;
    ImGui::TableSetupColumn("Character",ImGuiTableColumnFlags_WidthStretch,1,Name+1);
    Fixed("Bag slots",7,0,BagSlots+1);Fixed("Equipped",7,0,EquippedBags+1);
    Fixed("Inventory",7,0,InventorySlots+1);Fixed("Free",6,ImGuiTableColumnFlags_PreferSortDescending,FreeSlots+1);
    Fixed("Build tabs",8,0,BuildTabs+1);Fixed("Equip. tabs",8,0,EquipmentTabs+1);
    ImGui::TableHeadersRow();const auto [col,asc]=Sort(Name+1,true);
    int64_t totals[6]={};size_t known[6]={};
    for(const auto* r:Ordered(rows,col-1,asc)){
        ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);CharacterName(*r,all,a);
        for(int i=0;i<6;++i){
            const auto n=Value(*r,BagSlots+i);
            Cell(i+1,Count(n?int64_t(*n):-1),true);
            if(n){totals[i]+=int64_t(*n);++known[i];}
        }
    }
    ImGui::TableNextRow();Cell(0,"Known total");
    for(int i=0;i<6;++i){
        Cell(i+1,Count(known[i]?totals[i]:-1),true);
        if(ImGui::IsItemHovered())ImGui::SetTooltip("%zu of %zu characters reported",known[i],rows.size());
    }
    ImGui::EndTable();
    ImGui::TextDisabled("Reported bag slots include unequipped entries. Free means explicitly empty.");
}
static void ProfessionTable(std::vector<Group> groups,const Actions& a){
    if(!CompactTable("##profession_statistics_v2",5,48,ImGuiTableFlags_Sortable))return;
    ImGui::TableSetupColumn("Profession",ImGuiTableColumnFlags_WidthStretch,1,1);Fixed("Characters",8,0,2);
    Fixed("Hours",8,ImGuiTableColumnFlags_DefaultSort|ImGuiTableColumnFlags_PreferSortDescending,3);
    Fixed("Deaths",7,ImGuiTableColumnFlags_PreferSortDescending,4);
    Fixed("Deaths/hr",8,ImGuiTableColumnFlags_PreferSortDescending,5);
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
static void FactTooltip(int64_t stamp,const std::string& extra={}){
    if(stamp>0&&ImGui::IsItemHovered()){
        const auto age=RefreshStatus::Age(stamp,std::time(nullptr));
        ImGui::SetTooltip("Retrieved %s%s%s",age.c_str(),extra.empty()?"":"\n",extra.c_str());
    }
}
static void AccountTable(const std::vector<AccountRow>& accounts,const std::vector<Row>& rows){
    if(accounts.empty()){ImGui::TextDisabled("No linked accounts in this scope.");return;}
    for(const auto& account:accounts){
        ImGui::PushID(account.id.c_str());
        if(accounts.size()>1)ImGui::TextUnformatted(account.label.c_str());
        struct Metric {std::string label,value,detail;int64_t stamp=0;};
        std::vector<Metric> profile,storage,collections;
        const auto fact=[&](auto& list,const char* label,const char* key,bool hours=false,bool date=false,bool optional=false){
            const auto it=account.facts.find(key);
            if(it==account.facts.end()){if(!optional)list.push_back({label,"Unknown",{},0});return;}
            const auto& value=it->second;
            std::string display="Unknown",detail;
            if(date&&value.text){
                const auto born=CharacterCalendar::Parse(*value.text);
                const auto age=CharacterCalendar::Evaluate(born,CharacterCalendar::LocalToday());
                if(age.days>=0){display=std::to_string(age.years)+"y "+std::to_string(age.remainder)+"d";detail="Created: "+value.text->substr(0,10);}
            }else if(value.number)display=hours?Hours(*value.number):Count(*value.number);
            if(!optional||display!="Unknown")list.push_back({label,display,detail,value.stamp});
        };
        fact(profile,"Account age","created",false,true);
        fact(profile,"Lifetime playtime","age",true);
        const auto roster=RosterPlaytime(account,rows),outside=UnattributedPlaytime(account,rows);
        profile.push_back({"Current roster playtime",roster?Hours(*roster):"Unknown","Requires a complete verified roster.",0});
        profile.push_back({"Unattributed playtime",outside?Hours(*outside):"Unknown","Estimate: lifetime minus current roster; different retrieval times or deleted characters can contribute.",0});
        fact(profile,"Build storage slots","build_storage_slots");fact(profile,"Fractal level","fractal_level");
        fact(profile,"WvW rank","wvw_rank");fact(profile,"Daily achievement points","daily_ap");fact(profile,"Monthly achievement points","monthly_ap");
        const auto slots=[&](const char* label,int64_t count,int64_t stamp){
            storage.push_back({label,Count(count),{},stamp});
        };
        slots("Bank tabs",account.bank>=0&&account.bank%30==0?account.bank/30:-1,account.bankStamp);
        slots("Bank slots",account.bank,account.bankStamp);slots("Free bank slots",account.bankFree,account.bankStamp);
        slots("Shared inventory slots",account.shared,account.sharedStamp);slots("Free shared slots",account.sharedFree,account.sharedStamp);
        slots("Legendary armory types",account.armoryTypes,account.armoryStamp);slots("Legendary armory copies",account.armoryCopies,account.armoryStamp);
        fact(collections,"Mastery levels","mastery_levels",false,false,true);
        fact(collections,"Mastery points earned","mastery_earned",false,false,true);
        fact(collections,"Mastery points spent","mastery_spent",false,false,true);
        fact(collections,"Luck","progression/luck",false,false,true);
        fact(collections,"Mount types","mount_types",false,false,true);fact(collections,"Mount skins","mount_skins",false,false,true);
        fact(collections,"Gliders","gliders",false,false,true);fact(collections,"Miniatures","minis",false,false,true);
        fact(collections,"Dyes","dyes",false,false,true);fact(collections,"Outfits","outfits",false,false,true);
        fact(collections,"Recipes","account_recipes",false,false,true);fact(collections,"Wardrobe skins","skin_ownership",false,false,true);
        const auto draw=[&](const char* id,const char* heading,const std::vector<Metric>& metrics){
            ImGui::TextUnformatted(heading);
            if(CompactTable(id,2,37)){
                ImGui::TableSetupColumn("Metric",ImGuiTableColumnFlags_WidthStretch);Fixed("Value",11);
                for(const auto& metric:metrics){
                    Pair(metric.label.c_str(),metric.value);
                    if(metric.stamp>0)FactTooltip(metric.stamp,metric.detail);
                    else if(!metric.detail.empty()&&ImGui::IsItemHovered())ImGui::SetTooltip("%s",metric.detail.c_str());
                }
                ImGui::EndTable();
            }
        };
        const bool side=ImGui::GetContentRegionAvail().x>=Em(76);
        ImGui::BeginGroup();draw("##account_profile","Profile & progression",profile);ImGui::EndGroup();
        if(side)ImGui::SameLine();
        ImGui::BeginGroup();draw("##account_storage","Storage & armory",storage);ImGui::EndGroup();
        if(!collections.empty())draw("##account_collections","Verified collections",collections);
        else ImGui::TextDisabled("Additional collection totals are not yet verified.");
        ImGui::PopID();
    }
}
void Render(const std::vector<Row>& rows,const std::vector<AccountRow>& accounts,size_t unknownAccounts,bool all,int& expanded,const Actions& a){
    const auto report=Summarize(rows);const auto& t=report.totals;
    ImGui::TextDisabled("Roster: %zu/%zu verified | Crafting: %zu/%zu",t.known,t.count,report.craftKnown,t.count);
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Current roster only; deleted characters excluded. Login is locally observed. Unknown values excluded from totals.");
    if(unknownAccounts)ImGui::TextWrapped("%zu account(s) have an unavailable or unverified roster.",unknownAccounts);
    if(rows.empty())ImGui::TextDisabled("No verified roster entries are available in this scope.");
    if(Section(0,"Overview",expanded,a)&&CompactTable("##overview_v2",2,30)){
        ImGui::TableSetupColumn("Metric",ImGuiTableColumnFlags_WidthStretch);Fixed("Value",10);
        Pair("Characters",Count(t.count));Pair("Level 80",t.known?Count(t.level80)+" / "+Count(t.count):"Unknown");
        Pair("Playtime",Hours(t.playCount?t.seconds:-1));Pair("Deaths",Count(t.deathCount?t.deaths:-1));
        Pair("Average age",t.ageCount?Decimal(double(t.ageDays)/t.ageCount/365.2425)+"y":"Unknown");Pair("Deaths/hr",RateText(t.Rate()));ImGui::EndTable();
    }
    if(Section(4,"Character Statistics",expanded,a))CharacterTable(rows,all,a);
    if(Section(1,"Character Capacity",expanded,a))CapacityTable(rows,all,a);
    if(Section(2,"Account Statistics",expanded,a))AccountTable(accounts,rows);
    if(Section(3,"Playtime by Profession",expanded,a))Bars("##playtime",report.professions,t.seconds,true,a);
    if(Section(5,"Profession Statistics",expanded,a))ProfessionTable(report.professions,a);
    if(Section(6,"Race and Gender Distribution",expanded,a)){
        ImGui::TextUnformatted("Race");Bars("##race",report.races,int64_t(t.count),false,a);
        ImGui::TextUnformatted("Gender");Bars("##gender",report.genders,int64_t(t.count),false,a);
    }
    if(Section(7,"Crafting Disciplines",expanded,a)&&CompactTable("##crafts_v2",4,46,ImGuiTableFlags_Sortable)){
        Fixed("Discipline",11,ImGuiTableColumnFlags_DefaultSort,1);ImGui::TableSetupColumn("Character",ImGuiTableColumnFlags_WidthStretch,1,2);
        Fixed("Level",6,ImGuiTableColumnFlags_PreferSortDescending,3);Fixed("Active",6,0,4);ImGui::TableHeadersRow();
        struct CraftRow {const Row* row;const Craft* craft;};std::vector<CraftRow> list;
        for(const auto& r:rows)if(r.craftStamp>0)for(const auto& craft:r.crafts)list.push_back({&r,&craft});
        const auto [col,asc]=Sort(1,true);
        std::stable_sort(list.begin(),list.end(),[&](const auto& x,const auto& y){
            if(col==3){const auto a=x.craft->level,b=y.craft->level;if((a>=0)!=(b>=0))return a>=0;if(a!=b)return asc?a<b:a>b;}
            if(col==4){const auto a=x.craft->active,b=y.craft->active;if(bool(a)!=bool(b))return bool(a);if(a&&*a!=*b)return asc?*a<*b:*a>*b;}
            if(col==2&&x.row->name!=y.row->name)return asc?x.row->name<y.row->name:x.row->name>y.row->name;
            if(x.craft->name!=y.craft->name)return asc?x.craft->name<y.craft->name:x.craft->name>y.craft->name;
            return IdentityLess(*x.row,*y.row);
        });
        for(const auto& cr:list){ImGui::PushID(cr.craft->name.c_str());ImGui::TableNextRow();Cell(0,cr.craft->name);ImGui::TableSetColumnIndex(1);CharacterName(*cr.row,all,a);Cell(2,Count(cr.craft->level),true);Cell(3,cr.craft->active?(*cr.craft->active?"Yes":"No"):"Unknown");ImGui::PopID();}
        ImGui::EndTable();
    }
}
}
