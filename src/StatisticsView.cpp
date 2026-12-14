#include "StatisticsView.h"
#include "UIControls.h"
#include "UIContentMeasurementImGui.h"
#include "RefreshStatusCore.h"
#include <cstdio>
#include <cmath>
#include <ctime>
#ifdef AE_STATISTICS_QUALIFICATION
#include <chrono>
#include "StatisticsDashboardImGui.h"
#endif
namespace AlterEgo::StatisticsView {
using namespace Statistics;
namespace Dashboard=StatisticsDashboard;
#ifdef AE_STATISTICS_QUALIFICATION
static thread_local QualificationProfile* qualifiedProfile=nullptr;
struct ProfileScope {
    QualificationProfile* prior=qualifiedProfile;
    explicit ProfileScope(QualificationProfile& p){qualifiedProfile=&p;}
    ~ProfileScope(){qualifiedProfile=prior;}
};
struct BodyProbe {
    QualificationProfile& profile;
    std::chrono::steady_clock::time_point start=std::chrono::steady_clock::now();
    BodyProbe(QualificationProfile& p,uint32_t id):profile(p){++profile.bodyCalls;profile.activeCard=id;profile.bodyIds[id]=ImGui::GetCurrentWindowRead()->ID;}
    ~BodyProbe(){profile.bodyUs+=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();profile.activeCard=2;}
};
#endif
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
        const auto origin=ImGui::GetCursorScreenPos();
        const bool decorated=bool(a.drawCharacter);
        ImGui::PushStyleColor(ImGuiCol_Text,a.color(r.profession));
        if(ImGui::Selectable(decorated?"##stat_identity":label.c_str(),false))a.open(r);
        if(decorated&&ImGui::IsItemVisible()){
            const auto min=ImGui::GetItemRectMin(),max=ImGui::GetItemRectMax();
            // Keep the native item as the sole hit target. Decoration is
            // bounded to the logical column, including when reordered.
            a.drawCharacter(ImGui::GetWindowDrawList(),ImVec2(origin.x,min.y),max,r.profession,label);
        }
#ifdef AE_STATISTICS_QUALIFICATION
        if(qualifiedProfile&&qualifiedProfile->activeCard==4&&!qualifiedProfile->characterId&&ImGui::IsItemVisible()){
            auto rect=ImRect(ImGui::GetItemRectMin(),ImGui::GetItemRectMax());rect.ClipWith(ImGui::GetCurrentWindowRead()->ClipRect);
            if(rect.GetWidth()>1.f&&rect.GetHeight()>1.f){qualifiedProfile->characterRow=rect;qualifiedProfile->characterId=r.id;}
        }
#endif
        ImGui::PopStyleColor();
    }else ImGui::TextUnformatted(label.c_str());
    if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",label.c_str());
    UI::EntityContext("##stat_character",[&]{a.characterActions(r);});
    ImGui::PopID();ImGui::PopID();
}
static void SyncCharacterPresentation(Prepared& data,const Actions& a){
    if(data.characterReserve==a.characterReserve)return;
    data.characterReserve=a.characterReserve;
    data.characterWidths.Reset();data.capacityWidths.Reset();data.craftWidths.Reset();data.dashboardWidths.Reset();
}
static void Cell(int col,const std::string& s,bool right=false){
    ImGui::TableSetColumnIndex(col);
    if(right){const float dx=ImGui::GetContentRegionAvail().x-ImGui::CalcTextSize(s.c_str()).x;if(dx>0)ImGui::SetCursorPosX(ImGui::GetCursorPosX()+dx);}
    ImGui::TextUnformatted(s.c_str());
}
static constexpr ImGuiTableFlags TableFlags=ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_Resizable|ImGuiTableFlags_SizingStretchProp;
static float Em(float n){return n*ImGui::GetFontSize();}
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
static float MeasuredWidth(const std::array<float,N>& widths){
    float total=0;for(float width:widths)total+=std::ceil(width)+2*ImGui::GetStyle().CellPadding.x;
    return std::ceil(total)+2.f;
}
// Native ImGui owns header drag, click sorting, context-menu reset and
// logical cell indices. Restore only on a new table visit or preference
// change; record the final order after the mouse is released, not per drag step.
struct TableColumnEdit {
    const Dashboard::Preferences& frame;
    Dashboard::Preferences& next;
    std::array<TableColumnSession,4>& sessions;
    template<size_t N> void Apply(size_t slot,const std::array<MeasuredColumn,N>& columns){
        auto* table=GImGui->CurrentTable;
        auto& session=sessions[slot];
        const auto& wanted=frame.tableColumns[slot];
        const auto now=ImGui::GetFrameCount();
        const bool restore=session.nativeId!=table->ID||session.frame+1!=now||
            session.applied!=wanted||table->IsInitializing;
        if(restore){
            for(size_t order=0;order<N;++order){
                const auto it=std::find_if(columns.begin(),columns.end(),[&](const auto& c){return c.id==wanted[order];});
                if(it==columns.end())return;
                const int index=int(it-columns.begin());
                table->Columns[index].DisplayOrder=static_cast<ImGuiTableColumnIdx>(order);
                table->DisplayOrderToIndex[int(order)]=static_cast<ImGuiTableColumnIdx>(index);
            }
            session.applied=wanted;
        }else if(!ImGui::IsMouseDown(0)){
            Dashboard::TableColumnOrder actual{};
            for(size_t order=0;order<N;++order)actual[order]=columns[table->DisplayOrderToIndex[int(order)]].id;
            if(actual!=wanted){
                next.tableColumns[slot]=actual;
                next.tableColumnsOpaque=false;
                session.applied=actual;
            }
        }
        session.nativeId=table->ID;session.frame=now;
    }
};
template<size_t N>
static bool MeasuredTable(const char* id,const std::array<MeasuredColumn,N>& columns,
    const std::array<float,N>& widths,size_t rows,bool sortable=true,TableColumnEdit* edit=nullptr,size_t slot=0){
    const auto& style=ImGui::GetStyle();
    const float width=MeasuredWidth(widths);
    const float available=std::max(1.f,ImGui::GetContentRegionAvail().x);
    // Intrinsic widths are cached; available width, scrolling and row height
    // still react immediately to window and section layout changes.
    const auto flags=(TableFlags&~ImGuiTableFlags_Resizable)|ImGuiTableFlags_NoSavedSettings|
        (sortable?ImGuiTableFlags_Sortable:0)|(edit?ImGuiTableFlags_Reorderable:0);
    const bool scroll=available<width;
    const float height=scroll?TableScrollHeight(sortable?rows:(rows?rows-1:0),ImGui::GetTextLineHeight(),style.CellPadding.y,style.ScrollbarSize)+2.f:0.f;
    if(!ImGui::BeginTable(id,static_cast<int>(N),flags|(scroll?ImGuiTableFlags_ScrollX:0),
        ImVec2(available,height),scroll?width:0.f))return false;
    for(size_t i=0;i<N;++i){
        const auto& c=columns[i];
        // Spare width belongs to the identity/label column. Numeric
        // columns retain their measured width and right alignment.
        const bool stretch=!scroll&&i==0;
        ImGui::TableSetupColumn(c.label,c.flags|(stretch?ImGuiTableColumnFlags_WidthStretch:ImGuiTableColumnFlags_WidthFixed),
            stretch?1.f:std::ceil(widths[i]),c.id);
    }
    if(edit)edit->Apply(slot,columns);
    return true;
}
static void Pair(const char* label,const std::string& value){
    ImGui::TableNextRow();
    ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    Cell(0,label);ImGui::PopStyleColor();
    Cell(1,value,true);
}
static std::vector<BarDisplay> PrepareBars(std::vector<Group> groups,int64_t total,bool hours){
    std::vector<BarDisplay> out;
    const auto value=[&](const Group& g){return hours?g.totals.seconds:int64_t(g.totals.count);};
    std::stable_sort(groups.begin(),groups.end(),[&](const auto& x,const auto& y){return value(x)!=value(y)?value(x)>value(y):x.name<y.name;});
    for(const auto& g:groups){
        if(hours&&!g.totals.playCount)continue;
        const auto n=value(g);
        const auto share=Share(double(n),double(total));
        out.push_back({g.name,(hours?Hours(n):Count(n))+" / "+(share?Decimal(*share*100.0)+"%":"N/A"),float(share.value_or(0.0))});
    }
    return out;
}
static const std::array<float,3>& BarWidths(Prepared& data,size_t index,const std::vector<BarDisplay>& groups,bool hours){
    return data.barWidths[index].Get(UI::CurrentMeasurementKey(),[&]{
        std::array<float,3> widths{0.f,Em(4),0.f};
        const float icon=hours?ImGui::GetTextLineHeight()+ImGui::GetStyle().ItemSpacing.x:0.f;
        for(const auto& g:groups){
            widths[0]=std::max(widths[0],TextWidth(g.name)+icon);
            widths[2]=std::max(widths[2],TextWidth(g.value));
        }
        return widths;
    });
}
static void Bars(const char* id,const std::vector<BarDisplay>& groups,int64_t total,bool hours,
    const std::array<float,3>& widths,const Actions& a){
    if(groups.empty()){ImGui::TextWrapped("No reported values.");return;}
    const float available=std::max(1.f,ImGui::GetContentRegionAvail().x);
    const auto& style=ImGui::GetStyle();const float minimum=MeasuredWidth(widths);
    const bool scroll=available<minimum;
    const float height=scroll?TableScrollHeight(groups.empty()?0:groups.size()-1,
        ImGui::GetTextLineHeight(),style.CellPadding.y,style.ScrollbarSize)+2.f:0.f;
    if(!ImGui::BeginTable(id,3,ImGuiTableFlags_SizingStretchProp|(scroll?ImGuiTableFlags_ScrollX:0),
        ImVec2(available,height),scroll?minimum:0.f))return;
    ImGui::TableSetupColumn("Name",ImGuiTableColumnFlags_WidthFixed,widths[0]);
    ImGui::TableSetupColumn("Share",ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Value",ImGuiTableColumnFlags_WidthFixed,widths[2]);
    for(const auto& g:groups){
        const auto color=hours?a.color(g.name):ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram);
        ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);
        if(hours&&g.name!="Unknown"){a.professionIcon(g.name);ImGui::TextColored(color,"%s",g.name.c_str());}
        else ImGui::TextUnformatted(g.name.c_str());
        ImGui::TableSetColumnIndex(1);ImGui::PushStyleColor(ImGuiCol_PlotHistogram,color);
        if(total>0)ImGui::ProgressBar(g.share,ImVec2(-1,ImGui::GetTextLineHeight()*.65f),"");
        else ImGui::TextDisabled("N/A");
        ImGui::PopStyleColor();
        Cell(2,g.value,true);
    }
    ImGui::EndTable();
}
static std::pair<int,bool> Sort(int fallback,bool asc){
    auto* specs=ImGui::TableGetSortSpecs();
    if(specs&&specs->SpecsCount==1){
        // ImGui 1.80 caches a pointer to this inline record. Growing the
        // table pool can move the record without refreshing that pointer.
        const auto& sort=GImGui->CurrentTable->SortSpecsSingle;
        specs->SpecsDirty=false;
        return {static_cast<int>(sort.ColumnUserID),sort.SortDirection==ImGuiSortDirection_Ascending};
    }
    return {fallback,asc};
}
static const std::vector<const Row*>& Sorted(SortOrder& order,const std::vector<Row>& rows,int column,bool ascending){
    if(order.column!=column||order.ascending!=ascending){order.column=column;order.ascending=ascending;order.rows=Ordered(rows,column,ascending);}
    return order.rows;
}
static constexpr std::array<MeasuredColumn,9> CharacterColumns={{{"Character",Name+1},{"Profession",Profession+1},{"Level",Level+1},{"Age",Age+1},
        {"Birthday in",Birthday+1},{"Hours",Playtime+1,ImGuiTableColumnFlags_DefaultSort|ImGuiTableColumnFlags_PreferSortDescending},
        {"Deaths",Deaths+1,ImGuiTableColumnFlags_PreferSortDescending},{"Deaths/hr",DeathRate+1,ImGuiTableColumnFlags_PreferSortDescending},
        {"Last login",LastLogin+1,ImGuiTableColumnFlags_PreferSortDescending}}};
static const std::array<float,9>& CharacterWidths(Prepared& data){
    return MeasureColumns(data.characterWidths,CharacterColumns,[&](auto& measured){
        // Reserve the known profession vocabulary, plus actual reported names.
        measured[1].Include("Necromancer");measured[2].Include("80");
        for(const auto& cells:data.characterCells)for(size_t i=0;i<cells.size();++i)measured[i].Include(cells[i],i==0?data.characterReserve:0.f);
    });
}
static void CharacterTable(Prepared& data,const Actions& a,TableColumnEdit* edit=nullptr){
    const auto& rows=data.rows;
    const auto& columns=CharacterColumns;
    const auto& widths=CharacterWidths(data);
    if(!MeasuredTable("##character_statistics_measured",columns,widths,rows.size(),true,edit,0))return;
    ImGui::TableHeadersRow();
#ifdef AE_STATISTICS_QUALIFICATION
    if(qualifiedProfile&&qualifiedProfile->activeCard==4){
        const auto* table=GImGui->CurrentTable;const auto& first=table->Columns[0];
        auto rect=ImRect(ImVec2(first.MinX,table->RowPosY1),ImVec2(first.MaxX,table->RowPosY2));rect.ClipWith(table->InnerClipRect);
        qualifiedProfile->characterSort=rect;
        qualifiedProfile->characterScroll=(table->Flags&ImGuiTableFlags_ScrollX)!=0;
        qualifiedProfile->characterScrollMax=table->InnerWindow->ScrollMax.x;
    }
#endif
    const auto [col,asc]=Sort(Playtime+1,false);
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
static constexpr std::array<MeasuredColumn,7> CapacityColumns={{{"Character",Name+1},{"Level",Level+1},{"Bag slots",BagSlots+1},
        {"Inventory",InventorySlots+1},{"Free",FreeSlots+1,ImGuiTableColumnFlags_PreferSortDescending},{"Build tabs",BuildTabs+1},{"Equip. tabs",EquipmentTabs+1}}};
static const std::array<float,7>& CapacityWidths(Prepared& data){
    return MeasureColumns(data.capacityWidths,CapacityColumns,[&](auto& measured){
        measured[0].Include("Known total");
        for(const auto& cells:data.capacityCells)for(size_t i=0;i<cells.size();++i)measured[i].Include(cells[i],i==0?data.characterReserve:0.f);
        for(size_t i=0;i<data.capacityTotals.size();++i)measured[i+2].Include(data.capacityTotals[i]);
    });
}
static void CapacityTable(Prepared& data,const Actions& a,TableColumnEdit* edit=nullptr){
    const auto& rows=data.rows;
    const auto& columns=CapacityColumns;
    const auto& widths=CapacityWidths(data);
    if(!MeasuredTable("##character_capacity_measured",columns,widths,rows.size()+1,true,edit,1))return;
    ImGui::TableHeadersRow();const auto [col,asc]=Sort(Name+1,true);
    for(const auto* r:Sorted(data.capacityOrder,rows,col-1,asc)){
        const auto& cells=data.capacityCells[size_t(r-rows.data())];
        ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);CharacterName(*r,cells[0],a);
        for(int i=1;i<=6;++i)Cell(i,cells[i],true);
    }
    ImGui::TableNextRow();Cell(0,"Known total");
    Cell(1,"");
    for(size_t i=0;i<data.capacityTotals.size();++i){
        Cell(int(i+2),data.capacityTotals[i],true);
        if(ImGui::IsItemHovered())ImGui::SetTooltip("%zu of %zu characters reported",data.capacityKnown[i],rows.size());
    }
    ImGui::EndTable();
    ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("Reported bag slots include unequipped entries. Free means explicitly empty.");
    ImGui::PopStyleColor();
}
static constexpr std::array<MeasuredColumn,5> ProfessionColumns={{{"Profession",1},{"Characters",2},
        {"Hours",3,ImGuiTableColumnFlags_DefaultSort|ImGuiTableColumnFlags_PreferSortDescending},
        {"Deaths",4,ImGuiTableColumnFlags_PreferSortDescending},{"Deaths/hr",5,ImGuiTableColumnFlags_PreferSortDescending}}};
static const std::array<float,5>& ProfessionWidths(Prepared& data){
    const auto& groups=data.professions;
    return MeasureColumns(data.professionWidths,ProfessionColumns,[&](auto& measured){
        const float icon=ImGui::GetTextLineHeight()+ImGui::GetStyle().ItemSpacing.x;
        measured[0].Include("Necromancer",icon);
        for(const auto& g:groups){
            measured[0].Include(g.group.name,icon);for(size_t i=0;i<g.cells.size();++i)measured[i+1].Include(g.cells[i]);
        }
    });
}
static void ProfessionTable(Prepared& data,const Actions& a,TableColumnEdit* edit=nullptr){
    auto& groups=data.professions;
    const auto& columns=ProfessionColumns;
    const auto& widths=ProfessionWidths(data);
    if(!MeasuredTable("##profession_statistics_measured",columns,widths,groups.size(),true,edit,2))return;
    ImGui::TableHeadersRow();const auto [col,asc]=Sort(3,false);
    auto metric=[&](const Group& g)->std::optional<double>{const auto& t=g.totals;if(col==2)return double(t.count);if(col==3&&t.playCount)return double(t.seconds);if(col==4&&t.deathCount)return double(t.deaths);if(col==5)return t.Rate();return std::nullopt;};
    if(data.professionColumn!=col||data.professionAscending!=asc){
        data.professionColumn=col;data.professionAscending=asc;
        std::stable_sort(groups.begin(),groups.end(),[&](const auto& a,const auto& b){
            const auto& x=a.group;const auto& y=b.group;
            if(col==1)return asc?x.name<y.name:x.name>y.name;
            const auto xv=metric(x),yv=metric(y);if(bool(xv)!=bool(yv))return bool(xv);
            if(xv&&*xv!=*yv)return asc?*xv<*yv:*xv>*yv;
            return x.name<y.name;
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
        const auto collection=[&](const char* label,const char* field){
            fact(collections,label,field);
            auto& metric=collections.back();
            if(!metric.stamp){
                metric.detail="No verified account observation.";
            }else if(const auto result=account.collectionCompletion.find(field);result!=account.collectionCompletion.end()){
                const auto& completion=result->second;
                char percentage[24];
                const auto share=Share(double(completion.matched),double(completion.total));
                if(share)std::snprintf(percentage,sizeof(percentage),"%.1f%%",100.0*(*share));
                else std::snprintf(percentage,sizeof(percentage),"N/A");
                metric.value=Count(completion.matched);
                metric.total=Count(completion.total);
                metric.detail=metric.value+" / "+metric.total+" ("+percentage+")\nCompletion within the qualified cached ArenaNet catalogue.";
                if(completion.Unmatched()){
                    metric.detail+="\n"+Count(completion.owned)+" account IDs reported, including "+
                        Count(completion.Unmatched())+" outside this catalogue.";
                }
            }else if(const char* reason=CollectionCompletion::CountOnlyReason(field)){
                metric.detail=reason;
            }else{
                metric.detail="A complete matching public catalogue is unavailable.";
            }
        };
        collection("Wardrobe skins","skin_ownership");
        collection("Dyes","dyes");
        collection("Miniatures","minis");
        collection("Mount types","mount_types");
        collection("Mount skins","mount_skins");
        collection("Gliders","gliders");
        collection("Outfits","outfits");
        collection("Novelties","novelties");
        collection("Jade bots","jadebots");
        collection("Skiffs","skiffs");
        collection("Mail carriers","mailcarriers");
        collection("Finishers","permanent_finishers");
        collections.back().detail+="\nPermanent finishers only; temporary uses are excluded.";
        collection("Titles","titles");
        collection("Emotes","emotes");
        collection("Home nodes","home_nodes");
        collection("Home cats","home_cats");
        collection("Homestead glyphs","homestead_glyphs");
        collection("Decorations","placed_decoration_types");
        collections.back().detail+="\nDistinct placed decoration types with positive quantities.";
        collection("Recipes","account_recipes");
        return out;
}
static const std::array<float,2>& AccountWidths(const AccountDisplay& account){
    return account.widths.Get(UI::CurrentMeasurementKey(),[&]{
        std::array<float,2> measured{};
        for(const auto* list:{&account.profile,&account.progression,&account.storage})
            for(const auto& metric:*list){
                measured[0]=std::max(measured[0],TextWidth(metric.label));
                measured[1]=std::max(measured[1],TextWidth(metric.value));
            }
        return measured;
    });
}
static const std::array<MeasuredColumn,3> CollectionColumns={{{"Collection",0},{"Owned",0},{"Total",0}}};
static const std::array<float,3>& CollectionWidths(const AccountDisplay& account){
    return account.collectionWidths.Get(UI::CurrentMeasurementKey(),[&]{
        std::array<float,3> widths{TextWidth("Collection"),TextWidth("Owned"),TextWidth("Total")};
        for(const auto& metric:account.collections){
            widths[0]=std::max(widths[0],TextWidth(metric.label));
            widths[1]=std::max(widths[1],TextWidth(metric.value));
            widths[2]=std::max(widths[2],TextWidth(metric.total));
        }
        return widths;
    });
}
static void AccountTable(const std::vector<AccountDisplay>& accounts,uint32_t id){
    if(accounts.empty()){ImGui::TextDisabled("No linked accounts in this scope.");return;}
    for(const auto& account:accounts){
        ImGui::PushID(account.id.c_str());
        if(accounts.size()>1)ImGui::TextWrapped("%s",account.label.c_str());
        const auto& metrics=id==8?account.profile:id==9?account.progression:id==10?account.storage:account.collections;
        if(metrics.empty())ImGui::TextDisabled("No verified collection totals.");
        else{
            const auto tooltip=[](const Metric& metric){
                if(metric.stamp>0)FactTooltip(metric.stamp,metric.detail);
                else if(!metric.detail.empty()&&ImGui::IsItemHovered())ImGui::SetTooltip("%s",metric.detail.c_str());
            };
            if(id==11){
                if(MeasuredTable("##collection_metrics",CollectionColumns,CollectionWidths(account),metrics.size()+1,false)){
                    ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
                    Cell(0,"Collection");Cell(1,"Owned",true);Cell(2,"Total",true);
                    for(const auto& metric:metrics){
                        Pair(metric.label.c_str(),metric.value);
                        tooltip(metric);
                        ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                        Cell(2,metric.total,true);
                        ImGui::PopStyleColor();
                        if(!metric.total.empty())tooltip(metric);
                    }
                    ImGui::EndTable();
                }
            }else{
                const std::array<MeasuredColumn,2> columns={{{"",0},{"",0}}};
                if(MeasuredTable("##account_metrics",columns,AccountWidths(account),metrics.size(),false)){
                    for(const auto& metric:metrics){
                        Pair(metric.label.c_str(),metric.value);
                        tooltip(metric);
                    }
                    ImGui::EndTable();
                }
            }
        }
        ImGui::PopID();
    }
}
static const std::array<float,2>& OverviewWidths(Prepared& data){
    return data.overviewWidths.Get(UI::CurrentMeasurementKey(),[&]{
        std::array<float,2> widths{};
        for(const auto& m:data.overview){
            widths[0]=std::max(widths[0],TextWidth(m.label));widths[1]=std::max(widths[1],TextWidth(m.value));
        }
        return widths;
    });
}
static void OverviewTable(Prepared& data){
    const std::array<MeasuredColumn,2> columns={{{"Metric",0},{"Value",0}}};
    if(MeasuredTable("##overview_v2",columns,OverviewWidths(data),data.overview.size(),false)){
        for(const auto& metric:data.overview)Pair(metric.label.c_str(),metric.value);
        ImGui::EndTable();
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
    std::array<int64_t,5> totals{};
    std::array<bool,5> overflow{};
    out.characterCells.reserve(out.rows.size());out.capacityCells.reserve(out.rows.size());
    for(const auto& r:out.rows){
        const auto label=CharacterLabel(r,out.all);
        out.characterCells.push_back({label,r.Core()&&!r.profession.empty()?r.profession:"Unknown",Count(CountValue(r,Level).value_or(-1)),AgeText(r),
            Days(r.Core()?r.birthday.until:-1),Hours(r.Core()?r.seconds:-1),Count(r.Core()?r.deaths:-1),RateText(Rate(r)),Login(r)});
        std::array<std::string,7> cells;cells[0]=label;
        for(size_t i=1;i<cells.size();++i){const auto n=CountValue(r,int(CapacityColumns[i].id)-1);cells[i]=Count(n.value_or(-1));
            if(i>=2&&n){const auto k=i-2;if(*n>INT64_MAX-totals[k])overflow[k]=true;else totals[k]+=*n;++out.capacityKnown[k];}}
        out.capacityCells.push_back(std::move(cells));
    }
    for(size_t i=0;i<totals.size();++i)out.capacityTotals[i]=Count(out.capacityKnown[i]&&!overflow[i]?totals[i]:-1);
    out.overview={{"Characters",Count(t.count)},{"Level 80",t.known?Count(t.level80)+" / "+Count(t.count):"Unknown"},
        {"Playtime",Hours(t.playCount?t.seconds:-1)},{"Deaths",Count(t.deathCount?t.deaths:-1)},
        {"Average age",t.ageCount?std::to_string(static_cast<int64_t>(double(t.ageDays)/t.ageCount/365.2425))+"y "+std::to_string(static_cast<int64_t>(std::fmod(double(t.ageDays)/t.ageCount,365.2425)))+"d":"Unknown"},
        {"Deaths/hr",RateText(t.Rate())}};
    return out;
}
static constexpr std::array<MeasuredColumn,4> CraftColumns={{{"Discipline",1,ImGuiTableColumnFlags_DefaultSort},{"Character",2},
            {"Level",3,ImGuiTableColumnFlags_PreferSortDescending},{"Active",4}}};
static const std::array<float,4>& CraftWidths(Prepared& data){
    const auto& rows=data.rows;const auto& list=data.crafts;
    return MeasureColumns(data.craftWidths,CraftColumns,[&](auto& measured){
            for(const auto& cr:list){
                measured[0].Include(rows[cr.row].crafts[cr.craft].name);measured[1].Include(data.characterCells[cr.row][0],data.characterReserve);
                measured[2].Include(cr.cells[0]);measured[3].Include(cr.cells[1]);
            }
        });
}
static void CraftTable(Prepared& data,const Actions& a,TableColumnEdit* edit=nullptr){
    const auto& rows=data.rows;auto& list=data.crafts;
    const auto& columns=CraftColumns;const auto& widths=CraftWidths(data);
    if(!MeasuredTable("##crafts_measured",columns,widths,list.size(),true,edit,3))return;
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
static const DashboardMeasurements& DashboardWidths(Prepared& data){
    return data.dashboardWidths.Get(UI::CurrentMeasurementKey(),[&]{
        DashboardMeasurements m;
        for(auto id:Dashboard::DefaultOrder)m.header[id]=Dashboard::View::MosaicHeaderWidth(id);
        m.body[0]=MeasuredWidth(OverviewWidths(data));
        m.body[4]=MeasuredWidth(CharacterWidths(data));
        m.body[1]=MeasuredWidth(CapacityWidths(data));
        m.body[5]=MeasuredWidth(ProfessionWidths(data));
        m.body[7]=MeasuredWidth(CraftWidths(data));
        m.body[3]=MeasuredWidth(BarWidths(data,0,data.playtimeBars,true));
        m.body[6]=std::max(MeasuredWidth(BarWidths(data,1,data.raceBars,false)),
            MeasuredWidth(BarWidths(data,2,data.genderBars,false)));
        float accountWidth=TextWidth("No linked accounts in this scope."),collectionWidth=accountWidth;
        for(const auto& account:data.accounts){
            accountWidth=std::max(accountWidth,MeasuredWidth(AccountWidths(account)));
            collectionWidth=std::max(collectionWidth,MeasuredWidth(CollectionWidths(account)));
            if(data.accounts.size()>1){
                accountWidth=std::max(accountWidth,TextWidth(account.label));
                collectionWidth=std::max(collectionWidth,TextWidth(account.label));
            }
        }
        for(uint32_t id:{8u,9u,10u})m.body[id]=accountWidth;
        m.body[11]=collectionWidth;
        // Conservative initial estimates from prepared row counts. Actual
        // native wrapping and scrollbar thresholds supersede these values.
        const auto& style=ImGui::GetStyle();
        const float line=ImGui::GetTextLineHeight(),spacing=style.ItemSpacing.y;
        const auto table=[&](size_t count,bool header){
            return float(count+(header?1u:0u))*(line+2*style.CellPadding.y)+style.ScrollbarSize+spacing+2.f;
        };
        m.height[0]=table(data.overview.size(),false);
        m.height[4]=table(data.rows.size(),true);
        m.height[1]=table(data.rows.size()+1,true);
        m.height[5]=table(data.professions.size(),true);
        m.height[7]=table(data.crafts.size(),true);
        m.height[3]=std::max(line+spacing,table(data.playtimeBars.size(),false));
        m.height[6]=2*(line+spacing)+std::max(line+spacing,table(data.raceBars.size(),false))+
            std::max(line+spacing,table(data.genderBars.size(),false));
        for(uint32_t id:{8u,9u,10u,11u}){
            float h=0;
            for(const auto& account:data.accounts){
                if(data.accounts.size()>1)h+=line+spacing;
                const auto& metrics=id==8?account.profile:id==9?account.progression:id==10?account.storage:account.collections;
                h+=metrics.empty()?line+spacing:table(metrics.size(),id==11);
            }
            m.height[id]=std::max(line+spacing,h);
        }
        return m;
    });
}
namespace Grid=DashboardGrid;
namespace NativeGrid=DashboardGridImGui;
static constexpr NativeGrid::Options MosaicOptions{Grid::MaxColumns,4.5f,1.25f,true};
static bool MeasuredInitialMosaic(Grid::Core& core,Prepared& data){
    const auto g=NativeGrid::Editor::MeasureGrid(MosaicOptions);
    const auto& m=DashboardWidths(data);
    const auto& style=ImGui::GetStyle();
    const float paddingX=2*style.WindowPadding.x+2.f,paddingY=2*style.WindowPadding.y+1.f;
    std::array<Grid::Rect,12> sizes{};
    for(auto id:Dashboard::InitialPriority){
        sizes[id].w=std::min(g.columns,g.Width(std::max(m.header[id],m.body[id]+paddingX)));
        // Seed the expanded footprint even for initially hidden/collapsed
        // cards; live policy owns visibility and exact body measurement.
        sizes[id].h=g.Height(m.height[id]+paddingY);
    }
    return Dashboard::ContentMosaic(core,g.columns,sizes);
}
static bool InitializeEditor(PageEditor& page,Dashboard::Preferences& preferences,bool& migration,Prepared& data){
    if(page.ready&&page.loaded==preferences.mosaic&&
        (preferences.mosaic||page.legacyOrder==preferences.order))return true;
    page.Leave();page.invalidSaved=false;
    auto widgets=Dashboard::MosaicWidgets(preferences,true);
    bool restored=false;
    if(preferences.mosaic){
        if(auto decoded=Dashboard::DecodeMosaic(*preferences.mosaic)){
            const bool legacy=preferences.mosaic->front()==Dashboard::LegacyMosaicVersion;
            const auto converted=legacy?Dashboard::EncodeMosaic(*decoded):std::vector<uint32_t>{};
            restored=page.editor.Restore(Dashboard::MosaicColumns,widgets,std::move(*decoded),true);
            if(restored&&legacy){
                preferences.mosaic=converted;preferences.mosaicOpaque=false;migration=true;
            }
        }
        page.invalidSaved=!restored;
    }
    if(!restored){
        Grid::Core initial;
        // Valid saved geometry and customized legacy ordering take precedence.
        // Never repack on a resize, font change, new roster, or page revisit.
        const bool measured=!preferences.mosaic&&!preferences.mosaicOpaque&&
            preferences.order==Dashboard::DefaultOrder&&MeasuredInitialMosaic(initial,data);
        if(!measured&&!Dashboard::InitialMosaic(initial,preferences))return false;
        const auto raw=Dashboard::EncodeMosaic(initial.PreferredLayouts());
        auto qualified=Dashboard::DecodeMosaic(raw);
        if(!qualified||!page.editor.Restore(initial.Columns(),std::move(widgets),std::move(*qualified),true))return false;
        if(!preferences.mosaic){preferences.mosaic=raw;migration=true;}
    }
    page.loaded=preferences.mosaic;page.legacyOrder=preferences.order;page.ready=true;
    return true;
}
NativeGrid::Result Render(Prepared& data,Dashboard::Preferences& preferences,PageEditor& page,const Actions& a){
    SyncCharacterPresentation(data,a);
    const auto& rows=data.rows;const auto& report=data.report;const auto& t=report.totals;
#ifdef AE_STATISTICS_QUALIFICATION
    page.profile={};ProfileScope profileScope(page.profile);
#endif
    if(!page.durable)page.ObserveLoaded(preferences);
    bool migration=false;
    const bool ready=InitializeEditor(page,preferences,migration,data);
    const auto frame=preferences;auto next=frame;
    TableColumnEdit columnEdit{frame,next,page.tableSessions};
    const auto setAllSections=[&](bool open){next.ExpandAll(open);};
    if(ready){page.editor.EditButton();ImGui::SameLine();}
    const bool restore=Dashboard::View::LayoutMenu(frame,next);
    ImGui::TextDisabled("Roster: %zu/%zu verified | Crafting: %zu/%zu",t.known,t.count,report.craftKnown,t.count);
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Current roster only; deleted characters excluded. Login is locally observed. Unknown values excluded from totals.");
    UI::ExpansionItemContext("##statistics_count_expansion",true,true,setAllSections);
    if(data.unknownAccounts)ImGui::TextWrapped("%zu account(s) have an unavailable or unverified roster.",data.unknownAccounts);
    if(rows.empty())ImGui::TextDisabled("No verified roster entries are available in this scope.");
    if(page.invalidSaved)ImGui::TextWrapped("Saved card layout is invalid. Restore Default Layout or deliberately edit to replace it.");
    bool retry=false;
    if(page.Pending(preferences)&&page.saveFailed){
        UI::ActionMessage("Layout changes are not saved; the previous saved layout is retained.",true);
        retry=UI::Button("Retry Save##statistics_layout",ImVec2(0,0),UI::ButtonRole::Compact);
        if(retry)page.editor.Cancel();
    }
    if((frame.hidden&Dashboard::CardMask)==Dashboard::CardMask)
        ImGui::TextDisabled("All cards hidden. Open Layout to show cards.");
    NativeGrid::Result result;
    if(ready&&!restore){
        if(!(next==frame))page.editor.Cancel();
        const auto& measured=DashboardWidths(data);
        std::vector<NativeGrid::Card> cards;cards.reserve(frame.order.size());
        const float padding=2*ImGui::GetStyle().WindowPadding.y+1.f;
        for(auto id:frame.order){
            // Native table scrolling permits an intentionally narrower
            // span. Intrinsic full table width is not a resize minimum.
            const float minimum=std::max(measured.header[id],std::min(measured.body[id],Em(14)));
            cards.push_back({id,Dashboard::Title(id),Dashboard::CardPolicy(frame,id),
                minimum,padding+(frame.Expanded(id)?measured.height[id]:0.f),
                page.revision*2u+(frame.Expanded(id)?1u:0u),{},!frame.Expanded(id)});
        }
        result=page.editor.Frame("##statistics_mosaic",page.scope,cards,MosaicOptions,
            [&](Grid::Id id,float height){
#ifdef AE_STATISTICS_QUALIFICATION
                page.profile.headerIds[id]=ImGui::GetCurrentWindowRead()->ID;
#endif
                Dashboard::View::MosaicHeader(id,height,frame,next);
            },
            [&](Grid::Id id){
#ifdef AE_STATISTICS_QUALIFICATION
                BodyProbe probe(page.profile,id);
#endif
                if(!frame.Expanded(id))return;
                switch(id){
                case 0:OverviewTable(data);break;
                case 4:CharacterTable(data,a,&columnEdit);break;
                case 1:CapacityTable(data,a,&columnEdit);break;
                case 8:case 9:case 10:case 11:AccountTable(data.accounts,id);break;
                case 3:Bars("##playtime",data.playtimeBars,t.seconds,true,BarWidths(data,0,data.playtimeBars,true),a);break;
                case 5:ProfessionTable(data,a,&columnEdit);break;
                case 6:
                    ImGui::TextUnformatted("Race");Bars("##race",data.raceBars,int64_t(t.count),false,BarWidths(data,1,data.raceBars,false),a);
                    ImGui::TextUnformatted("Gender");Bars("##gender",data.genderBars,int64_t(t.count),false,BarWidths(data,2,data.genderBars,false),a);break;
                case 7:CraftTable(data,a,&columnEdit);break;
                }
            });
        if(result.policyRejected)ImGui::TextDisabled("Card layout cannot fit the current content.");
        if(result.preferenceChanged){
            next.mosaic=Dashboard::EncodeMosaic(page.editor.Geometry().PreferredLayouts());
            next.mosaicOpaque=false;
            page.invalidSaved=false;
        }
    }else if(!ready)ImGui::TextDisabled("Card layout unavailable.");
    UI::ExpansionWindowContext("##statistics_all_expansion",true,setAllSections);
    if(restore){
        page.Leave();
        bool resetMigration=false;
        if(!InitializeEditor(page,next,resetMigration,data))next=frame;
        else migration=true;
    }
    if(!(next==frame)){page.editor.Cancel();preferences=std::move(next);}
    if(migration||!(preferences==frame)||retry){
        page.loaded=preferences.mosaic;page.legacyOrder=preferences.order;
        const bool success=a.save();
        page.ObserveSave(preferences,success);
    }
    return result;
}
#ifdef AE_STATISTICS_QUALIFICATION
// Test-only renderer from pre-mosaic #1429, with the same prepared data and
// shared body functions. Never compiled into the Windows addon.
static const DashboardMeasurements& LegacyDashboardWidths(Prepared& data){
    return data.dashboardWidths.Get(UI::CurrentMeasurementKey(),[&]{
        DashboardMeasurements m;
        for(auto id:Dashboard::DefaultOrder)m.header[id]=Dashboard::View::HeaderWidth(id);
        m.body[0]=MeasuredWidth(OverviewWidths(data));
        m.body[4]=MeasuredWidth(CharacterWidths(data));
        m.body[1]=MeasuredWidth(CapacityWidths(data));
        m.body[5]=MeasuredWidth(ProfessionWidths(data));
        m.body[7]=MeasuredWidth(CraftWidths(data));
        m.body[3]=MeasuredWidth(BarWidths(data,0,data.playtimeBars,true));
        m.body[6]=std::max(MeasuredWidth(BarWidths(data,1,data.raceBars,false)),
            MeasuredWidth(BarWidths(data,2,data.genderBars,false)));
        float accountWidth=TextWidth("No linked accounts in this scope."),collectionWidth=accountWidth;
        for(const auto& account:data.accounts){
            accountWidth=std::max(accountWidth,MeasuredWidth(AccountWidths(account)));
            collectionWidth=std::max(collectionWidth,MeasuredWidth(CollectionWidths(account)));
            if(data.accounts.size()>1){
                accountWidth=std::max(accountWidth,TextWidth(account.label));
                collectionWidth=std::max(collectionWidth,TextWidth(account.label));
            }
        }
        for(uint32_t id:{8u,9u,10u})m.body[id]=accountWidth;
        m.body[11]=collectionWidth;
        return m;
    });
}
void RenderLegacyQualification(Prepared& data,Dashboard::Preferences& preferences,const Actions& a,QualificationProfile& profile){
    SyncCharacterPresentation(data,a);
    profile={};ProfileScope profileScope(profile);
    const auto& rows=data.rows;const auto& report=data.report;const auto& t=report.totals;
    const auto frame=preferences;auto next=frame;
    const auto setAllSections=[&](bool open){next.ExpandAll(open);};
    ImGui::TextDisabled("Roster: %zu/%zu verified | Crafting: %zu/%zu",t.known,t.count,report.craftKnown,t.count);
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Current roster only; deleted characters excluded. Login is locally observed. Unknown values excluded from totals.");
    UI::ExpansionItemContext("##statistics_count_expansion",true,true,setAllSections);
    ImGui::SameLine();Dashboard::View::LayoutMenu(frame,next);
    if(data.unknownAccounts)ImGui::TextWrapped("%zu account(s) have an unavailable or unverified roster.",data.unknownAccounts);
    if(rows.empty())ImGui::TextDisabled("No verified roster entries are available in this scope.");
    const auto& measured=LegacyDashboardWidths(data);
    Dashboard::Widths minimums{};
    for(auto id:Dashboard::DefaultOrder)minimums[id]=std::ceil(
        std::max(measured.header[id],frame.Expanded(id)?measured.body[id]:0.f)+2*ImGui::GetStyle().CellPadding.x);
    // The compact account/overview family shares a measured column width
    // so its independently stacked cards align instead of forming ragged lanes.
    float compact=0.f;for(uint32_t id:{0u,8u,9u,10u,11u})
        if(frame.Visible(id))compact=std::max(compact,minimums[id]);
    for(uint32_t id:{0u,8u,9u,10u,11u})minimums[id]=compact;
    if((frame.hidden&Dashboard::CardMask)==Dashboard::CardMask)
        ImGui::TextDisabled("All cards hidden. Open Layout to show cards.");
    std::optional<Dashboard::View::Drop> drop;
    Dashboard::View::RenderMasonry(frame,minimums,drop,[&](uint32_t id){
        Dashboard::View::Header(id,frame,next);
        BodyProbe probe(profile,id);
        if(!frame.Expanded(id))return;
        ImGui::Separator();
        switch(id){
        case 0:OverviewTable(data);break;
        case 4:CharacterTable(data,a);break;
        case 1:CapacityTable(data,a);break;
        case 8:case 9:case 10:case 11:AccountTable(data.accounts,id);break;
        case 3:Bars("##playtime",data.playtimeBars,t.seconds,true,BarWidths(data,0,data.playtimeBars,true),a);break;
        case 5:ProfessionTable(data,a);break;
        case 6:
            ImGui::TextUnformatted("Race");Bars("##race",data.raceBars,int64_t(t.count),false,BarWidths(data,1,data.raceBars,false),a);
            ImGui::TextUnformatted("Gender");Bars("##gender",data.genderBars,int64_t(t.count),false,BarWidths(data,2,data.genderBars,false),a);break;
        case 7:CraftTable(data,a);break;
        }
    });
    UI::ExpansionWindowContext("##statistics_all_expansion",true,setAllSections);
    if(drop)next.Move(drop->moved,drop->target,drop->after);
    if(!(next==preferences)){preferences=next;a.save();}
}
#endif
}
