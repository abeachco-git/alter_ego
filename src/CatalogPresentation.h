#pragma once
#include "AddonShared.h"
#include "IconManager.h"
#include "CatalogRowCore.h"
#include "UIControls.h"
#include <algorithm>
namespace AlterEgo::UI {
// A fixed-height list row; caller owns stable ID, selection, context menu,
// and domain-specific trailing content. No catalog requests from this helper.
inline float CatalogRowHeight(float iconSize=16.f){return CatalogRowPitch(ImGui::GetTextLineHeight(),iconSize);}
// Shared striping for selectable catalog rows and ordinary wallet rows.
inline void CatalogRowBackground(int row,ImVec2 p,ImVec2 end,bool selected=false,bool hovered=false){
    const ImU32 bg=selected?IM_COL32(80,64,28,90):hovered?IM_COL32(60,56,40,60):row&1?IM_COL32(255,255,255,10):0;
    if(bg)ImGui::GetWindowDrawList()->AddRectFilled(p,end,bg,2.f);
}
// One graphic and stable hit target for every pin surface.
inline bool PinButton(const char* id,bool pinned,const char* pinTip,const char* unpinTip,float size=0.f){
    if(size<=0.f)size=ImGui::GetFrameHeight();
    const ImVec2 p=ImGui::GetCursorScreenPos();
    const ImVec2 end(p.x+size,p.y+size);
    const bool clicked=ImGui::InvisibleButton(id,ImVec2(size,size));
    auto* draw=ImGui::GetWindowDrawList();
    draw->AddRectFilled(p,end,pinned?IM_COL32(80,64,28,200):
        ImGui::IsItemHovered()?IM_COL32(60,56,40,150):IM_COL32(0,0,0,130),3.f);
    draw->AddRect(p,end,pinned?IM_COL32(232,196,122,230):IM_COL32(140,130,110,170),3.f);
    if(pinned){
        const auto text=ImGui::CalcTextSize("*");
        draw->AddText(ImVec2(p.x+(size-text.x)*.5f,p.y+(size-text.y)*.5f),
            IM_COL32(245,220,150,255),"*");
    }
    if(ImGui::IsItemHovered())Hint(pinned?unpinTip:pinTip);
    return clicked;
}
// Catalog item and currency artwork share the existing cache and visible
// row demand. No metadata lookup or request owner is introduced.
inline void DrawCatalogIcon(ImDrawList* draw,uint32_t id,const std::string& url,ImVec2 p,ImVec2 end,ImU32 tint=IM_COL32_WHITE){
    auto* tex=IconManager::GetOrRequestIcon(id,url,true);
    if(tex&&tex->Resource)draw->AddImage(tex->Resource,p,end,ImVec2(0,0),ImVec2(1,1),tint);
}
struct CatalogRowResult {bool clicked=false,hovered=false;};
// Both catalog rows and tiles use the same native activation and hover
// target. Caller supplies its stable ID scope and immediately owns the
// context menu for this item.
inline CatalogRowResult CatalogHitTarget(const char* id,ImVec2 size){
    const bool clicked=ImGui::InvisibleButton(id,size);
    return {clicked,ImGui::IsItemHovered()};
}
// The fixed-height clipper must use exactly the vertical advance made by
// each submitted line, including explicit spacing. One shared loop prevents
// individual pages from drifting or inheriting a different style.
template<class RenderLine>
inline void CatalogLines(int count,float pitch,float gap,RenderLine render){
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(ImGui::GetStyle().ItemSpacing.x,gap));
    ImGuiListClipper clipper;clipper.Begin(count,pitch);
    while(clipper.Step())for(int row=clipper.DisplayStart;row<clipper.DisplayEnd;++row)render(row);
    ImGui::PopStyleVar();
}
template<class RenderRow>
inline void CatalogRows(int count,RenderRow render){
    CatalogLines(count,CatalogRowHeight(),0.f,render);
}
// Shared grid interaction, image geometry, selection and hover ring.
 // The caller supplies rarity/neutral colors and domain-specific badges.
inline CatalogRowResult CatalogTile(const char* id,float size,uint32_t artwork,
    const std::string& url,bool selected,ImU32 background,ImU32 border=0,
    ImU32 tint=IM_COL32_WHITE){
    const auto p=ImGui::GetCursorScreenPos();
    const ImVec2 end(p.x+size,p.y+size);
    const auto hit=CatalogHitTarget(id,ImVec2(size,size));
    auto* draw=ImGui::GetWindowDrawList();
    draw->AddRectFilled(p,end,background,2.f);
    if(artwork)DrawCatalogIcon(draw,artwork,url,p,end,tint);
    if(border)draw->AddRect(p,end,border,2.f,0,1.5f);
    if(selected)draw->AddRect(ImVec2(p.x-1,p.y-1),ImVec2(end.x+1,end.y+1),IM_COL32(232,196,122,255),2.5f,0,2.f);
    if(hit.hovered)draw->AddRect(p,end,IM_COL32(232,196,122,180),2.f,0,1.5f);
    return hit;
}
// Quantity overlay shares the tile's native hit target.
inline void CatalogTileCount(const std::string& count){
    DrawTileBadge(ImGui::GetWindowDrawList(),ImGui::GetItemRectMin(),ImGui::GetItemRectMax(),
        count.c_str(),TileBadgeCorner::BottomRight);
}
inline void CatalogScrollToRow(int row,float pitch){
    ImGui::SetScrollY(CatalogCenteredScroll(row,pitch,ImGui::GetWindowHeight()));
}
// Intrinsic width of the same icon/name/indicator geometry used by CatalogRow.
inline float CatalogRowIntrinsicWidth(const std::string& name,float iconSize=16.f,
    const std::string& trailing={},bool ownership=false){
    return 8.f+iconSize+6.f+ImGui::CalcTextSize(name.c_str()).x+6.f+
        (ownership?16.f:trailing.empty()?0.f:ImGui::CalcTextSize(trailing.c_str()).x+12.f);
}
inline CatalogRowResult CatalogRow(int row,bool selected,uint32_t iconId,
    const std::string& url,const std::string& name,const std::string& rarity,
    const std::string& trailing={},bool dim=false,int ownership=-1,const std::function<void()>& details={},
    float iconSize=16.f,bool neutral=false) {
    const float pitch=CatalogRowHeight(iconSize),height=pitch;
    const ImVec2 p=ImGui::GetCursorScreenPos();
    const float w=ImMax(1.f,ImGui::GetContentRegionAvail().x);
    const ImVec2 end(p.x+w,p.y+height);
    // Respect native button ownership and activation (click/release or
    // keyboard navigation); do not independently poll the mouse-down event.
    const auto hit=CatalogHitTarget("##catalog_row",ImVec2(w,height));
    const bool hovered=hit.hovered;
    auto* dl=ImGui::GetWindowDrawList();
    const auto rc=neutral?ImVec4(.45f,.45f,.48f,1.f):GetSkinRarityColor(rarity);
    CatalogRowBackground(row,p,end,selected,hovered);
    if(selected||hovered)dl->AddRect(p,end,selected?IM_COL32(232,196,122,220):IM_COL32(197,161,85,110),2.f);
    if(!neutral)dl->AddRectFilled(ImVec2(p.x,p.y+2),ImVec2(p.x+3,end.y-2),ImGui::ColorConvertFloat4ToU32(dim?ImVec4(rc.x*.55f,rc.y*.55f,rc.z*.55f,.85f):rc));
    const float sz=iconSize;
    const ImVec2 ip(p.x+8,p.y+(height-sz)*.5f),ie(ip.x+sz,ip.y+sz);
    dl->AddRectFilled(ip,ie,ImGui::ColorConvertFloat4ToU32(ImVec4(rc.x*.18f,rc.y*.18f,rc.z*.18f,1)),1.5f);
    DrawCatalogIcon(dl,iconId,url,ip,ie,dim?IM_COL32(170,170,170,130):IM_COL32_WHITE);
    const auto textColor=ImGui::GetColorU32(dim?ImGuiCol_TextDisabled:ImGuiCol_Text);
    const float ty=p.y+(height-ImGui::GetTextLineHeight())*.5f;
    const float tailWidth=trailing.empty()?0.f:ImGui::CalcTextSize(trailing.c_str()).x+12.f;
    const float left=ie.x+6.f;
    // Keep the name visible on narrow panels; the full tail remains in
    // the caller's details tooltip when it cannot fit beside the name.
    const bool showTail=!trailing.empty()&&ownership<0&&end.x-left>tailWidth+48.f;
    const float right=end.x-6.f-(ownership>=0?16.f:showTail?tailWidth:0.f);
    if(right>left){dl->PushClipRect(ImVec2(left,p.y),ImVec2(right,end.y),true);
        dl->AddText(ImVec2(left,ty),textColor,name.c_str());dl->PopClipRect();}
    if(showTail)dl->AddText(ImVec2(end.x-tailWidth+6,ty),ImGui::GetColorU32(ImGuiCol_TextDisabled),trailing.c_str());
    if(ownership>=0){const ImVec2 dot(end.x-12,p.y+height*.5f);
        if(ownership){dl->AddCircleFilled(dot,4,IM_COL32(50,110,60,220));dl->AddCircle(dot,4,IM_COL32(111,204,122,255),14,1.2f);
            dl->AddLine(ImVec2(dot.x-2,dot.y),ImVec2(dot.x-.5f,dot.y+1.5f),IM_COL32(180,240,190,255),1.5f);
            dl->AddLine(ImVec2(dot.x-.5f,dot.y+1.5f),ImVec2(dot.x+2.5f,dot.y-2),IM_COL32(180,240,190,255),1.5f);}
        else dl->AddCircle(dot,3.5f,IM_COL32(120,110,90,200),14,1.2f);}
    if(hovered&&details)details();
    else ClippedTextHint(hovered,name,right-left);
    return hit;
}
// Pin and currency content have separate native hit targets; the label
// is clipped independently of the right-aligned amount. Caller renders
// the specialized amount and actions using the existing domain helpers.
inline float WalletRowHeight(){return std::ceil(std::max(CatalogRowHeight(),ImGui::GetFrameHeight()));}
inline void WalletCatalogLabel(uint32_t id,const std::string& url,const std::string& name,const std::string& description,float amountWidth){
    const float pitch=WalletRowHeight();
    const auto p=ImGui::GetCursorScreenPos();
    const float width=std::max(1.f,ImGui::GetContentRegionAvail().x-amountWidth-8.f);
    const auto hit=CatalogHitTarget("##wallet_label",ImVec2(width,pitch));
    auto* draw=ImGui::GetWindowDrawList();
    const float iconSize=16.f;
    const ImVec2 ip(p.x+2,p.y+(pitch-iconSize)*.5f),ie(ip.x+iconSize,ip.y+iconSize);
    draw->PushClipRect(p,ImVec2(p.x+width,p.y+pitch),true);
    draw->AddRectFilled(ip,ie,IM_COL32(255,255,255,12),1.5f);
    DrawCatalogIcon(draw,id,url,ip,ie);
    const float left=ie.x+6.f,ty=p.y+(pitch-ImGui::GetTextLineHeight())*.5f;
    draw->AddText(ImVec2(left,ty),ImGui::GetColorU32(ImGuiCol_Text),name.c_str());
    draw->PopClipRect();
    if(hit.hovered&&!description.empty())DetailTooltip(name.c_str(),description.c_str());
    else ClippedTextHint(hit.hovered,name,p.x+width-left);
}
// Fixed-pitch collapsible header for hierarchical catalogs. Native hit target
// and clipper geometry are the same as ordinary catalog rows.
inline bool CatalogBranchRow(int row,bool expanded,const std::string& name,
    const std::function<void(ImDrawList*,ImVec2,ImVec2)>& decorated={},bool storageSelection=false,bool selected=false){
    const auto p=ImGui::GetCursorScreenPos();
    const float h=CatalogRowHeight(),w=ImMax(1.f,ImGui::GetContentRegionAvail().x);
    const ImVec2 end(p.x+w,p.y+h);
    const auto hit=CatalogHitTarget("##catalog_branch",ImVec2(w,h));
    CatalogRowBackground(row,p,end,selected,hit.hovered);
    auto* draw=ImGui::GetWindowDrawList();
    const auto color=ImGui::GetColorU32(ImGuiCol_Text);
    const ImVec2 c(p.x+8.f,p.y+h*.5f);
    if(!storageSelection)DrawDisclosureChevron(draw,c,expanded,color);
    const ImVec2 left(p.x+(storageSelection?6.f:18.f),p.y);
    if(end.x>left.x){
        draw->PushClipRect(left,end,true);
        if(decorated)decorated(draw,left,end);
        else draw->AddText(ImVec2(left.x,p.y+(h-ImGui::GetTextLineHeight())*.5f),color,name.c_str());
        draw->PopClipRect();
    }
    ClippedTextHint(hit.hovered,name,end.x-left.x-(decorated?32.f:0.f));
    return hit.clicked;
}
// Shared measured identity header: artwork and trailing evidence reserve
// their own geometry. Long identity text wraps; narrow badges move below.
inline void CatalogBanner(const std::string& name,const std::string& subtitle,
                          const std::string& rarity,const std::string& badge={},
                          uint32_t artwork=0,const std::string& url={},
                          ImVec4 badgeColor=TooltipBody) {
    const auto p=ImGui::GetCursorScreenPos();const float w=std::max(1.f,ImGui::GetContentRegionAvail().x);
    const float font=ImGui::GetFontSize(),pad=std::max(6.f,font*.55f),gap=std::max(4.f,font*.35f);
    const float inner=std::max(1.f,w-2*pad-4.f);
    const float icon=artwork&&inner>=font*6.f?std::max(32.f,font*2.f):0.f;
    const float left=p.x+pad+4.f+(icon>0.f?icon+gap:0.f);
    const float content=std::max(1.f,inner-(icon>0.f?icon+gap:0.f));
    const float bw=badge.empty()?0.f:ImGui::CalcTextSize(badge.c_str()).x;
    const bool side=!badge.empty()&&content>=bw+gap+font*7.f;
    const float wrap=std::max(1.f,content-(side?bw+gap:0.f));
    const float nh=ImGui::CalcTextSize(name.c_str(),nullptr,false,wrap).y;
    const float sh=subtitle.empty()?0.f:ImGui::CalcTextSize(subtitle.c_str(),nullptr,false,wrap).y;
    const float bh=badge.empty()||side?0.f:ImGui::CalcTextSize(badge.c_str(),nullptr,false,content).y+gap;
    const float textH=nh+(sh>0.f?gap+sh:0.f)+bh;
    const float h=2*pad+std::max(icon,textH);
    const auto rc=GetSkinRarityColor(rarity);
    const ImVec2 end(p.x+w,p.y+h);
    auto* dl=ImGui::GetWindowDrawList();const auto tint=ImGui::ColorConvertFloat4ToU32(ImVec4(rc.x*.22f,rc.y*.22f,rc.z*.22f,.95f));
    dl->AddRectFilledMultiColor(p,end,tint,IM_COL32(20,20,24,250),IM_COL32(20,20,24,250),tint);
    dl->AddRectFilled(ImVec2(p.x,p.y+3),ImVec2(p.x+3,end.y-3),ImGui::ColorConvertFloat4ToU32(rc));
    ImGui::Dummy(ImVec2(w,h));
    dl->PushClipRect(p,end,true);
    if(icon>0.f){
        const ImVec2 a(p.x+pad+4.f,p.y+(h-icon)*.5f),b(a.x+icon,a.y+icon);
        dl->AddRectFilled(a,b,IM_COL32(255,255,255,12),2.f);
        DrawCatalogIcon(dl,artwork,url,a,b);
    }
    const ImVec2 origin(left,p.y+(h-textH)*.5f);
    dl->AddText(ImGui::GetFont(),font,origin,ImGui::GetColorU32(rarity.empty()?ImGui::GetStyleColorVec4(ImGuiCol_Text):rc),name.c_str(),nullptr,wrap);
    if(sh>0.f)dl->AddText(ImGui::GetFont(),font,ImVec2(left,origin.y+nh+gap),ImGui::GetColorU32(ImGuiCol_TextDisabled),subtitle.c_str(),nullptr,wrap);
    if(!badge.empty()){
        const auto position=side?ImVec2(end.x-pad-bw,p.y+(h-ImGui::GetTextLineHeight())*.5f):
            ImVec2(std::max(left,end.x-pad-bw),origin.y+nh+(sh>0.f?gap+sh:0.f)+gap);
        dl->AddText(ImGui::GetFont(),font,position,ImGui::GetColorU32(badgeColor),badge.c_str(),nullptr,side?0.f:content);
    }
    dl->PopClipRect();
}
}
