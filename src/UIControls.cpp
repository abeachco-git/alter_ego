#include "UIControls.h"

// Local vendored extension; no new public ImGui ABI or context fields.
namespace ImGui {
bool BeginComboWithin(const char* label,const char* preview,ImGuiComboFlags flags,const ImRect& bounds);
bool ComboWithin(const char* label,int* selected,const char* const items[],int count,int height,const ImRect& bounds);
}

namespace AlterEgo::UI {
bool BeginChild(const char* id,ImVec2 size,bool border,ImGuiWindowFlags flags){
    if(!PreserveChildBackground(ImGui::GetCurrentWindowRead()))
        ApplyWindowBackground(ImGuiCol_ChildBg);
    return ImGui::BeginChild(id,size,border,flags);
}

RowBadgeLayout MeasureRowBadges(float width,float minHeight,float left,float right,
    float minTitleWidth,ImVec2 first,ImVec2 second,float tallestFixed,float verticalPadding,float gap){
    const float line=ImGui::GetTextLineHeight();
    const float badgeH=std::max(first.y,second.y);
    const float badgeW=first.x+second.x+(first.x>0.f&&second.x>0.f?gap:0.f);
    const float available=std::max(0.f,width-left-right);
    RowBadgeLayout out;
    out.below=badgeW>0.f&&badgeW+minTitleWidth+gap>available;
    out.separate=out.below&&first.x>0.f&&second.x>0.f&&badgeW>std::max(0.f,width-right-8.f);
    out.titleHeight=TextRowHeight(minHeight,std::max({line,tallestFixed,out.below?0.f:badgeH}),verticalPadding);
    out.height=out.titleHeight;
    out.titleRight=std::max(left,width-right-(out.below||badgeW<=0.f?0.f:badgeW+gap));
    out.firstBadgeY=out.secondBadgeY=out.titleHeight*.5f;
    if(out.below){
        out.firstBadgeY=out.titleHeight+badgeH*.5f;
        out.secondBadgeY=out.firstBadgeY+(out.separate?badgeH+gap:0.f);
        out.height+=badgeH+(out.separate?badgeH+gap:0.f)+verticalPadding;
    }
    return out;
}

void AlignTextToActionHeight(float height){
    auto& dc=ImGui::GetCurrentWindow()->DC;
    dc.CurrLineTextBaseOffset=std::max(dc.CurrLineTextBaseOffset,(height-ImGui::GetTextLineHeight())*.5f);
}

bool NativePreviewMenuAction(bool available,bool separate){
    if(!available)return false;
    if(separate)ImGui::Separator();
    return MenuAction(NativePreviewLabel,MenuIcon::Preview,true,nullptr,NativePreviewHint);
}

void FindInInventoryMenuAction(uint32_t item,void (*navigate)(uint32_t)){
    const bool available=item!=0&&navigate!=nullptr;
    if(MenuAction("Find in Inventory",MenuIcon::Search,available,
        item==0?"Exact item identity is unavailable.":"Inventory navigation is unavailable.")&&available)navigate(item);
}

void SameLineIfActionFits(const char* label){
    if(ImGui::GetWindowPos().x+ImGui::GetContentRegionMax().x-ImGui::GetItemRectMax().x>=CompactButtonWidth(label)+ImGui::GetStyle().ItemSpacing.x)ImGui::SameLine();
}

TabGroupGaps::TabGroupGaps(ImGuiTabBar* current,std::initializer_list<ImGuiID> before):bar(current){
    if(!bar||!bar->WantLayout||!(bar->Flags&ImGuiTabBarFlags_FittingPolicyResizeDown))return;
    int live=0;
    for(const auto& tab:bar->Tabs){
        if(tab.LastFrameVisible<bar->PrevFrameVisible||tab.WantClose)continue;
        if(tab.Flags&(ImGuiTabItemFlags_Leading|ImGuiTabItemFlags_Trailing)){boundaries.clear();return;}
        if(live++&&std::find(before.begin(),before.end(),tab.ID)!=before.end())boundaries.push_back(tab.ID);
    }
    reserved=TabGroupExtraGap*static_cast<float>(boundaries.size());
    if(reserved<=0.f||bar->BarRect.GetWidth()<=reserved+1.f){reserved=0;return;}
    originalMaxX=bar->BarRect.Max.x;
    bar->BarRect.Max.x-=reserved;
}

void TabGroupGaps::AfterFirstTab(){
    if(reserved<=0.f)return;
    bar->BarRect.Max.x=originalMaxX;
    if(!bar->WantLayout){
        float offset=0.f;
        for(auto& tab:bar->Tabs){
            if(std::find(boundaries.begin(),boundaries.end(),tab.ID)!=boundaries.end())offset+=TabGroupExtraGap;
            tab.Offset+=offset;
        }
        bar->ScrollingRectMaxX+=reserved;
        bar->WidthAllTabs+=reserved;
        bar->WidthAllTabsIdeal+=reserved;
        auto* window=ImGui::GetCurrentWindow();
        window->DC.CursorMaxPos.x=std::max(window->DC.CursorMaxPos.x,bar->BarRect.Min.x+bar->WidthAllTabs);
        window->DC.IdealMaxPos.x=std::max(window->DC.IdealMaxPos.x,bar->BarRect.Min.x+bar->WidthAllTabsIdeal);
    }
    reserved=0.f;
}

TabGroupGaps::~TabGroupGaps(){if(reserved>0.f)bar->BarRect.Max.x=originalMaxX;}

ImGuiID EditorBackgroundKey(){return ImHashStr("AlterEgo.EditorBackgroundRole");}

void DrawSearchFrame(float available,float height){
    const auto origin = ImGui::GetCursorScreenPos();
    const auto& style = ImGui::GetStyle();
    ImGui::RenderFrame(origin, ImVec2(origin.x + available, origin.y + height),
        ImGui::GetColorU32(ImGuiCol_FrameBg), true, style.FrameRounding);
}

void PushLastItemScope(){ImGui::PushID(static_cast<int>(ImGui::GetCurrentWindow()->DC.LastItemId));}

ImVec4 ReadableMetadataColor(ImVec4 color,int percent){
    const float blend=.45f*std::min(1.f,ClampWindowTransparency(percent)/50.f);
    const auto& text=ImGui::GetStyleColorVec4(ImGuiCol_Text);
    color.x+=std::max(0.f,text.x-color.x)*blend;
    color.y+=std::max(0.f,text.y-color.y)*blend;
    color.z+=std::max(0.f,text.z-color.z)*blend;
    return color;
}

bool PreserveChildBackground(const ImGuiWindow* parent){
    for(auto* w=parent;w;w=w->ParentWindow)
        if((w->Flags&(ImGuiWindowFlags_Popup|ImGuiWindowFlags_Tooltip|ImGuiWindowFlags_Modal))||
            w->StateStorage.GetBool(EditorBackgroundKey()))return true;
    return false;
}

bool BeginWindow(const char* name,bool* open,ImGuiWindowFlags flags,BackgroundRole role){
    ApplyWindowBackground(ImGuiCol_WindowBg,role);
    const bool visible=ImGui::Begin(name,open,flags);
    ImGui::GetCurrentWindow()->StateStorage.SetBool(EditorBackgroundKey(),role==BackgroundRole::Editor);
    return visible;
}

bool BeginAttentionWindow(const char* name,bool* open,ImGuiWindowFlags flags,BackgroundRole role){
    // Suppress only native border drawing, not its layout thickness.
    ImGui::PushStyleColor(ImGuiCol_Border,ImVec4(0,0,0,0));
    const bool visible=BeginWindow(name,open,flags,role);
    ImGui::PopStyleColor();
    // The native title separator uses the same color as the outer border.
    // Restore that stationary separator separately, with its original geometry.
    auto* window=ImGui::GetCurrentWindow();
    const float separator=ImGui::GetStyle().FrameBorderSize;
    if(visible&&separator>0.f&&!(window->Flags&ImGuiWindowFlags_NoTitleBar)){
        const float y=window->Pos.y+window->TitleBarHeight()-1.f;
        auto* draw=window->DrawList;
        draw->PushClipRectFullScreen();
        draw->AddLine(ImVec2(window->Pos.x+window->WindowBorderSize,y),
            ImVec2(window->Pos.x+window->Size.x-window->WindowBorderSize,y),
            ImGui::GetColorU32(ImGuiCol_Border),separator);
        draw->PopClipRect();
    }
    return visible;
}

void DrawWindowAttentionFrame(float radians,const ImVec4& attentionColor,bool highlightAtRest){
    auto* window=ImGui::GetCurrentWindow();
    const bool rotating=std::abs(radians)>1.e-6f;
    const bool highlighted=rotating||highlightAtRest;
    const float thickness=highlighted?std::max(2.f,window->WindowBorderSize):window->WindowBorderSize;
    if(thickness<=0.f)return;
    const auto color=highlighted?ImGui::GetColorU32(attentionColor):ImGui::GetColorU32(ImGuiCol_Border);
    const auto pos=window->Pos,size=window->Size;
    const ImVec2 center(pos.x+size.x*.5f,pos.y+size.y*.5f);
    const float c=std::cos(radians),s=std::sin(radians);
    // Fit the stationary window inside the tilted frame. The inverse-rotated
    // rectangle's extent keeps the moving stroke outside the actual controls.
    const float hx=size.x*.5f,hy=size.y*.5f;
    const float x=rotating?std::abs(c)*hx+std::abs(s)*hy+thickness: hx;
    const float y=rotating?std::abs(s)*hx+std::abs(c)*hy+thickness: hy;
    auto* draw=window->DrawList;
    // Use the window's own draw list (not foreground) to respect other
    // windows and modals; relax only render clipping, never hit testing.
    draw->PushClipRectFullScreen();
    const int first=draw->VtxBuffer.Size;
    draw->AddRect(ImVec2(center.x-x,center.y-y),ImVec2(center.x+x,center.y+y),
                  color,rotating?0.f:window->WindowRounding,ImDrawCornerFlags_All,thickness);
    if(rotating)for(int i=first;i<draw->VtxBuffer.Size;++i){
        auto& p=draw->VtxBuffer[i].pos;
        const float dx=p.x-center.x,dy=p.y-center.y;
        p=ImVec2(center.x+c*dx-s*dy,center.y+s*dx+c*dy);
    }
    draw->PopClipRect();
}

void DrawProtectedBackground(ImVec2 min,ImVec2 max,float rounding){
    if(!WindowTransparencyPercent||PreserveChildBackground(ImGui::GetCurrentWindowRead())||max.x<=min.x||max.y<=min.y)return;
    ImVec4 color=ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
    color.w=ProtectedOverlayAlpha(color.w*ImGui::GetStyle().Alpha,WindowTransparencyPercent);
    if(color.w>0.f)ImGui::GetWindowDrawList()->AddRectFilled(min,max,ImGui::ColorConvertFloat4ToU32(color),rounding);
}

void TooltipLine(const char* text,ImVec4 color,float width){
    if(!text||!*text)return;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+TooltipWrapWidth(width));
    ImGui::TextColored(color,"%s",text);
    ImGui::PopTextWrapPos();
}

void DetailTooltip(const char* title,const char* body,ImVec4 color){
    if((!title||!*title)&&(!body||!*body))return;
    ImGui::BeginTooltipEx(ImGuiWindowFlags_None,ImGuiTooltipFlags_OverridePreviousTooltip);
    TooltipLine(title,color);TooltipLine(body);
    ImGui::EndTooltip();
}

void TitledTooltip(const std::string& lines){
    const auto split=lines.find('\n');
    if(split==std::string::npos){DetailTooltip(lines.c_str());return;}
    DetailTooltip(lines.substr(0,split).c_str(),lines.c_str()+split+1);
}
void CompletionEvidenceLine(CompletionEvidence evidence,const char* label){
    ImVec4 color=TooltipBody;
    const char* fallback="Remaining";
    switch(evidence){
    case CompletionEvidence::Remaining:break;
    case CompletionEvidence::InProgress:color=ImGui::GetStyleColorVec4(ImGuiCol_Text);fallback="In progress";break;
    case CompletionEvidence::Unclaimed:color=TooltipTitle;fallback="Completed - reward unclaimed";break;
    case CompletionEvidence::Complete:color=SuccessText;fallback="Completed";break;
    case CompletionEvidence::Unverified:color=WarningText;fallback="Unverified";break;
    case CompletionEvidence::Failed:color=DestructiveText;fallback="Failed";break;
    }
    TooltipLine(label?label:fallback,color);
}

bool DrawEllipsizedText(ImDrawList* draw,ImVec2 min,ImVec2 max,ImU32 color,const std::string& text){
    const auto size=ImGui::CalcTextSize(text.c_str(),nullptr,false);
    const bool clipped=size.x>max.x-min.x;
    if(max.x<=min.x||max.y<=min.y||text.empty())return clipped;
    draw->PushClipRect(min,max,true);
    ImGui::PushStyleColor(ImGuiCol_Text,ImGui::ColorConvertU32ToFloat4(color));
    ImGui::RenderTextEllipsis(draw,min,max,max.x,max.x,text.c_str(),text.c_str()+text.size(),&size);
    ImGui::PopStyleColor();
    draw->PopClipRect();
    return clipped;
}

bool DrawBoundedRowLabel(ImDrawList* draw,ImVec2 min,ImVec2 max,
    ImU32 color,const std::string& label,const std::string& trailing,
    std::optional<ImU32> trailingColor){
    if(max.x<=min.x||max.y<=min.y)return !label.empty();
    const float y=min.y+std::max(0.f,(max.y-min.y-ImGui::GetTextLineHeight())*.5f);
    const float tailWidth=trailing.empty()?0.f:ImGui::CalcTextSize(trailing.c_str(),nullptr,false).x;
    const float tailX=std::max(min.x,max.x-tailWidth);
    const float labelRight=trailing.empty()?max.x:std::max(min.x,tailX-ImGui::GetStyle().ItemInnerSpacing.x);
    const bool clipped=DrawEllipsizedText(draw,ImVec2(min.x,y),ImVec2(labelRight,max.y),color,label);
    if(!trailing.empty())
        DrawEllipsizedText(draw,ImVec2(tailX,y),max,trailingColor.value_or(ImGui::GetColorU32(ImGuiCol_Text)),trailing);
    return clipped;
}

bool StatusDisclosureHeader(const char* id,const std::string& title,const std::string& primary,ImU32 primaryColor,
    const std::string& secondary,ImU32 secondaryColor,bool chevron){
    const auto& style=ImGui::GetStyle();
    const float line=ImGui::GetTextLineHeight(),gap=style.ItemInnerSpacing.x;
    const float leftReserve=ImGui::GetTreeNodeToLabelSpacing();
    const float rightReserve=style.FramePadding.x;
    const float avail=std::max(1.f,ImGui::GetContentRegionAvail().x-leftReserve-rightReserve);
    const float pw=ImGui::CalcTextSize(primary.c_str()).x,sw=ImGui::CalcTextSize(secondary.c_str()).x;
    const float tail=pw+(secondary.empty()?0.f:gap+sw);
    const bool wrap=tail+gap+std::min(ImGui::CalcTextSize(title.c_str()).x,line*5.f)>avail;
    // A narrow pane reserves a second line, not a second interactive item.
    if(wrap)ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(style.FramePadding.x,style.FramePadding.y+(line+style.ItemSpacing.y)*.5f));
    const bool open=chevron?ChevronTreeNode(id,"",ImGuiTreeNodeFlags_CollapsingHeader):ImGui::CollapsingHeader(id);
    if(wrap)ImGui::PopStyleVar();
    if(!ImGui::IsItemVisible())return open;
    const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
    const float x=a.x+leftReserve,right=std::max(x,b.x-rightReserve);
    auto* draw=ImGui::GetWindowDrawList();
    const ImU32 labelColor=ImGui::GetColorU32(ImGuiCol_Text);
    const float firstY=wrap?a.y+style.FramePadding.y:a.y;
    const float firstBottom=wrap?firstY+line:b.y;
    const float statusY=wrap?std::max(firstBottom,b.y-style.FramePadding.y-line):a.y;
    const float statusBottom=wrap?statusY+line:b.y;
    if(wrap)DrawBoundedRowLabel(draw,ImVec2(x,firstY),ImVec2(right,firstBottom),labelColor,title);
    // Keep both counts represented even at narrow widths. The tooltip
    // retains their complete text when a count label must be ellipsized.
    const float statusWidth=std::max(0.f,std::min(tail,right-x));
    const float start=right-statusWidth;
    if(!wrap)DrawBoundedRowLabel(draw,ImVec2(x,firstY),ImVec2(std::max(x,start-gap),firstBottom),labelColor,title);
    if(secondary.empty())DrawBoundedRowLabel(draw,ImVec2(start,statusY),ImVec2(right,statusBottom),primaryColor,"",primary,primaryColor);
    else {
        const float usable=std::max(0.f,statusWidth-gap);
        const float rightWidth=tail<=statusWidth?sw:std::min(sw,usable*.5f);
        const float split=right-rightWidth;
        DrawBoundedRowLabel(draw,ImVec2(start,statusY),ImVec2(std::max(start,split-gap),statusBottom),primaryColor,"",primary,primaryColor);
        DrawBoundedRowLabel(draw,ImVec2(split,statusY),ImVec2(right,statusBottom),secondaryColor,"",secondary,secondaryColor);
    }
    return open;
}

bool BoundedPricePreview(float measuredWidth,const std::string& preview,
    const std::function<void()>& drawFull){
    const auto pos=ImGui::GetCursorScreenPos();
    const float width=std::max(1.f,ImGui::GetContentRegionAvail().x),height=ImGui::GetTextLineHeight();
    const auto end=ImVec2(pos.x+width,pos.y+height);
    ImGui::BeginGroup();
    ImGui::Dummy(ImVec2(width,height));
    if(ImGui::IsItemVisible()){
        if(measuredWidth<=width&&drawFull){
            ImGui::SetCursorScreenPos(ImVec2(end.x-measuredWidth,pos.y));
            drawFull();
        }else DrawBoundedRowLabel(ImGui::GetWindowDrawList(),pos,end,ImGui::GetColorU32(ImGuiCol_Text),"",preview);
    }
    ImGui::EndGroup();
    // A spanning selectable shares this row. Hit-test the whole visible
    // price cell, including its blank right/left space, rather than the
    // last denomination's icon or the clipped text item.
    return ImGui::IsWindowHovered()&&ImGui::IsMouseHoveringRect(pos,end,true);
}

TileBadgeLayout MeasureTileBadge(ImVec2 min,ImVec2 max,const char* label,TileBadgeCorner corner){
    TileBadgeLayout out{min,min,min,0.f};
    const float width=max.x-min.x,height=max.y-min.y;
    if(!label||!*label||width<=0.f||height<=0.f)return out;
    const float px=std::min(2.f,width*.15f),py=std::min(1.f,height*.15f);
    auto* font=ImGui::GetFont();
    const float current=ImGui::GetFontSize();
    const auto measure=[&](float size){return font->CalcTextSizeA(size,FLT_MAX,0.f,label);};
    auto text=measure(current);
    if(text.x<=0.f||text.y<=0.f)return out;
    out.fontSize=current*std::min({1.f,(width-2.f*px)/text.x,(height-2.f*py)/text.y});
    text=measure(out.fontSize);
    const float w=std::min(width,text.x+2.f*px),h=std::min(height,text.y+2.f*py);
    const bool center=corner==TileBadgeCorner::Center;
    const bool right=corner==TileBadgeCorner::BottomRight||corner==TileBadgeCorner::TopRight;
    const bool bottom=corner==TileBadgeCorner::BottomRight||corner==TileBadgeCorner::BottomLeft;
    out.min=ImVec2(center?min.x+(width-w)*.5f:right?max.x-w:min.x,
                   center?min.y+(height-h)*.5f:bottom?max.y-h:min.y);
    out.max=ImVec2(out.min.x+w,out.min.y+h);
    out.textPos=ImVec2(out.min.x+(w-text.x)*.5f,out.min.y+(h-text.y)*.5f);
    return out;
}
void DrawTileBadge(ImDrawList* draw,ImVec2 min,ImVec2 max,const char* label,TileBadgeCorner corner,
    ImU32 textColor,ImU32 background){
    const auto badge=MeasureTileBadge(min,max,label,corner);
    if(badge.fontSize<=0.f)return;
    draw->PushClipRect(min,max,true);
    if(background)draw->AddRectFilled(badge.min,badge.max,background,2.f);
    draw->AddText(ImGui::GetFont(),badge.fontSize,badge.textPos,textColor,label);
    draw->PopClipRect();
}

bool Button(const char* label, ImVec2 size,
                   ButtonRole role) {
    const bool compact = role == ButtonRole::Compact || role == ButtonRole::CompactDestructive;
    const bool destructive = role == ButtonRole::Destructive || role == ButtonRole::CompactDestructive;
    if (!compact && size.y <= 0.0f)
        size.y = ActionButtonHeight();
    if (destructive) ImGui::PushStyleColor(ImGuiCol_Text, DestructiveText);
    const bool clicked = ImGui::Button(label, size);
    if (destructive) ImGui::PopStyleColor();
    return clicked;
}

void ActionMessage(const char* message,bool error){
    if(!message||!*message)return;
    if(error)ImGui::PushStyleColor(ImGuiCol_Text,DestructiveText);
    ImGui::TextWrapped("%s",message);
    if(error)ImGui::PopStyleColor();
}

bool BeginConfirmationModal(const char* popup,const char* primary,const char* secondary,ImGuiWindowFlags flags){
    if(!ImGui::IsPopupOpen(popup))return false;
    const auto minWidth=std::min(ActionPairWidth(primary,secondary)+2*ImGui::GetStyle().WindowPadding.x+2*ImGui::GetStyle().WindowBorderSize+2.f,
        std::max(1.f,ImGui::GetIO().DisplaySize.x-2*ImGui::GetStyle().DisplaySafeAreaPadding.x));
    ImGui::SetNextWindowSizeConstraints(ImVec2(minWidth,0),ImVec2(FLT_MAX,FLT_MAX));
    return ImGui::BeginPopupModal(popup,nullptr,flags|ImGuiWindowFlags_AlwaysAutoResize);
}

float ActionFooterReserveForWidth(float width,const char* primary,const char* secondary,
    bool pending,const char* error) {
    const float spacing=ImGui::GetStyle().ItemSpacing.y;
    width=std::max(1.f,width);
    const int rows=width>=ActionPairWidth(primary,secondary)?1:2;
    float height=rows*(ActionButtonHeight()+spacing);
    if(pending)height+=ImGui::CalcTextSize("Working...",nullptr,false,width).y+spacing;
    if(error&&*error)height+=ImGui::CalcTextSize(error,nullptr,false,width).y+spacing;
    return height;
}

float ActionFooterReserve(const char* primary,const char* secondary,bool pending,const char* error){
    return ActionFooterReserveForWidth(ImGui::GetContentRegionAvail().x,primary,secondary,pending,error);
}

void InitialEditorSize(ImVec2 preferred,ImVec2 minimum,float margin,ImGuiCond condition){
    const auto display=ImGui::GetIO().DisplaySize;
    const ImVec2 maximum(std::max(1.f,display.x-margin),std::max(1.f,display.y-margin));
    minimum=ImVec2(std::max(1.f,std::min(minimum.x,maximum.x)),std::max(1.f,std::min(minimum.y,maximum.y)));
    ImGui::SetNextWindowSize(ImVec2(std::clamp(preferred.x,minimum.x,maximum.x),
        std::clamp(preferred.y,minimum.y,maximum.y)),condition);
    ImGui::SetNextWindowSizeConstraints(minimum,maximum);
}

ImVec2 MeasuredEditorSize(float contentWidth,float contentHeight,const char* primary,bool pending,const char* error){
    const auto& style=ImGui::GetStyle();
    const float width=std::max(1.f,std::max(contentWidth,ActionPairWidth(primary,"Cancel")));
    return {width+2.f*style.WindowPadding.x+style.ScrollbarSize,
        ImGui::GetFrameHeight()+2.f*style.WindowPadding.y+contentHeight+ActionFooterReserveForWidth(width,primary,"Cancel",pending,error)};
}
float BoundedPickerHeight(float desired,float rowHeight,int formRows,int maxRows){
    const float row=std::max(1.f,rowHeight);
    const float chrome=2.f*ImGui::GetStyle().WindowPadding.y+24.f+
        std::max(0,formRows)*ImGui::GetFrameHeightWithSpacing();
    const float available=std::max(1.f,ImGui::GetIO().DisplaySize.y-chrome);
    return std::min(available,std::max(std::min(row,available),std::min(desired,row*std::max(1,maxRows))));
}
float PickerResultsHeight(size_t count,float rowHeight,float trailingHeight,int maxRows){
    const auto& style=ImGui::GetStyle();
    const float row=std::max(1.f,rowHeight);
    const auto visible=std::min(count,static_cast<size_t>(std::max(1,maxRows)));
    const float padding=2.f*style.WindowPadding.y+2.f*style.ChildBorderSize;
    const float desired=row*std::max<size_t>(1,visible)+padding;
    const auto bounds=ContainedFlyoutBounds();
    const float consumed=std::max(0.f,ImGui::GetCursorScreenPos().y-ImGui::GetWindowPos().y);
    const float available=std::max(1.f,bounds.GetHeight()-consumed-style.WindowPadding.y-
        style.ItemSpacing.y-std::max(0.f,trailingHeight));
    return std::min(desired,available);
}
float PickerSearchWidth(const char* hint){
    const auto& style=ImGui::GetStyle();
    return ImGui::CalcTextSize(hint).x+2.f*style.FramePadding.x+ImGui::GetFrameHeight();
}
void SetPickerContentWidth(float contentWidth,bool resultsScroll){
    const auto& style=ImGui::GetStyle();
    const float width=std::max(contentWidth,ActionButtonWidth("Cancel"))+
        2.f*style.WindowPadding.x+(resultsScroll?style.ScrollbarSize:0.f);
    const float bounded=std::max(1.f,std::min(width,ContainedFlyoutBounds().GetWidth()));
    ImGui::SetNextWindowSizeConstraints(ImVec2(bounded,0),ImVec2(bounded,FLT_MAX));
}
void EndSelectionPopup(const char* cancelLabel){
    if(Button(cancelLabel,ImVec2(0,0),ButtonRole::Compact))ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
void InitialCatalogSize(float contentWidth,int visibleRows,int formRows,float artworkHeight){
    const auto& style=ImGui::GetStyle();
    const float line=ImGui::GetTextLineHeightWithSpacing(),frame=ImGui::GetFrameHeightWithSpacing();
    const float row=std::max(line,artworkHeight+style.ItemSpacing.y);
    const float width=std::max(contentWidth,ImGui::GetFontSize()*13.f)+2.f*style.WindowPadding.x+style.ScrollbarSize;
    const float height=std::max(1,visibleRows)*row+std::max(0,formRows)*frame+2.f*style.WindowPadding.y;
    InitialEditorSize(ImVec2(width,height),ImVec2(ImGui::GetFontSize()*12.f,frame*3.f));
}

EditAction ActionFooter(const char* scope,bool enabled,const char* primary,
    const char* secondary,ButtonRole role,
    const char* reason,bool pending,const char* error,bool showStatus,float stackWidth){
    ImGui::PushID(scope);
    const float primaryWidth=stackWidth>0.f?stackWidth:ActionButtonWidth(primary);
    const float secondaryWidth=stackWidth>0.f?stackWidth:ActionButtonWidth(secondary);
    const bool fits=stackWidth<=0.f&&ImGui::GetContentRegionAvail().x>=ActionPairWidth(primary,secondary);
    const bool save=AvailableActionButton(primary,role,enabled&&!pending,
        pending?"Operation in progress.":reason,ImVec2(primaryWidth,0));
    if(fits)ImGui::SameLine();
    const bool cancel=AvailableActionButton(secondary,ButtonRole::Standard,!pending,
        "Operation in progress.",ImVec2(secondaryWidth,0));
    if(showStatus&&pending)ActionMessage("Working...");
    if(showStatus&&error&&*error)ActionMessage(error,true);
    ImGui::PopID();
    return save?EditAction::Save:cancel?EditAction::Cancel:EditAction::None;
}

bool EditorEscape(){
    if(!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)||
       ImGui::GetIO().WantTextInput||ImGui::IsAnyItemActive()||
       ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId))return false;
    const int key=ImGui::GetKeyIndex(ImGuiKey_Escape);
    return key>=0&&ImGui::IsKeyPressed(key,false);
}

bool DiscardRequested(const char* popup,bool requested,bool dirty,bool pending,
    const char* message,bool* keptEditing){
    using namespace AlterEgo::EditorLifecycle;
    const auto decision=RequestClose(requested,dirty,pending);
    if(decision==CloseDecision::Close)return true;
    if(decision==CloseDecision::ConfirmDiscard)ImGui::OpenPopup(popup);
    bool discard=false;
    if(BeginConfirmationModal(popup,"Discard changes","Keep editing")){
        // A transaction may become pending after the confirmation was
        // opened. In that case cancel the stale close intent, never discard.
        if(pending){
            if(keptEditing)*keptEditing=true;
            ImGui::CloseCurrentPopup();
        }else{
            ImGui::TextWrapped("%s",message);
            const auto action=ActionFooter("discard",true,"Discard changes","Keep editing",ButtonRole::Destructive);
            if(action==EditAction::Save){discard=true;ImGui::CloseCurrentPopup();}
            else if(action==EditAction::Cancel||EditorEscape()){
                if(keptEditing)*keptEditing=true;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
    return discard;
}

bool DestructiveMenuItem(const char* label, bool enabled) {
    ImGui::PushStyleColor(ImGuiCol_Text, DestructiveText);
    const bool clicked = ImGui::MenuItem(label, nullptr, false, enabled);
    ImGui::PopStyleColor();
    return clicked;
}

void MenuSectionHeading(const char* title){
    if(!title||!*title)return;
    const float width=std::max(1.f,std::min(ImGui::GetFontSize()*24.f,
        ImGui::GetIO().DisplaySize.x-2.f*ImGui::GetStyle().WindowPadding.x-16.f));
    ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+width);
    ImGui::TextUnformatted(title);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

std::string MenuIconLabel(const char* label){
    std::string gutter;
    const float width=ImGui::GetFontSize()*1.35f;
    for(int i=0;i<20&&ImGui::CalcTextSize(gutter.c_str()).x<width;++i)gutter+=' ';
    return gutter+label;
}

void DrawMenuIcon(ImDrawList* draw,ImVec2 pos,MenuIcon icon,ImU32 color,float size){
    const float s=size*.82f;
    pos.y+=(size-s)*.5f;pos.x+=(size-s)*.5f;
    auto p=[&](float x,float y){return ImVec2(pos.x+x*s,pos.y+y*s);};
    const float thick=std::max(1.f,size*.085f);
    auto line=[&](float a,float b,float c,float d){draw->AddLine(p(a,b),p(c,d),color,thick);};
    auto rect=[&](float a,float b,float c,float d){draw->AddRect(p(a,b),p(c,d),color,s*.08f,0,thick);};
    auto circle=[&](float x,float y,float r){draw->AddCircle(p(x,y),s*r,color,12,thick);};
    switch(icon){
    case MenuIcon::Settings:{
        circle(.5f,.5f,.22f);circle(.5f,.5f,.36f);
        for(int i=0;i<8;++i){
            const float a=float(i)*.78539816f;
            line(.5f+.36f*std::cos(a),.5f+.36f*std::sin(a),.5f+.48f*std::cos(a),.5f+.48f*std::sin(a));
        }break;
    }
    case MenuIcon::Filter:line(.08f,.13f,.92f,.13f);line(.92f,.13f,.62f,.49f);line(.62f,.49f,.62f,.85f);line(.62f,.85f,.38f,.94f);line(.38f,.94f,.38f,.49f);line(.38f,.49f,.08f,.13f);break;
    case MenuIcon::Clear:line(.2f,.2f,.8f,.8f);line(.8f,.2f,.2f,.8f);break;
    case MenuIcon::Search:circle(.42f,.42f,.29f);line(.63f,.63f,.91f,.91f);break;
    case MenuIcon::Save:rect(.12f,.08f,.88f,.92f);rect(.27f,.08f,.72f,.36f);rect(.29f,.56f,.71f,.92f);line(.62f,.14f,.62f,.29f);break;
    case MenuIcon::New:line(.12f,.5f,.88f,.5f);line(.5f,.12f,.5f,.88f);break;
    case MenuIcon::Paste:rect(.18f,.2f,.82f,.94f);rect(.35f,.04f,.65f,.27f);line(.34f,.48f,.66f,.48f);line(.34f,.68f,.66f,.68f);break;
    case MenuIcon::Edit:line(.15f,.85f,.25f,.55f);line(.25f,.55f,.72f,.08f);line(.72f,.08f,.92f,.28f);line(.92f,.28f,.45f,.75f);line(.45f,.75f,.15f,.85f);line(.61f,.19f,.81f,.39f);break;
    case MenuIcon::Rename:line(.5f,.1f,.5f,.9f);line(.27f,.1f,.73f,.1f);line(.27f,.9f,.73f,.9f);break;
    case MenuIcon::Duplicate:rect(.06f,.06f,.62f,.62f);rect(.38f,.38f,.94f,.94f);break;
    case MenuIcon::Copy:rect(.12f,.06f,.7f,.76f);rect(.31f,.24f,.89f,.94f);line(.45f,.48f,.74f,.48f);break;
    case MenuIcon::Share:circle(.2f,.5f,.13f);circle(.8f,.16f,.13f);circle(.8f,.84f,.13f);line(.32f,.43f,.68f,.23f);line(.32f,.57f,.68f,.77f);break;
    case MenuIcon::Compare:rect(.07f,.12f,.93f,.88f);line(.5f,.12f,.5f,.88f);break;
    case MenuIcon::Preview:line(.04f,.5f,.3f,.24f);line(.3f,.24f,.7f,.24f);line(.7f,.24f,.96f,.5f);line(.96f,.5f,.7f,.76f);line(.7f,.76f,.3f,.76f);line(.3f,.76f,.04f,.5f);circle(.5f,.5f,.17f);break;
    case MenuIcon::Delete:line(.12f,.23f,.88f,.23f);line(.36f,.1f,.64f,.1f);line(.36f,.1f,.36f,.23f);line(.64f,.1f,.64f,.23f);rect(.23f,.23f,.77f,.91f);line(.42f,.4f,.42f,.75f);line(.58f,.4f,.58f,.75f);break;
    case MenuIcon::Regenerate:draw->PathArcTo(p(.5f,.5f),s*.35f,.1f,5.3f,12);draw->PathStroke(color,0,thick);line(.7f,.14f,.92f,.14f);line(.92f,.14f,.92f,.36f);break;
    case MenuIcon::Open:rect(.1f,.32f,.7f,.9f);line(.42f,.55f,.9f,.08f);line(.58f,.08f,.9f,.08f);line(.9f,.08f,.9f,.4f);break;
    case MenuIcon::Detach:line(.08f,.76f,.38f,.46f);line(.62f,.54f,.92f,.24f);line(.18f,.18f,.82f,.82f);break;
        case MenuIcon::Link:line(.12f,.60f,.12f,.80f);line(.12f,.80f,.32f,.88f);line(.32f,.88f,.63f,.57f);line(.37f,.43f,.68f,.12f);line(.68f,.12f,.88f,.20f);line(.88f,.20f,.88f,.40f);line(.88f,.40f,.60f,.68f);line(.32f,.68f,.68f,.32f);break;
    }
}

bool IconButton(const char* id,MenuIcon icon,const char* hint,bool enabled,const char* disabledReason){
    const float height=ImGui::GetFrameHeight();
    if(!enabled){ImGui::PushItemFlag(ImGuiItemFlags_Disabled,true);ImGui::PushStyleVar(ImGuiStyleVar_Alpha,ImGui::GetStyle().Alpha*.45f);}
    const bool clicked=Button(id,ImVec2(height,height),ButtonRole::Compact);
    if(ImGui::IsItemVisible()){
        const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
        const float size=ImGui::GetFontSize();
        DrawMenuIcon(ImGui::GetWindowDrawList(),ImVec2((a.x+b.x-size)*.5f,(a.y+b.y-size)*.5f),
            icon,ImGui::GetColorU32(ImGuiCol_Text),size);
    }
    if(enabled){if(ImGui::IsItemHovered())Hint(hint);}
    else{DisabledHint(disabledReason?disabledReason:hint);ImGui::PopStyleVar();ImGui::PopItemFlag();}
    return enabled&&clicked;
}

float FilterButtonWidth(int activeCount){
    const float height=ImGui::GetFrameHeight();
    if(activeCount<=0)return height;
    return height+ImGui::CalcTextSize(std::to_string(activeCount).c_str()).x+ImGui::GetStyle().FramePadding.x;
}

bool FilterButton(int activeCount){
    const float height=ImGui::GetFrameHeight();
    const bool clicked=Button("###filter_button",ImVec2(FilterButtonWidth(activeCount),height),ButtonRole::Compact);
    if(ImGui::IsItemVisible()){
        const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
        const auto color=activeCount>0?ImGui::GetColorU32(TooltipTitle):ImGui::GetColorU32(ImGuiCol_Text);
        const float iconSize=ImGui::GetFontSize();
        auto* draw=ImGui::GetWindowDrawList();
        DrawMenuIcon(draw,ImVec2(a.x+(height-iconSize)*.5f,(a.y+b.y-iconSize)*.5f),MenuIcon::Filter,color,iconSize);
        if(activeCount>0){
            const auto count=std::to_string(activeCount);
            const auto size=ImGui::CalcTextSize(count.c_str());
            draw->AddText(ImVec2(a.x+height,(a.y+b.y-size.y)*.5f),color,count.c_str());
        }
    }
    if(ImGui::IsItemHovered())Hint("Filters");
    return clicked;
}

bool MenuAction(const char* label,MenuIcon icon,bool enabled,const char* reason,const char* description){
    const auto pos=ImGui::GetCursorScreenPos();
    auto* draw=ImGui::GetWindowDrawList();
    const auto size=ImGui::GetFontSize();
    const auto padded=MenuIconLabel(label);
    const bool destructive=icon==MenuIcon::Delete;
    const bool clicked=destructive?DestructiveMenuItem(padded.c_str(),enabled):ImGui::MenuItem(padded.c_str(),nullptr,false,enabled);
    DrawMenuIcon(draw,pos,icon,enabled?(destructive?ImGui::GetColorU32(DestructiveText):ImGui::GetColorU32(ImGuiCol_Text)):ImGui::GetColorU32(ImGuiCol_TextDisabled),size);
    if(!enabled)DisabledHint(reason);
    else if(description&&*description&&ImGui::IsItemHovered())Hint(description);
    return clicked;
}

bool BeginActionMenu(const char* label,MenuIcon icon,bool enabled,const char* reason){
    const auto pos=ImGui::GetCursorScreenPos();auto* draw=ImGui::GetWindowDrawList();
    const auto size=ImGui::GetFontSize();const auto color=ImGui::GetColorU32(enabled?ImGuiCol_Text:ImGuiCol_TextDisabled);
    const auto padded=MenuIconLabel(label);
    const bool open=ImGui::BeginMenu(padded.c_str(),enabled);
    DrawMenuIcon(draw,pos,icon,color,size);
    if(!enabled)DisabledHint(reason);
    return open;
}

void UnavailableTabButton(const char* label,const char* reason){
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha,0.4f);
    ImGui::TabItemButton(label,ImGuiTabItemFlags_NoReorder);
    ImGui::PopStyleVar();
    DisabledHint(reason);
}

bool AvailableActionButton(const char* label,ButtonRole role,bool enabled,const char* reason,ImVec2 size){
    if(!enabled){ImGui::PushItemFlag(ImGuiItemFlags_Disabled,true);ImGui::PushStyleVar(ImGuiStyleVar_Alpha,ImGui::GetStyle().Alpha*.45f);}
    const bool clicked=Button(label,size,role)&&enabled;
    if(!enabled){
        DisabledHint(reason);
        ImGui::PopStyleVar();ImGui::PopItemFlag();
    }
    return clicked;
}

void DrawDisclosureChevron(ImDrawList* draw,ImVec2 c,bool expanded,ImU32 color,float s){
    const ImVec2 a(c.x-(expanded?4.f:2.f)*s,c.y-(expanded?2.f:4.f)*s);
    const ImVec2 b(c.x+(expanded?0.f:2.f)*s,c.y+(expanded?2.f:0.f)*s);
    const ImVec2 end(c.x+(expanded?4.f:-2.f)*s,c.y+(expanded?-2.f:4.f)*s);
    draw->AddLine(a,b,color,1.5f*s);draw->AddLine(b,end,color,1.5f*s);
}

bool DisclosureToggle(const char* id,bool expanded,const char* title,float height){
    const auto p=ImGui::GetCursorScreenPos();
    const float s=ImGui::GetFontSize()/13.f,w=std::max(1.f,16.f*s);
    const bool clicked=ImGui::InvisibleButton(id,ImVec2(w,height));
    const bool hovered=ImGui::IsItemHovered();
    DrawDisclosureChevron(ImGui::GetWindowDrawList(),ImVec2(p.x+w*.5f,p.y+height*.5f),expanded,
        ImGui::GetColorU32(ImGuiCol_Text),s);
    if(hovered)ImGui::SetTooltip("%s %s",expanded?"Collapse":"Expand",title);
    return clicked;
}

bool DisclosureHeading(const char* id,bool expanded,const char* title){
    ImGui::PushID(id);
    const bool arrow=DisclosureToggle("##chevron",expanded,title,ImGui::GetTextLineHeight());
    ImGui::SameLine(0.f,4.f*ImGui::GetFontSize()/13.f);
    ImGui::TextUnformatted(title);
    const bool label=ImGui::IsItemClicked(ImGuiMouseButton_Left);
    ImGui::PopID();
    return arrow||label;
}

bool StoredDisclosureHeading(const char* id,const char* title){
    const auto key=ImGui::GetID(id);
    auto* storage=ImGui::GetStateStorage();
    bool open=storage->GetBool(key,false);
    if(DisclosureHeading(id,open,title)){open=!open;storage->SetBool(key,open);}
    return open;
}
namespace {
bool ChevronTreeNodeImpl(const char* id,const char* label,ImGuiTreeNodeFlags flags,bool separate){
    const auto native=[&]{return separate?ImGui::TreeNodeEx(id,flags,"%s",label):ImGui::TreeNodeEx(id,flags);};
    if(flags&(ImGuiTreeNodeFlags_Leaf|ImGuiTreeNodeFlags_Bullet))return native();
    const auto origin=ImGui::GetCursorScreenPos();
    const auto& style=ImGui::GetStyle();
    const bool framed=(flags&ImGuiTreeNodeFlags_Framed)!=0;
    const float font=ImGui::GetFontSize();
    const float baseline=ImGui::GetCurrentWindowRead()->DC.CurrLineTextBaseOffset;
    const float offsetY=std::max(baseline,(framed||(flags&ImGuiTreeNodeFlags_FramePadding))?
        style.FramePadding.y:std::min(baseline,style.FramePadding.y));
    const auto color=ImGui::GetColorU32(ImGuiCol_Text);
    ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(0,0,0,0));
    const bool open=native();
    ImGui::PopStyleColor();
    if(ImGui::IsItemVisible()){
        auto* draw=ImGui::GetWindowDrawList();
        DrawDisclosureChevron(draw,ImVec2(origin.x+style.FramePadding.x+font*.5f,
            origin.y+offsetY+font*.5f),open,color,font/13.f);
        const char* end=ImGui::FindRenderedTextEnd(label);
        if(end!=label){
            const ImVec2 pos(origin.x+font+style.FramePadding.x*(framed?3.f:2.f),origin.y+offsetY);
            if(framed)draw->PushClipRect(ImGui::GetItemRectMin(),ImGui::GetItemRectMax(),true);
            draw->AddText(pos,color,label,end);
            if(framed)draw->PopClipRect();
        }
    }
    return open;
}
}
bool ChevronTreeNode(const char* label,ImGuiTreeNodeFlags flags){return ChevronTreeNodeImpl(label,label,flags,false);}
bool ChevronTreeNode(const char* id,const char* label,ImGuiTreeNodeFlags flags){return ChevronTreeNodeImpl(id,label,flags,true);}

TabFlyoutResult TabFlyoutRow(const char* label,bool selected,const char* arrowId,const char* popup,float labelWidth){
    const float h=ImGui::GetTextLineHeightWithSpacing();
    const bool clicked=ImGui::Selectable(label,selected,ImGuiSelectableFlags_DontClosePopups,ImVec2(labelWidth,h));
    const auto min=ImGui::GetItemRectMin(),max=ImGui::GetItemRectMax();
    const auto color=ImGui::GetColorU32(ImGuiCol_Text);
    auto* draw=ImGui::GetWindowDrawList();
    if(selected){
        const ImVec2 check(max.x-17.f,(min.y+max.y)*.5f);
        draw->AddLine(ImVec2(check.x-4,check.y),ImVec2(check.x-1,check.y+3),color,1.7f);
        draw->AddLine(ImVec2(check.x-1,check.y+3),ImVec2(check.x+5,check.y-4),color,1.7f);
    }
    ImGui::SameLine(0.f,0.f);
    const auto p=ImGui::GetCursorScreenPos();
    const ImVec2 size(27.f,h);
    if(ImGui::InvisibleButton(arrowId,size)||(ImGui::IsItemHovered()&&!ImGui::IsPopupOpen(popup)))ImGui::OpenPopup(popup);
    const ImVec2 c(p.x+size.x*.5f,p.y+size.y*.5f);
    draw->AddLine(ImVec2(c.x-2,c.y-4),ImVec2(c.x+2,c.y),color,1.6f);
    draw->AddLine(ImVec2(c.x+2,c.y),ImVec2(c.x-2,c.y+4),color,1.6f);
    return {clicked,ImVec2(p.x+size.x,min.y)};
}

bool BeginCombo(const char* id, const char* preview,
                       ImGuiComboFlags flags, float width,
                       ComboRole role) {
    if (width > 0.0f) ImGui::SetNextItemWidth(width);
    if (role == ComboRole::Gold) {
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.10f, 0.09f, 0.06f, 0.85f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.16f, 0.13f, 0.08f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.20f, 0.16f, 0.09f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_Border, SectionGold);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.85f, 0.55f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.08f, 0.07f, 0.05f, 0.98f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.5f);
    }
    const bool open = ImGui::BeginComboWithin(id, preview, flags, ContainedFlyoutBounds());
    if (role == ComboRole::Gold) {
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(6);
    }
    return open;
}

bool Combo(const char* label,int* selected,const char* const items[],int count,int height){
    return ImGui::ComboWithin(label,selected,items,count,height,ContainedFlyoutBounds());
}

bool SortDirectionButton(const char* id,bool& ascending,float width){
    const bool changed=Button(id,ImVec2(width,0),ButtonRole::Compact);
    if(changed)ascending=!ascending;
    const auto lo=ImGui::GetItemRectMin(),hi=ImGui::GetItemRectMax();
    const float x=(lo.x+hi.x)*.5f,y=(lo.y+hi.y)*.5f,r=5.f;
    const auto color=IM_COL32(220,220,220,255);
    auto* draw=ImGui::GetWindowDrawList();
    if(ascending)draw->AddTriangleFilled(ImVec2(x,y-r),ImVec2(x-r,y+r),ImVec2(x+r,y+r),color);
    else draw->AddTriangleFilled(ImVec2(x-r,y-r),ImVec2(x+r,y-r),ImVec2(x,y+r),color);
    if(ImGui::IsItemHovered())Hint(ascending?"Ascending; reverse sort":"Descending; reverse sort");
    return changed;
}

int ResizeString(ImGuiInputTextCallbackData* data) {
    if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto* str = static_cast<std::string*>(data->UserData);
        str->resize(data->BufTextLen);
        data->Buf = str->data();
    }
    return 0;
}

namespace {
const ImGuiWindow* FlyoutRoot(){
    const auto* root=ImGui::GetCurrentWindowRead();
    // Native popup roots are separate windows; follow their actual parent
    // chain rather than using RootWindow (which stops at a popup).
    while(root->ParentWindow&&(root->Flags&(ImGuiWindowFlags_ChildWindow|ImGuiWindowFlags_Popup)))
        root=root->ParentWindow;
    return root;
}
}
ImRect ContainedFlyoutBounds(){
    const auto* root=FlyoutRoot();
    const auto display=ImGui::GetIO().DisplaySize;
    const auto safe=ImGui::GetStyle().DisplaySafeAreaPadding;
    const ImVec2 lo(std::ceil(std::max(root->Pos.x,safe.x)),
                    std::ceil(std::max(root->Pos.y,safe.y)));
    const ImVec2 hi(std::floor(std::min(root->Pos.x+root->Size.x,display.x-safe.x)),
                    std::floor(std::min(root->Pos.y+root->Size.y,display.y-safe.y)));
    return ImRect(lo,ImVec2(std::max(lo.x,hi.x),std::max(lo.y,hi.y)));
}
namespace {
ImGuiID FlyoutAnchorKey(ImGuiID id,const char* field){return ImHashStr(field,0,id);}
}
void OpenContainedPopup(const char* popup,const ImRect& anchor){
    auto* owner=ImGui::GetCurrentWindow();
    const auto id=owner->GetID(popup);
    auto& storage=owner->StateStorage;
    // Window-relative coordinates move with the owner, including nested
    // flyouts. No global popup registry or persistent settings are needed.
    storage.SetFloat(FlyoutAnchorKey(id,"ae_anchor_left"),anchor.Min.x-owner->Pos.x);
    storage.SetFloat(FlyoutAnchorKey(id,"ae_anchor_top"),anchor.Min.y-owner->Pos.y);
    storage.SetFloat(FlyoutAnchorKey(id,"ae_anchor_right"),anchor.Max.x-owner->Pos.x);
    storage.SetFloat(FlyoutAnchorKey(id,"ae_anchor_bottom"),anchor.Max.y-owner->Pos.y);
    ImGui::OpenPopup(popup);
}
bool BeginContainedPopup(const char* popup,ImGuiWindowFlags flags){
    if(!ImGui::IsPopupOpen(popup))return ImGui::BeginPopup(popup,flags);
    auto& g=*GImGui;
    const auto* owner=ImGui::GetCurrentWindowRead();
    const auto id=ImGui::GetID(popup);
    const auto& storage=owner->StateStorage;
    const auto bounds=ContainedFlyoutBounds();
    const ImVec2 limit(bounds.GetWidth(),bounds.GetHeight());
    if(limit.x<1.f||limit.y<1.f){g.NextWindowData.ClearFlags();return false;}
    const ImRect anchor(
        ImVec2(owner->Pos.x+storage.GetFloat(FlyoutAnchorKey(id,"ae_anchor_left")),
               owner->Pos.y+storage.GetFloat(FlyoutAnchorKey(id,"ae_anchor_top"))),
        ImVec2(owner->Pos.x+storage.GetFloat(FlyoutAnchorKey(id,"ae_anchor_right")),
               owner->Pos.y+storage.GetFloat(FlyoutAnchorKey(id,"ae_anchor_bottom"))));
    ImVec2 minimum(0,0),maximum=limit;
    if(g.NextWindowData.Flags&ImGuiNextWindowDataFlags_HasSizeConstraint){
        const auto requested=g.NextWindowData.SizeConstraintRect;
        maximum=ImVec2(std::clamp(requested.Max.x,1.f,limit.x),
                       std::clamp(requested.Max.y,1.f,limit.y));
        minimum=ImVec2(std::clamp(requested.Min.x,0.f,maximum.x),
                       std::clamp(requested.Min.y,0.f,maximum.y));
    }
    ImGui::SetNextWindowSizeConstraints(minimum,maximum);
    // Dear ImGui 1.80 measures newly opened auto-resize popups in a hidden
    // frame. On visible frames use its exact next auto-fit calculation with
    // the same size constraints that BeginPopup will consume.
    auto* previous=g.OpenPopupStack[g.BeginPopupStack.Size].Window;
    ImVec2 expected=previous?ImGui::CalcWindowNextAutoFitSize(previous):maximum;
    expected=ImVec2(std::clamp(expected.x,1.f,maximum.x),
                    std::clamp(expected.y,1.f,maximum.y));
    ImGuiDir direction=previous?previous->AutoPosLastDirection:ImGuiDir_Down;
    auto pos=ImGui::FindBestWindowPosForPopupEx(ImVec2(anchor.Min.x,anchor.Max.y),expected,&direction,bounds,anchor,
        ImGuiPopupPositionPolicy_Default);
    pos.x=std::clamp(pos.x,bounds.Min.x,bounds.Max.x-expected.x);
    pos.y=std::clamp(pos.y,bounds.Min.y,bounds.Max.y-expected.y);
    if(previous)previous->AutoPosLastDirection=direction;
    ImGui::SetNextWindowPos(pos,ImGuiCond_Always);
    return ImGui::BeginPopup(popup,flags|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize);
}

ImRect ContextLaunchAnchor(){
    const auto* window=ImGui::GetCurrentWindowRead();
    if((window->Flags&ImGuiWindowFlags_Popup)&&window->ParentWindow)
        return window->ParentWindow->DC.LastItemRect;
    return LastItemRect();
}
void RequestDraftFlyout(DraftFlyoutState& state,const ImRect& anchor){
    const auto origin=FlyoutRoot()->Pos;
    state={};
    state.left=anchor.Min.x-origin.x;state.top=anchor.Min.y-origin.y;
    state.right=anchor.Max.x-origin.x;state.bottom=anchor.Max.y-origin.y;
}
ImRect DraftFlyoutAnchor(const DraftFlyoutState& state){
    const auto origin=FlyoutRoot()->Pos;
    return ImRect(ImVec2(origin.x+state.left,origin.y+state.top),
        ImVec2(origin.x+state.right,origin.y+state.bottom));
}
bool BeginDraftFlyout(const char* popup,DraftFlyoutState& state,float contentWidth){
    const auto bounds=ContainedFlyoutBounds();
    if(bounds.GetWidth()<1.f||bounds.GetHeight()<1.f)return false;
    const auto frame=ImGui::GetFrameCount();
    if(!ImGui::IsPopupOpen(popup)){
        // Do not steal an unrelated modal's focus. A hidden/collapsed owner
        // suspends rendering; resume its draft without treating that as Cancel.
        if(ImGui::GetTopMostPopupModal()){state.lastFrame=-1;return false;}
        if(state.lastFrame>=0&&frame==state.lastFrame+1)state.dismissRequested=true;
        OpenContainedPopup(popup,DraftFlyoutAnchor(state));
    }
    state.lastFrame=frame;
    const auto& style=ImGui::GetStyle();
    const float padX=2.f*style.WindowPadding.x,padY=2.f*style.WindowPadding.y;
    float width=std::clamp(std::max(contentWidth,ActionPairWidth("Apply","Cancel"))+padX,
        1.f,bounds.GetWidth());
    auto footer=[&]{return ActionFooterReserveForWidth(std::max(1.f,width-padX),"Apply","Cancel");};
    float maximumBody=std::max(1.f,bounds.GetHeight()-padY-footer());
    if(state.bodyHeight>maximumBody){
        width=std::min(bounds.GetWidth(),width+style.ScrollbarSize);
        maximumBody=std::max(1.f,bounds.GetHeight()-padY-footer());
    }
    // A newly opened ImGui popup has a hidden measurement frame. Use that
    // frame to observe the actual form, then size to its natural content.
    state.bodyLimit=std::min(maximumBody,state.bodyHeight>0.f?state.bodyHeight:maximumBody);
    const float height=std::min(bounds.GetHeight(),state.bodyLimit+padY+footer());
    ImGui::SetNextWindowSizeConstraints(ImVec2(width,height),ImVec2(width,height));
    return BeginContainedPopup(popup,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
}
void BeginDraftFlyoutBody(const char* id,DraftFlyoutState& state){
    BeginChild(id,ImVec2(0,std::max(1.f,state.bodyLimit)),false);
}
void EndDraftFlyoutBody(DraftFlyoutState& state){
    const auto* body=ImGui::GetCurrentWindowRead();
    if(!body->SkipItems)
        state.bodyHeight=std::max(1.f,std::ceil(body->DC.CursorMaxPos.y-body->DC.CursorStartPos.y+
            2.f*body->WindowPadding.y));
    ImGui::EndChild();
}

void ContentSizedWindow(float preferredWidth,float margin){
    const auto display=ImGui::GetIO().DisplaySize;
    const float width=std::max(1.f,std::min(preferredWidth,display.x-margin));
    const float height=std::max(1.f,display.y-margin);
    ImGui::SetNextWindowSizeConstraints(ImVec2(width,0),ImVec2(width,height));
}

bool NativePreviewButton(bool available,const char* id){
    if(!available)return false;
    SameLineIfActionFits(NativePreviewLabel);
    const auto label=std::string(NativePreviewLabel)+id;
    const bool clicked=Button(label.c_str());
    if(ImGui::IsItemHovered())Hint(NativePreviewHint);
    return clicked;
}

void PrepareSearchFocus(int focus){
    if(focus!=2)return;
    const auto id=ImGui::GetID("##query");
    if(GImGui->ActiveId==id){
        if(auto* state=ImGui::GetInputTextState(id)){
            state->SelectAll();state->CursorAnimReset();
        }
        return;
    }
    ImGui::SetKeyboardFocusHere();
}

bool WindowTransparencyControl(){
    WindowTransparencyPercent=ClampWindowTransparency(WindowTransparencyPercent);
    ImGui::SetNextItemWidth(SettingField("Window transparency"));
    ImGui::SliderInt("##ae_window_transparency",&WindowTransparencyPercent,
        0,MaxWindowTransparency,"%d%%",ImGuiSliderFlags_AlwaysClamp);
    const bool edited=ImGui::IsItemDeactivatedAfterEdit();
    if(ImGui::IsItemHovered())Hint("Additional background transparency. Text, controls, tooltips and popups retain their theme opacity.");
    SameLineIfActionFits("Reset");
    if(Button("Reset##ae_window_transparency",ImVec2(0,0),ButtonRole::Compact)){
        WindowTransparencyPercent=0;
        return true;
    }
    return edited;
}

float SettingField(const char* label){
    const float avail=std::max(1.f,ImGui::GetContentRegionAvail().x);
    const float start=ImGui::GetCursorPosX();
    const float labelWidth=std::max(ImGui::GetFontSize()*12.f,ImGui::CalcTextSize(label).x+ImGui::GetStyle().ItemSpacing.x);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    if(avail>=labelWidth+ImGui::GetFontSize()*8.f)ImGui::SameLine(start+labelWidth);
    return std::max(1.f,std::min(ImGui::GetContentRegionAvail().x,ImGui::GetFontSize()*13.f));
}

void FilterFieldLabel(const char* label) {
    const float x=ImGui::GetCursorPosX();
    const float labelWidth=ImGui::GetFontSize()*10.f;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine(x+std::max(labelWidth,ImGui::CalcTextSize(label).x+ImGui::GetStyle().ItemSpacing.x));
}

bool FilterChoice(const char* label, int& selected, const char* const options[], int count) {
    ImGui::PushID(label);
    FilterFieldLabel(label);
    ImGui::SetNextItemWidth(FilterFieldWidth());
    const bool changed=Combo("##value", &selected, options, count);
    ImGui::PopID();
    return changed;
}

bool FilterChoice(const char* label, std::string& selected, const std::vector<std::string>& options) {
    ImGui::PushID(label);
    FilterFieldLabel(label);
    bool changed = false;
    if (BeginCombo("##value", selected.empty() ? "All" : selected.c_str(), 0, FilterFieldWidth())) {
        if (SelectableOption("All", selected.empty()) && !selected.empty()) { selected.clear(); changed = true; }
        for (const auto& option : options)
            if (SelectableOption(option.c_str(), selected == option) && selected != option) {
                selected = option; changed = true;
            }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    return changed;
}

bool FilterInt(const char* label,int& value) {
    ImGui::PushID(label);
    FilterFieldLabel(label);
    ImGui::SetNextItemWidth(FilterFieldWidth());
    const bool changed=ImGui::InputInt("##value",&value);
    ImGui::PopID();
    return changed;
}

bool MultiFilterChoice(const char* label,std::set<std::string>& selected,
    const std::vector<std::pair<std::string,std::string>>& options) {
    ImGui::PushID(label);
    FilterFieldLabel(label);
    bool changed=false;
    std::string preview=selected.empty()?"All":std::to_string(selected.size())+" selected";
    if(selected.size()==1){
        const auto& id=*selected.begin();
        const auto it=std::find_if(options.begin(),options.end(),[&](const auto& option){return option.first==id;});
        preview=it==options.end()?id:it->second;
    }
    if(BeginCombo("##value",preview.c_str(),0,FilterFieldWidth())) {
        if(ImGui::Selectable("All",selected.empty(),ImGuiSelectableFlags_DontClosePopups)) {
            if(!selected.empty()){selected.clear();changed=true;}
        }
        for(const auto& option:options) {
            ImGui::PushID(option.first.c_str());
            bool on=selected.count(option.first)!=0;
            if(ImGui::Checkbox(option.second.c_str(),&on)) {
                if(on)selected.insert(option.first);else selected.erase(option.first);
                changed=true;
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    return changed;
}

bool FilterPopupFooter(bool canReset){
    ImGui::Separator();
    const float start=ImGui::GetCursorPosX();
    const float available=ImGui::GetContentRegionAvail().x;
    const float resetWidth=CompactButtonWidth("Reset filters"),closeWidth=CompactButtonWidth("Close");
    const bool reset=AvailableActionButton("Reset filters",ButtonRole::Compact,canReset,"No active filters");
    if(canReset&&ImGui::IsItemHovered())Hint("Reset filters (keep search text)");
    if(available>=resetWidth+ImGui::GetStyle().ItemSpacing.x+closeWidth)
        ImGui::SameLine(start+available-closeWidth);
    if(Button("Close",ImVec2(0,0),ButtonRole::Compact))ImGui::CloseCurrentPopup();
    return canReset&&reset;
}

bool TabDropdownHeaderHovered(const ImGuiTabBar* bar,ImVec2 min,ImVec2 max){
    if(!bar||ImGui::GetTopMostPopupModal())return false;
    if(!ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup|
                               ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))return false;
    ImRect visible(min,max);
    visible.ClipWith(bar->BarRect);
    visible.ClipWith(ImGui::GetCurrentWindow()->OuterRectClipped);
    visible.Min.x=std::max(visible.Min.x,bar->ScrollingRectMinX);
    visible.Max.x=std::min(visible.Max.x,bar->ScrollingRectMaxX);
    return visible.GetWidth()>0.f&&visible.GetHeight()>0.f&&
        ImGui::IsMouseHoveringRect(visible.Min,visible.Max,false);
}

void HandleTabDropdown(TabDropdownState& state, ImGuiTabBar* tabBar,
                              ImGuiID previousTab, ImGuiID currentTab,
                              ImVec2 tabMin, ImVec2 tabMax) {
    state.requestOpen = false;
    state.requestClose = false;
    state.labelClicked = false;
    state.anchor = ImVec2(tabMin.x, tabMax.y);

    const ImVec2 arrow(tabMax.x - 13.0f, (tabMin.y + tabMax.y) * 0.5f);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImU32 color = ImGui::GetColorU32(ImGuiCol_Text);
    draw->AddLine(ImVec2(arrow.x - 4.0f, arrow.y - 2.0f),
                  ImVec2(arrow.x, arrow.y + 2.0f), color, 1.6f);
    draw->AddLine(ImVec2(arrow.x, arrow.y + 2.0f),
                  ImVec2(arrow.x + 4.0f, arrow.y - 2.0f), color, 1.6f);

    // Raw header rectangles must not react through a modeless editor,
    // confirmation, or other addon window. Keep the dropdown's own hover bridge.
    state.headerHovered = TabDropdownHeaderHovered(tabBar,tabMin,tabMax);
    if(ImGui::GetTopMostPopupModal()){
        state.requestClose=state.popupOpen;state.hoverSeconds=0.f;return;
    }
    const bool clicked = state.headerHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    if (!state.headerHovered) {
        state.hoverSeconds = 0.0f;
        state.suppressHoverUntilLeave = false;
    }
    if (clicked) {
        state.hoverSeconds = 0.0f;
        state.suppressHoverUntilLeave = true;
        if (ImGui::GetIO().MousePos.x >= tabMax.x - 26.0f) {
            if (state.pinned && state.popupOpen)
                state.requestClose = true;
            else {
                state.pinned = true;
                state.requestOpen = true;
                state.outsideSeconds = 0.0f;
            }
            // BeginTabItem may have queued a selection; a chevron never navigates.
            if (tabBar && previousTab && previousTab != currentTab)
                tabBar->NextSelectedTabId = previousTab;
        } else {
            state.labelClicked = true;
            if (tabBar) tabBar->NextSelectedTabId = currentTab;
        }
    } else if (state.headerHovered && !state.suppressHoverUntilLeave &&
               !state.popupOpen) {
        state.hoverSeconds += ImGui::GetIO().DeltaTime;
        if (state.hoverSeconds >= 1.0f) {
            state.hoverSeconds = 0.0f;
            state.pinned = false;
            state.outsideSeconds = 0.0f;
            state.requestOpen = true;
        }
    }
}

bool TabDropdownMenuHovered() {
    const ImVec2 pos = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    return ImGui::IsMouseHoveringRect(pos,
        ImVec2(pos.x + size.x, pos.y + size.y), false);
}

void FinishTabDropdown(TabDropdownState& state, bool actionSelected,
                              bool mouseOverMenu, bool mouseOverSubmenu) {
    if (state.labelClicked || state.requestClose || actionSelected) {
        state.pinned = false;
        state.outsideSeconds = 0.0f;
        ImGui::CloseCurrentPopup();
    } else if (!state.pinned) {
        // Same 250ms bridge as Library, also protecting nested flyouts.
        if (state.headerHovered || mouseOverMenu || mouseOverSubmenu) {
            state.outsideSeconds = 0.0f;
        } else {
            state.outsideSeconds += ImGui::GetIO().DeltaTime;
            if (state.outsideSeconds >= 0.25f) {
                state.outsideSeconds = 0.0f;
                state.suppressHoverUntilLeave = true;
                ImGui::CloseCurrentPopup();
            }
        }
    }
}

void SyncTabDropdownOpen(TabDropdownState& state, const char* popup) {
    state.popupOpen = ImGui::IsPopupOpen(popup);
    if (!state.popupOpen) {
        state.pinned = false;
        state.outsideSeconds = 0.0f;
    }
}

void TabGroupDividerBefore(const ImGuiTabBar* bar,ImGuiID following){
    if(!bar||!following)return;
    for(int i=1;i<bar->Tabs.Size;++i){
        const auto& next=bar->Tabs[i];
        const auto& prev=bar->Tabs[i-1];
        if(next.ID!=following)continue;
        if(next.LastFrameVisible!=ImGui::GetFrameCount()||
           prev.LastFrameVisible!=ImGui::GetFrameCount())return;
        // Both main-tab groups use the central section. Respect the real gap
        // and clipping rectangle from the vendored ImGui 1.80 tab layout.
        const float left=bar->BarRect.Min.x+IM_FLOOR(prev.Offset-bar->ScrollingAnim)+prev.Width;
        const float right=bar->BarRect.Min.x+IM_FLOOR(next.Offset-bar->ScrollingAnim);
        if(right-left<2.f)return;
        const float x=IM_FLOOR((left+right)*.5f)+.5f;
        const float y=bar->BarRect.Min.y;
        const float h=bar->BarRect.GetHeight();
        if(x<bar->ScrollingRectMinX+1.f||x>bar->ScrollingRectMaxX-1.f||h<=0.f)return;
        auto* draw=ImGui::GetWindowDrawList();
        draw->PushClipRect(ImVec2(bar->ScrollingRectMinX,y),
                           ImVec2(bar->ScrollingRectMaxX,y+h),true);
        auto color=ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
        color.w*=.58f;
        draw->AddLine(ImVec2(x,y+h*.15f),ImVec2(x,y+h*.85f),
                      ImGui::GetColorU32(color),1.f);
        draw->PopClipRect();
        return;
    }
}

void RenderFilterChips(const FilterChips& chips, const std::function<void()>& reset) {
    const float avail = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const float startX = ImGui::GetCursorPosX();
    float used = 0.0f;
    bool any = false;
    auto place = [&](float width) {
        if (any && used + gap + width <= avail) { ImGui::SameLine(); used += gap + width; }
        else { ImGui::SetCursorPosX(startX); used = width; }
        any = true;
    };
    for (const auto& chip : chips) {
        if (chip.label.empty()) continue;
        ImGui::PushID(chip.id.c_str());
        if (!chip.remove) {
            const float width = std::min(avail, ImGui::CalcTextSize(chip.label.c_str()).x);
            place(width);
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", chip.label.c_str());
        } else {
            std::string shown = chip.label;
            // Preserve the close affordance even when a narrow sidebar truncates a label.
            while (!shown.empty() && CompactButtonWidth((shown + "...  x").c_str()) > avail) {
                size_t end = shown.size() - 1;
                while (end > 0 && (static_cast<unsigned char>(shown[end]) & 0xC0) == 0x80) --end;
                shown.resize(end);
            }
            if (CompactButtonWidth((chip.label + "  x").c_str()) <= avail) shown = chip.label;
            else if (!shown.empty()) shown += "...";
            const std::string label = (shown.empty() ? std::string("x") : shown + "  x") + "###remove_filter";
            const float width = std::min(avail, CompactButtonWidth(label.c_str()));
            place(width);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.50f, 0.40f, 0.18f, 0.80f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.58f, 0.46f, 0.22f, 0.90f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.58f, 0.46f, 0.22f, 0.90f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.85f, 0.55f, 1.0f));
            const bool clicked = Button(label.c_str(), ImVec2(width, 0), ButtonRole::Compact);
            ImGui::PopStyleColor(4);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Remove filter: %s", chip.label.c_str());
            if (clicked) chip.remove();
        }
        ImGui::PopID();
    }
    if (ActiveFilterCount(chips) > 0) {
        const float width = std::min(avail, CompactButtonWidth("Clear all"));
        place(width);
        if (Button("Clear all##filters", ImVec2(width, 0), ButtonRole::Compact)) reset();
        if (ImGui::IsItemHovered()) Hint("Clear all filters (keep search text)");
    }
}

bool CatalogCard(const char* id, const char* name, const char* description, bool selected) {
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const float line = std::max(14.0f, ImGui::GetTextLineHeight());
    const float height = line * 2.0f + 4.0f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 max(pos.x+width, pos.y+height);
    dl->AddRectFilled(pos, max, selected ? IM_COL32(60,80,100,200) : IM_COL32(35,35,40,180), 3.0f);
    dl->AddRect(pos, max, selected ? IM_COL32(100,160,220,255) : IM_COL32(80,80,80,180), 3.0f);
    const bool clicked = ImGui::InvisibleButton(id, ImVec2(width, height));
    dl->PushClipRect(pos, max, true);
    dl->AddText(ImVec2(pos.x+6, pos.y+2), IM_COL32(200,180,255,255), name);
    dl->AddText(ImVec2(pos.x+6, pos.y+2+line), IM_COL32(150,150,150,220), description);
    dl->PopClipRect();
    if(ImGui::IsItemHovered())DetailTooltip(name,description);
    ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y+height+2));
    return clicked;
}

void CompactReferenceColumns(float desiredLabelWidth){
    const auto& style=ImGui::GetStyle();
    const float available=std::max(1.f,ImGui::GetContentRegionAvail().x-4.f*style.CellPadding.x);
    const float width=std::max(1.f,std::min(desiredLabelWidth,available*.38f));
    ImGui::TableSetupColumn("Category",ImGuiTableColumnFlags_WidthFixed,width);
    ImGui::TableSetupColumn("Selection",ImGuiTableColumnFlags_WidthStretch);
}
static void CompactReferenceLabelBody(const char* label){
    const auto start=ImGui::GetCursorScreenPos();
    const float w=std::max(1.f,ImGui::GetContentRegionAvail().x);
    const float h=ImGui::GetFrameHeight();
    ImGui::Dummy(ImVec2(w,h));
    if(ImGui::IsItemVisible()){
        const auto color=ImGui::GetColorU32(ImGuiCol_TextDisabled);
        DrawBoundedRowLabel(ImGui::GetWindowDrawList(),start,ImVec2(start.x+w,start.y+h),color,label);
    }
    ClippedTextHint(ImGui::IsItemHovered(),label,w);
}
void CompactReferenceLabel(const char* label){
    ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);
    CompactReferenceLabelBody(label);ImGui::TableSetColumnIndex(1);
}
bool ReferencePreviewRow(const char* id,const char* label,const std::string& value,
                                bool inherited,const char* hint,bool interactive,bool frameAligned,
                                ImTextureID valueIcon,ImU32 valueColor) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    const auto* table=ImGui::GetCurrentContext()->CurrentTable;
    const float line=ImGui::GetTextLineHeight();
    const float labelWidth=std::max(1.f,ImGui::GetContentRegionAvail().x);
    const float width=std::max(1.f,table->Columns[1].WorkMaxX-table->Columns[1].WorkMinX);
    const float reserve=(frameAligned?ImGui::GetFrameHeight():0.f)+(inherited?line*1.4f:0.f);
    const float iconWidth=valueIcon&&width-reserve>=line*2.f?line+ImGui::GetStyle().ItemInnerSpacing.x:0.f;
    const float wrap=std::max(1.f,width-reserve-iconWidth);
    // A temporarily locked selector keeps the native combo's single-line
    // frame geometry; ordinary read-only browsing still wraps.
    const auto layout=frameAligned
        ? MeasureReferenceRow(line,line,ImGui::GetFrameHeight(),wrap)
        : MeasureReferenceRow(ImGui::CalcTextSize(label,nullptr,false,labelWidth).y,
            ImGui::CalcTextSize(value.c_str(),nullptr,false,wrap).y,line,wrap);
    const auto start=ImGui::GetCursorScreenPos();
    auto* draw=ImGui::GetWindowDrawList();
    if(frameAligned)CompactReferenceLabelBody(label);
    else if(!ImGui::GetCurrentWindow()->SkipItems){
        draw->AddText(ImGui::GetFont(),ImGui::GetFontSize(),ImVec2(start.x,start.y+layout.labelY),
                      ImGui::GetColorU32(ImGuiCol_TextDisabled),label,nullptr,labelWidth);
    }
    ImGui::TableSetColumnIndex(1);
    const auto pos=ImGui::GetCursorScreenPos();
    // Zero width is essential: SpanAllColumns then uses the entire table
    // work rectangle, not a value-cell-sized rectangle starting at column 0.
    const bool clicked=interactive
        ? ImGui::Selectable(id,false,ImGuiSelectableFlags_SpanAllColumns,ImVec2(0,layout.height))
        : (ImGui::Dummy(ImVec2(width,layout.height)),false);
    if(!ImGui::GetCurrentWindow()->SkipItems){
        const float inset=frameAligned?ImGui::GetStyle().FramePadding.x:0.f;
        if(iconWidth>0.f){
            const float y=pos.y+(layout.height-line)*.5f;
            draw->AddImage(valueIcon,ImVec2(pos.x+inset,y),ImVec2(pos.x+inset+line,y+line));
        }
        const float valueX=pos.x+inset+iconWidth;
        const auto color=valueColor?valueColor:ImGui::GetColorU32(interactive?ImGuiCol_Text:ImGuiCol_TextDisabled);
        if(frameAligned)DrawBoundedRowLabel(draw,ImVec2(valueX,pos.y),
            ImVec2(std::max(valueX,pos.x+width-reserve-inset),pos.y+layout.height),color,value);
        else draw->AddText(ImGui::GetFont(),ImGui::GetFontSize(),ImVec2(valueX,pos.y+layout.valueY),
            color,value.c_str(),nullptr,layout.wrap);
        if(inherited&&width>=reserve){
            const float scale=line/13.f;
            const float x=pos.x+width-(frameAligned?ImGui::GetFrameHeight():0.f)-line*.7f,y=pos.y+layout.linkY;
            const auto color=ImGui::GetColorU32(ImGuiCol_TextDisabled);
            draw->AddCircle(ImVec2(x-3.f*scale,y+2.f*scale),3.f*scale,color,12,1.2f*scale);
            draw->AddCircle(ImVec2(x+3.f*scale,y-2.f*scale),3.f*scale,color,12,1.2f*scale);
            draw->AddLine(ImVec2(x-scale,y+scale),ImVec2(x+scale,y-scale),color,1.2f*scale);
        }
    }
    if((interactive||frameAligned)&&ImGui::IsItemHovered()){
        if(hint||frameAligned)DetailTooltip(value.c_str(),hint);
    }
    return clicked;
}
}
