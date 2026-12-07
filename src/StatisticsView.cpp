#include "StatisticsView.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "UIContentMeasurementImGui.h"
#include "RefreshStatusCore.h"
#include "CompletionTheme.h"
#include <cstdio>
#include <cmath>
namespace AlterEgo::StatisticsView {
using namespace Statistics;
static std::string GroupDigits(std::string s){
    const auto dot=s.find('.');size_t end=dot==std::string::npos?s.size():dot;
    while(end>3){end-=3;s.insert(end,",");}return s;
}
static std::string Hours(int64_t n){if(n<0)return "Unknown";char b[64];std::snprintf(b,sizeof(b),"%.1f",double(n)/3600.0);return GroupDigits(b)+" h";}
static std::string Decimal(double n){char b[64];std::snprintf(b,sizeof(b),"%.2f",n);return b;}
static std::string AgeText(const Row& r){return !r.Core()||r.birthday.days<0?"Unknown":r.birthday.years?std::to_string(r.birthday.years)+"y "+std::to_string(r.birthday.remainder)+"d":std::to_string(r.birthday.days)+"d";}
static std::string Days(int n){return n<0?"Unknown":n==0?"Today":std::to_string(n)+"d";}
static std::string Count(int64_t n){return n<0?"Unknown":GroupDigits(std::to_string(n));}
static std::string RateText(std::optional<double> n){return n?Decimal(*n):"Unknown";}
static std::string Login(const Row& r){return r.login>0?RefreshStatus::Age(r.login,std::time(nullptr)):"Unknown";}
static std::string CharacterLabel(const Row& r,bool all){return r.name+(all&&!r.label.empty()?" ("+r.label+")":"");}
static void CharacterName(const Row& r,const std::string& label,const Actions& a){
    ImGui::PushID(r.account.c_str());ImGui::PushID(r.name.c_str());
    if(r.id>0&&r.Core()){
        ImGui::PushStyleColor(ImGuiCol_Text,a.color(r.profession));
        if(ImGui::Selectable(label.c_str(),false))a.open(r);
        ImGui::PopStyleColor();
    }else ImGui::TextUnformatted(label.c_str());
    if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",label.c_str());
    UI::EntityContext("##stat_character",[&]{a.characterActions(r);});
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
    UI::ExpansionItemContext("##statistics_group_expansion",false,true,[&](bool value){
        const int mask=(1<<bit)|(bit==2?Statistics::AccountSections:0);
        const int next=value?(expanded|mask):(expanded&~mask);
        if(next!=expanded){expanded=next;a.save();}
    });
    CompletionTheme::EndHeadingTarget(target);
    if(toggle){expanded^=1<<bit;a.save();open=!open;}
    ImGui::PopID();
    return open;
}
static constexpr ImGuiTableFlags TableFlags=ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_Resizable|ImGuiTableFlags_SizingStretchProp;
static float Em(float n){return n*ImGui::GetFontSize();}
static void Fixed(const char* label,float em,ImGuiTableColumnFlags flags=0,ImGuiID id=0){ImGui::TableSetupColumn(label,flags|ImGuiTableColumnFlags_WidthFixed,Em(em),id);}
// The native table consumes one padding pair per column. Header width includes
// its sort indicator. Measure the same strings used by the visible cells.
static float TextWidth(const std::string& text){return ImGui::CalcTextSize(text.c_str()).x;}
struct MeasuredColumn {
    const char* label;
    ImGuiID id;
    ImGuiTableColumnFlags flags=0;
    float width=0;
    void Include(const std::string& text,float extra=0){width=std::max(width,TextWidth(text)+extra);}
};
template<size_t N,class Build>
static const std::array<float,N>& MeasureColumns(UI::MeasurementCache<std::array<float,N>>& cache,
    const std::array<MeasuredColumn,N>& columns,Build build){
    return cache.Get(UI::CurrentMeasurementKey(),[&]{
        auto measured=columns;build(measured);
        std::array<float,N> widths{};
        for(size_t i=0;i<N;++i){
            auto& c=measured[i];
            c.Include(c.label,ImGui::GetFontSize()+ImGui::GetStyle().ItemInnerSpacing.x);
            widths[i]=std::ceil(c.width);
        }
        return widths;
    });
}
template<size_t N>
static bool MeasuredTable(const char* id,const std::array<MeasuredColumn,N>& columns,
    const std::array<float,N>& widths,size_t rows,bool sortable=true){
    const auto& style=ImGui::GetStyle();
    float total=0;
    for(float width:widths)total+=std::ceil(width)+2*style.CellPadding.x;
    const float width=std::ceil(total)+2.f;
    const float available=std::max(1.f,ImGui::GetContentRegionAvail().x);
    // Intrinsic widths are cached; available width, scrolling and row height
    // still react immediately to window and section layout changes.
    const auto flags=(TableFlags&~ImGuiTableFlags_Resizable)|ImGuiTableFlags_NoSavedSettings|
        (sortable?ImGuiTableFlags_Sortable:0);
    const bool scroll=available<width;
    const float height=scroll?TableScrollHeight(sortable?rows:(rows?rows-1:0),ImGui::GetTextLineHeight(),style.CellPadding.y,style.ScrollbarSize)+2.f:0.f;
    if(!ImGui::BeginTable(id,static_cast<int>(N),flags|(scroll?ImGuiTableFlags_ScrollX:0),
        ImVec2(std::min(width,available),height),scroll?width:0.f))return false;
    for(size_t i=0;i<N;++i){
        const auto& c=columns[i];
        ImGui::TableSetupColumn(c.label,c.flags|ImGuiTableColumnFlags_WidthFixed,std::ceil(widths[i]),c.id);
    }
    return true;
}
static bool CompactTable(const char* id,int cols,float em,ImGuiTableFlags extra=0){
    return ImGui::BeginTable(id,cols,TableFlags|extra,ImVec2(std::min(ImGui::GetContentRegionAvail().x,Em(em)),0));
}
static void Pair(const char* label,const std::string& value){ImGui::TableNextRow();Cell(0,label);Cell(1,value,true);}
static std::vector<BarDisplay> PrepareBars(std::vector<Group> groups,int64_t total,bool hours){
    std::vector<BarDisplay> out;
    if(total<=0)return out;
    const auto value=[&](const Group& g){return hours?g.totals.seconds:int64_t(g.totals.count);};
    std::stable_sort(groups.begin(),groups.end(),[&](const auto& x,const auto& y){return value(x)!=value(y)?value(x)>value(y):x.name<y.name;});
    for(const auto& g:groups){
        if(hours&&!g.totals.playCount)continue;
        const auto n=value(g);
        out.push_back({g.name,(hours?Hours(n):Count(n))+" / "+Decimal(double(n)*100.0/total)+"%",float(double(n)/total)});
    }
    return out;
}
static void Bars(const char* id,const std::vector<BarDisplay>& groups,int64_t total,bool hours,const Actions& a){
    if(total<=0){ImGui::TextDisabled("No positive reported values.");return;}
    const float available=ImGui::GetContentRegionAvail().x;
    if(!ImGui::BeginTable(id,3,ImGuiTableFlags_SizingStretchProp,ImVec2(std::min(available,Em(58)),0)))return;
    Fixed("Name",std::min(11.f,available/ImGui::GetFontSize()*.32f));
    ImGui::TableSetupColumn("Share",ImGuiTableColumnFlags_WidthStretch);
    Fixed("Value",hours?12.f:9.f);
    for(const auto& g:groups){
        const auto color=hours?a.color(g.name):ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram);
        ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);
        if(hours&&g.name!="Unknown"){a.professionIcon(g.name);ImGui::TextColored(color,"%s",g.name.c_str());}
        else ImGui::TextUnformatted(g.name.c_str());
        ImGui::TableSetColumnIndex(1);ImGui::PushStyleColor(ImGuiCol_PlotHistogram,color);
        ImGui::ProgressBar(g.share,ImVec2(-1,ImGui::GetTextLineHeight()*.65f),"");
        ImGui::PopStyleColor();
        Cell(2,g.value,true);
    }
    ImGui::EndTable();
}
static std::pair<int,bool> Sort(int fallback,bool asc){
    if(auto* specs=ImGui::TableGetSortSpecs();specs&&specs->SpecsCount>0){const auto& s=specs->Specs[0];specs->SpecsDirty=false;return {int(s.ColumnUserID),s.SortDirection==ImGuiSortDirection_Ascending};}
    return {fallback,asc};
}
static const std::vector<const Row*>& Sorted(SortOrder& order,const std::vector<Row>& rows,int column,bool ascending){
    if(order.column!=column||order.ascending!=ascending){order.column=column;order.ascending=ascending;order.rows=Ordered(rows,column,ascending);}
    return order.rows;
}
static void CharacterTable(Prepared& data,const Actions& a){
    const auto& rows=data.rows;
    const std::array<MeasuredColumn,9> columns={{{"Character",Name+1},{"Profession",Profession+1},{"Level",Level+1},{"Age",Age+1},
        {"Birthday in",Birthday+1},{"Hours",Playtime+1,ImGuiTableColumnFlags_DefaultSort|ImGuiTableColumnFlags_PreferSortDescending},
        {"Deaths",Deaths+1,ImGuiTableColumnFlags_PreferSortDescending},{"Deaths/hr",DeathRate+1,ImGuiTableColumnFlags_PreferSortDescending},
        {"Last login",LastLogin+1,ImGuiTableColumnFlags_PreferSortDescending}}};
    const auto& widths=MeasureColumns(data.characterWidths,columns,[&](auto& measured){
        // Reserve the known profession vocabulary, plus actual reported names.
        measured[1].Include("Necromancer");measured[2].Include("80");
        for(const auto& cells:data.characterCells)for(size_t i=0;i<cells.size();++i)measured[i].Include(cells[i]);
    });
    if(!MeasuredTable("##character_statistics_measured",columns,widths,rows.size()))return;
    ImGui::TableHeadersRow();const auto [col,asc]=Sort(Playtime+1,false);
    for(const auto* r:Sorted(data.characterOrder,rows,col-1,asc)){
        const auto& cells=data.characterCells[size_t(r-rows.data())];
        ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);CharacterName(*r,cells[0],a);
        Cell(1,cells[1]);for(int i=2;i<=4;++i)Cell(i,cells[i],true);
        if(r->Core()&&r->birthday.until>=0&&ImGui::IsItemHovered()){
            const auto born=CharacterCalendar::Parse(r->created);
            const auto next=CharacterCalendar::Anniversary(born,born.year+r->birthday.turning);
            ImGui::SetTooltip("Turning %d on %04d-%02d-%02d (local calendar)",r->birthday.turning,next.year,next.month,next.day);
        }
        for(int i=5;i<=8;++i)Cell(i,cells[i],true);
    }ImGui::EndTable();
}
static void CapacityTable(Prepared& data,const Actions& a){
    const auto& rows=data.rows;
    const std::array<MeasuredColumn,7> columns={{{"Character",Name+1},{"Bag slots",BagSlots+1},{"Equipped",EquippedBags+1},
        {"Inventory",InventorySlots+1},{"Free",FreeSlots+1,ImGuiTableColumnFlags_PreferSortDescending},{"Build tabs",BuildTabs+1},{"Equip. tabs",EquipmentTabs+1}}};
    const auto& widths=MeasureColumns(data.capacityWidths,columns,[&](auto& measured){
        measured[0].Include("Known total");
        for(const auto& cells:data.capacityCells)for(size_t i=0;i<cells.size();++i)measured[i].Include(cells[i]);
        for(int i=0;i<6;++i)measured[i+1].Include(data.capacityTotals[i]);
    });
    if(!MeasuredTable("##character_capacity_measured",columns,widths,rows.size()+1))return;
    ImGui::TableHeadersRow();const auto [col,asc]=Sort(Name+1,true);
    for(const auto* r:Sorted(data.capacityOrder,rows,col-1,asc)){
        const auto& cells=data.capacityCells[size_t(r-rows.data())];
        ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);CharacterName(*r,cells[0],a);
        for(int i=1;i<=6;++i)Cell(i,cells[i],true);
    }
    ImGui::TableNextRow();Cell(0,"Known total");
    for(int i=0;i<6;++i){
        Cell(i+1,data.capacityTotals[i],true);
        if(ImGui::IsItemHovered())ImGui::SetTooltip("%zu of %zu characters reported",data.capacityKnown[i],rows.size());
    }
    ImGui::EndTable();
    ImGui::TextDisabled("Reported bag slots include unequipped entries. Free means explicitly empty.");
}
static void ProfessionTable(Prepared& data,const Actions& a){
    auto& groups=data.professions;
    const std::array<MeasuredColumn,5> columns={{{"Profession",1},{"Characters",2},
        {"Hours",3,ImGuiTableColumnFlags_DefaultSort|ImGuiTableColumnFlags_PreferSortDescending},
        {"Deaths",4,ImGuiTableColumnFlags_PreferSortDescending},{"Deaths/hr",5,ImGuiTableColumnFlags_PreferSortDescending}}};
    const auto& widths=MeasureColumns(data.professionWidths,columns,[&](auto& measured){
        const float icon=ImGui::GetTextLineHeight()+ImGui::GetStyle().ItemSpacing.x;
        measured[0].Include("Necromancer",icon);
        for(const auto& g:groups){
            measured[0].Include(g.group.name,icon);for(size_t i=0;i<g.cells.size();++i)measured[i+1].Include(g.cells[i]);
        }
    });
    if(!MeasuredTable("##profession_statistics_measured",columns,widths,groups.size()))return;
    ImGui::TableHeadersRow();const auto [col,asc]=Sort(3,false);
    auto metric=[&](const Group& g)->std::optional<double>{const auto& t=g.totals;if(col==2)return double(t.count);if(col==3&&t.playCount)return double(t.seconds);if(col==4&&t.deathCount)return double(t.deaths);if(col==5)return t.Rate();return std::nullopt;};
    if(data.professionColumn!=col||data.professionAscending!=asc){
        data.professionColumn=col;data.professionAscending=asc;
        std::stable_sort(groups.begin(),groups.end(),[&](const auto& a,const auto& b){
            const auto& x=a.group;const auto& y=b.group;
            if(col==1)return asc?x.name<y.name:x.name>y.name;
            const auto xv=metric(x),yv=metric(y);if(bool(xv)!=bool(yv))return bool(xv);
            if(xv&&*xv!=*yv)return asc?*xv<*yv:*xv>*yv;return x.name<y.name;
        });
    }
    for(const auto& g:groups){
        const auto& name=g.group.name;
        ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);a.professionIcon(name);ImGui::TextColored(a.color(name),"%s",name.c_str());
        for(size_t i=0;i<g.cells.size();++i)Cell(int(i+1),g.cells[i],true);
    }ImGui::EndTable();
}
static void FactTooltip(int64_t stamp,const std::string& extra={}){
    if(stamp>0&&ImGui::IsItemHovered()){
        const auto age=RefreshStatus::Age(stamp,std::time(nullptr));
        ImGui::SetTooltip("Retrieved %s%s%s",age.c_str(),extra.empty()?"":"\n",extra.c_str());
    }
}
static AccountDisplay PrepareAccount(const AccountRow& account,const std::vector<Row>& rows){
        AccountDisplay out;out.id=account.id;out.label=account.label;
        auto& profile=out.profile;auto& progression=out.progression;auto& storage=out.storage;auto& collections=out.collections;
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
        profile.push_back({"Roster playtime",roster?Hours(*roster):"Unknown","Requires a complete verified roster.",0});
        const auto lifetime=account.facts.find("age");
        const bool inconsistent=lifetime!=account.facts.end()&&lifetime->second.number&&roster&&*lifetime->second.number<*roster;
        profile.push_back({"Unattributed playtime",outside?Hours(*outside):"Unknown",inconsistent?
            "Reported lifetime playtime is lower than roster playtime. Retrieval times may differ; a negative estimate is not shown.":
            "Estimate: lifetime minus current roster; different retrieval times or deleted characters can contribute.",0});
        fact(storage,"Build storage slots","build_storage_slots");fact(progression,"Fractal level","fractal_level");
        fact(progression,"WvW rank","wvw_rank");fact(progression,"Daily AP","daily_ap");fact(progression,"Monthly AP","monthly_ap");
        const auto slots=[&](const char* label,int64_t count,int64_t stamp){
            storage.push_back({label,Count(count),{},stamp});
        };
        slots("Bank tabs",account.bankTabs,account.bankStamp);
        slots("Bank slots",account.bank,account.bankStamp);slots("Free bank slots",account.bankFree,account.bankStamp);
        slots("Shared inventory slots",account.shared,account.sharedStamp);slots("Free shared slots",account.sharedFree,account.sharedStamp);
        slots("Legendary armory types",account.armoryTypes,account.armoryStamp);slots("Legendary armory copies",account.armoryCopies,account.armoryStamp);
        fact(progression,"Mastery levels","mastery_levels",false,false,true);
        fact(progression,"Mastery points earned","mastery_earned",false,false,true);
        fact(progression,"Mastery points spent","mastery_spent",false,false,true);
        fact(progression,"Luck","progression/luck",false,false,true);
        fact(collections,"Mount types","mount_types",false,false,true);fact(collections,"Mount skins","mount_skins",false,false,true);
        fact(collections,"Gliders","gliders",false,false,true);fact(collections,"Miniatures","minis",false,false,true);
        fact(collections,"Dyes","dyes",false,false,true);fact(collections,"Outfits","outfits",false,false,true);
        fact(collections,"Recipes","account_recipes",false,false,true);fact(collections,"Wardrobe skins","skin_ownership",false,false,true);
        return out;
}
static void AccountTable(const std::vector<AccountDisplay>& accounts,int& expanded,const Actions& a){
    const int frameExpanded=expanded;
    if(accounts.empty()){ImGui::TextDisabled("No linked accounts in this scope.");return;}
    for(const auto& account:accounts){
        ImGui::PushID(account.id.c_str());
        if(accounts.size()>1)ImGui::TextUnformatted(account.label.c_str());
        const auto& profile=account.profile;const auto& progression=account.progression;
        const auto& storage=account.storage;const auto& collections=account.collections;
        const auto& widths=account.widths.Get(UI::CurrentMeasurementKey(),[&]{
            std::array<float,2> measured{};
            for(const auto* list:{&profile,&progression,&storage,&collections})for(const auto& metric:*list){
                measured[0]=std::max(measured[0],TextWidth(metric.label));
                measured[1]=std::max(measured[1],TextWidth(metric.value));
            }
            return measured;
        });
        float panelMinimum=0;
        for(float width:widths)panelMinimum+=width+2*ImGui::GetStyle().CellPadding.x;
        const float panelWidth=std::ceil(panelMinimum)+2.f;
        const auto draw=[&](int bit,const char* id,const char* heading,const std::vector<Metric>& metrics){
            bool open=(frameExpanded&(1<<bit))!=0;
            if(UI::DisclosureHeading(id,open,heading)){expanded^=1<<bit;open=!open;a.save();}
            ImGui::PushID(id);
            UI::ExpansionItemContext("##statistics_subsection_expansion",false,true,[&](bool value){
                const int next=value?(expanded|(1<<bit)):(expanded&~(1<<bit));
                if(next!=expanded){expanded=next;a.save();}
            });
            ImGui::PopID();
            if(!open)return;
            if(metrics.empty()){ImGui::TextDisabled("No verified collection totals.");return;}
            // Identical metric/value geometry across subsections; never force
            // a half-width pair when the actual labels and values do not fit.
            const std::array<MeasuredColumn,2> columns={{{"",0},{"",0}}};
            if(MeasuredTable(id,columns,widths,metrics.size(),false)){
                for(const auto& metric:metrics){
                    Pair(metric.label.c_str(),metric.value);
                    if(metric.stamp>0)FactTooltip(metric.stamp,metric.detail);
                    else if(!metric.detail.empty()&&ImGui::IsItemHovered())ImGui::SetTooltip("%s",metric.detail.c_str());
                }
                ImGui::EndTable();
            }
        };
        const bool side=ImGui::GetContentRegionAvail().x>=2*panelWidth+2*ImGui::GetStyle().CellPadding.x*2+ImGui::GetStyle().ItemSpacing.x;
        if(side&&ImGui::BeginTable("##account_sections",2,ImGuiTableFlags_SizingStretchSame)){
            ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);draw(8,"##account_profile","Profile",profile);
            ImGui::TableSetColumnIndex(1);draw(9,"##account_progression","Progression",progression);
            ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);draw(10,"##account_storage","Storage & Armory",storage);
            ImGui::TableSetColumnIndex(1);draw(11,"##account_collections","Collections",collections);
            ImGui::EndTable();
        }else{
            draw(8,"##account_profile","Profile",profile);draw(9,"##account_progression","Progression",progression);
            draw(10,"##account_storage","Storage & Armory",storage);draw(11,"##account_collections","Collections",collections);
        }
        ImGui::PopID();
    }
}
Prepared Prepare(Statistics::Projection input){
    Prepared out;
    out.rows=std::move(input.rows);out.unknownAccounts=input.unknownAccounts;out.all=input.all;
    out.report=Summarize(out.rows);const auto& t=out.report.totals;
    for(const auto& account:input.accounts)out.accounts.push_back(PrepareAccount(account,out.rows));
    out.playtimeBars=PrepareBars(out.report.professions,t.seconds,true);
    out.raceBars=PrepareBars(out.report.races,int64_t(t.count),false);
    out.genderBars=PrepareBars(out.report.genders,int64_t(t.count),false);
    for(const auto& g:out.report.professions){
        const auto& a=g.totals;
        out.professions.push_back({g,{Count(a.count),Hours(a.playCount?a.seconds:-1),Count(a.deathCount?a.deaths:-1),RateText(a.Rate())}});
    }
    for(size_t r=0;r<out.rows.size();++r)if(out.rows[r].craftStamp>0)
        for(size_t c=0;c<out.rows[r].crafts.size();++c){
            const auto& craft=out.rows[r].crafts[c];
            out.crafts.push_back({r,c,{Count(craft.level),craft.active?(*craft.active?"Yes":"No"):"Unknown"}});
        }
    std::array<int64_t,6> totals{};
    out.characterCells.reserve(out.rows.size());out.capacityCells.reserve(out.rows.size());
    for(const auto& r:out.rows){
        const auto label=CharacterLabel(r,out.all);
        out.characterCells.push_back({label,r.Core()&&!r.profession.empty()?r.profession:"Unknown",Count(r.Core()?r.level:-1),AgeText(r),
            Days(r.Core()?r.birthday.until:-1),Hours(r.Core()?r.seconds:-1),Count(r.Core()?r.deaths:-1),RateText(Rate(r)),Login(r)});
        std::array<std::string,7> cells;cells[0]=label;
        for(int i=0;i<6;++i){const auto n=Value(r,BagSlots+i);cells[i+1]=Count(n?int64_t(*n):-1);
            if(n){totals[i]+=int64_t(*n);++out.capacityKnown[i];}}
        out.capacityCells.push_back(std::move(cells));
    }
    for(int i=0;i<6;++i)out.capacityTotals[i]=Count(out.capacityKnown[i]?totals[i]:-1);
    out.overview={{"Characters",Count(t.count)},{"Level 80",t.known?Count(t.level80)+" / "+Count(t.count):"Unknown"},
        {"Playtime",Hours(t.playCount?t.seconds:-1)},{"Deaths",Count(t.deathCount?t.deaths:-1)},
        {"Average age",t.ageCount?std::to_string(static_cast<int64_t>(double(t.ageDays)/t.ageCount/365.2425))+"y "+std::to_string(static_cast<int64_t>(std::fmod(double(t.ageDays)/t.ageCount,365.2425)))+"d":"Unknown"},
        {"Deaths/hr",RateText(t.Rate())}};
    return out;
}
void Render(Prepared& data,int& expanded,const Actions& a){
    const auto& rows=data.rows;const auto& report=data.report;const auto& t=report.totals;
    const auto unknownAccounts=data.unknownAccounts;
    const auto setAllSections=[&](bool open){
        const int next=open?Statistics::AllSections:Statistics::SectionMarker;
        if(next!=expanded){expanded=next;a.save();}
    };
    ImGui::TextDisabled("Roster: %zu/%zu verified | Crafting: %zu/%zu",t.known,t.count,report.craftKnown,t.count);
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Current roster only; deleted characters excluded. Login is locally observed. Unknown values excluded from totals.");
    UI::ExpansionItemContext("##statistics_count_expansion",true,true,setAllSections);
    if(unknownAccounts)ImGui::TextWrapped("%zu account(s) have an unavailable or unverified roster.",unknownAccounts);
    if(rows.empty())ImGui::TextDisabled("No verified roster entries are available in this scope.");
    if(Section(0,"Overview",expanded,a)&&CompactTable("##overview_v2",2,30)){
        ImGui::TableSetupColumn("Metric",ImGuiTableColumnFlags_WidthStretch);Fixed("Value",10);
        for(const auto& metric:data.overview)Pair(metric.label.c_str(),metric.value);ImGui::EndTable();
    }
    if(Section(4,"Character Statistics",expanded,a))CharacterTable(data,a);
    if(Section(1,"Character Capacity",expanded,a))CapacityTable(data,a);
    if(Section(2,"Account Statistics",expanded,a))AccountTable(data.accounts,expanded,a);
    if(Section(3,"Playtime by Profession",expanded,a))Bars("##playtime",data.playtimeBars,t.seconds,true,a);
    if(Section(5,"Profession Statistics",expanded,a))ProfessionTable(data,a);
    if(Section(6,"Race and Gender Distribution",expanded,a)){
        ImGui::TextUnformatted("Race");Bars("##race",data.raceBars,int64_t(t.count),false,a);
        ImGui::TextUnformatted("Gender");Bars("##gender",data.genderBars,int64_t(t.count),false,a);
    }
    if(Section(7,"Crafting Disciplines",expanded,a)){
        auto& list=data.crafts;
        const std::array<MeasuredColumn,4> columns={{{"Discipline",1,ImGuiTableColumnFlags_DefaultSort},{"Character",2},
            {"Level",3,ImGuiTableColumnFlags_PreferSortDescending},{"Active",4}}};
        const auto& widths=MeasureColumns(data.craftWidths,columns,[&](auto& measured){
            for(const auto& cr:list){
                measured[0].Include(rows[cr.row].crafts[cr.craft].name);measured[1].Include(data.characterCells[cr.row][0]);
                measured[2].Include(cr.cells[0]);measured[3].Include(cr.cells[1]);
            }
        });
        if(!MeasuredTable("##crafts_measured",columns,widths,list.size()))return;
        ImGui::TableHeadersRow();
        const auto [col,asc]=Sort(1,true);
        if(data.craftColumn!=col||data.craftAscending!=asc){
            data.craftColumn=col;data.craftAscending=asc;
            std::stable_sort(list.begin(),list.end(),[&](const auto& x,const auto& y){
                const auto& xr=rows[x.row];const auto& yr=rows[y.row];
                const auto& xc=xr.crafts[x.craft];const auto& yc=yr.crafts[y.craft];
                if(col==3){const auto a=xc.level,b=yc.level;if((a>=0)!=(b>=0))return a>=0;if(a!=b)return asc?a<b:a>b;}
                if(col==4){const auto a=xc.active,b=yc.active;if(bool(a)!=bool(b))return bool(a);if(a&&*a!=*b)return asc?*a<*b:*a>*b;}
                if(col==2&&xr.name!=yr.name)return asc?xr.name<yr.name:xr.name>yr.name;
                if(xc.name!=yc.name)return asc?xc.name<yc.name:xc.name>yc.name;
                return IdentityLess(xr,yr);
            });
        }
        for(const auto& cr:list){
            const auto& row=rows[cr.row];const auto& craft=row.crafts[cr.craft];
            ImGui::PushID(craft.name.c_str());ImGui::TableNextRow();Cell(0,craft.name);ImGui::TableSetColumnIndex(1);
            CharacterName(row,data.characterCells[cr.row][0],a);Cell(2,cr.cells[0],true);Cell(3,cr.cells[1],true);ImGui::PopID();
        }
        ImGui::EndTable();
    }
    UI::ExpansionWindowContext("##statistics_all_expansion",true,setAllSections);
}
}
