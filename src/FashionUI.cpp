#include "UIControls.h"
#include <windows.h>
#include "FashionUI.h"
#include "LibraryHost.h"
#include "RecordSelectionCore.h"
#include "CharacterOrderCore.h"
#include "EditorLifecycle.h"
#include "NativeAccounts.h"
#include "InventorySource.h"
#include "IconManager.h"
#include "TooltipCore.h"
#include "SkinBrowserPresentation.h"
#include "CatalogPresentation.h"
#include "OwnedSkins.h"
#include "AdditionalCatalogStore.h"
#include "BackgroundWorkers.h"
#include "ComposableLoadouts.h"
#include "imgui_internal.h"
#include <cfloat>
#include <sstream>

namespace AlterEgo::FashionView {
namespace Edit=Fashion::Edit;
struct OutfitPickerData {
    struct Row {uint32_t id;std::string name;};
    std::atomic<int> status{0}; // Loading, ready, failed; publishes immutable rows.
    std::vector<Row> rows;
};
nlohmann::json Controller::FashionFormSnapshot(){
    return {{"name",std::string(name_)},{"notes",std::string(notes_)},
        {"characters",std::string(characterNames_)},{"weight",weightIndex_},
        {"wardrobe_link",draft_.wardrobe_link},
        {"character_associations",AlterEgo::CharacterIdentity::EncodeAssociations(draft_.associations)}};
}
static const char* kFashionWeights[] = {"Unknown", "Light", "Medium", "Heavy", "Any"};

static std::vector<uint32_t> FashionSkinIds(const AlterEgo::DecodedWardrobeLink& w) {
    return {w.helm_skin,w.shoulders_skin,w.chest_skin,w.gloves_skin,w.leggings_skin,
            w.boots_skin,w.backpack_skin,w.aquabreather_skin,w.aquatic_weapon_a,
            w.aquatic_weapon_b,w.weapon_a_main,w.weapon_a_off,w.weapon_b_main,w.weapon_b_off};
}

// One appearance demand identity for browsing and editing. The retained
// wardrobe payload also qualifies same-ID replacement.
static void DemandSavedFashionAppearance(const AlterEgo::Fashion::Look& look,const AlterEgo::DecodedWardrobeLink& w){
    static std::string lastId,lastLink;
    if(lastId==look.id&&lastLink==look.wardrobe_link)return;
    lastId=look.id;lastLink=look.wardrobe_link;
    GW2API::FetchSkinDetailsAsync(FashionSkinIds(w));
}
static std::string FashionWeightFromSkins(const AlterEgo::DecodedWardrobeLink& w) {
    bool hasArmor = false, unknown = false;
    std::string weight;
    for (const auto id : {w.helm_skin,w.shoulders_skin,w.chest_skin,w.gloves_skin,w.leggings_skin,w.boots_skin}) {
        if (!id) continue;
        hasArmor = true;
        const auto skin = AlterEgo::GW2API::GetSkinInfo(id);
        if (!skin || skin->weight_class.empty()) { unknown = true; continue; }
        const auto& candidate = skin->weight_class;
        if (candidate == "Clothing") continue;
        if (candidate != "Light" && candidate != "Medium" && candidate != "Heavy") continue;
        if (!weight.empty() && candidate != weight) return "Unknown";
        weight = candidate;
    }
    if (!hasArmor) return "Any";
    if (unknown) return "Unknown";
    return weight.empty() ? "Any" : weight;
}

bool Controller::StartFashionEdit(const AlterEgo::Fashion::Look& look, int index) {
    if(index<0)dialogFocus_.Request();
    // Never replace an existing draft without the shared editor coordinator.
    if(view.dialog){
        const bool same=editing_==(index>=0)&&draft_.id==look.id&&draft_.wardrobe_link==look.wardrobe_link;
        if(!same)error_="Save or cancel the current Fashion draft first.";
        return same;
    }
    if(context_.libraryEditing()||context_.otherEditorOpen()){
        if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");return false;
    }
    editBaseline_=index>=0&&index<(int)library_.looks.size()?library_.looks[index]:look;
    draft_ = look;
    editing_=index>=0;
    snprintf(name_, sizeof(name_), "%s", look.name.c_str());
    snprintf(notes_, sizeof(notes_), "%s", look.notes.c_str());
    std::string names;
    for (const auto& n : look.characters) {
        if (!names.empty()) names += ", ";
        names += n;
    }
    snprintf(characterNames_, sizeof(characterNames_), "%s", names.c_str());
    weightIndex_ = 0;
    for (int i = 0; i < IM_ARRAYSIZE(kFashionWeights); ++i)
        if (look.weight == kFashionWeights[i]) weightIndex_ = i;
    error_.clear();appearanceError_.clear();pickerSlot_=nullptr;pickerKey_.clear();
    appearanceChoices_.clear();pickerDyes_.clear();outfitChoices_.reset();
    includeLocked_=true;formBaseline_=FashionFormSnapshot();
    if(editing_){
        view.selectedId=editBaseline_.id;
        context_.navigateCollection(1);
        AlterEgo::DecodedWardrobeLink w{};
        if(AlterEgo::Fashion::DecodeValid(draft_.wardrobe_link,w))DemandSavedFashionAppearance(draft_,w);
    }
    view.dialog = true;
    return true;
}

bool Controller::StartFashionImport(const std::string& input, const std::string& title) {
    AlterEgo::DecodedWardrobeLink w{};
    if (!AlterEgo::Fashion::DecodeValid(input, w)) return false;
    AlterEgo::Fashion::Look look;
    look.name = title.empty() ? "Imported Wardrobe" : title;
    look.wardrobe_link = AlterEgo::ChatLink::EncodeWardrobe(w);
    look.complete = true;
    look.origin = "wardrobe_link";
    look.weight = FashionWeightFromSkins(w);
    AlterEgo::GW2API::FetchSkinDetailsAsync(FashionSkinIds(w));
    return StartFashionEdit(look);
}

// Capture only on explicit Save, using the chosen equipment tab. The saved
// Fashion editor remains available for notes, associations and armor weight.
bool Controller::CaptureLiveFashion(const AlterEgo::Character& ch,int tab,
    const std::string& name,AlterEgo::Fashion::Look& look) {
    using namespace AlterEgo;
    const std::string link=context_.wardrobeLink(ch,tab);
    const auto address=context_.characterAddress(ch);
    if(!address||!Fashion::MakeLiveLook(link,name,ch.name,tab,look))return false;
    look.source_identity=CharacterIdentity::CaptureProvenance(*address);
    look.characters.clear(); // legacy labels are not live associations
    if(!Fashion::AssociateVerified(look,*look.source_identity))return false;
    DecodedWardrobeLink w{};
    if(!Fashion::DecodeValid(look.wardrobe_link,w))return false;
    look.weight=FashionWeightFromSkins(w);
    if(look.weight=="Unknown") {
        const auto& p=ch.profession;
        if(p=="Elementalist"||p=="Mesmer"||p=="Necromancer")look.weight="Light";
        else if(p=="Engineer"||p=="Ranger"||p=="Thief")look.weight="Medium";
        else if(p=="Guardian"||p=="Warrior"||p=="Revenant")look.weight="Heavy";
    }
    GW2API::FetchSkinDetailsAsync(FashionSkinIds(w));
    return true;
}

bool Controller::SelectExistingFashion(int index,const AlterEgo::Fashion::Look& captured) {
    if(index<0||index>=static_cast<int>(library_.looks.size()))return false;
    auto existing=library_.looks[index];
    // Reuse the appearance, not its source provenance. Add explicitly
    // captured/selected identities without rewriting the original source.
    for(const auto& p:captured.associations)AlterEgo::Fashion::AssociateVerified(existing,p);
    for(const auto& label:captured.characters)AlterEgo::Fashion::Associate(existing,label);
    if(AlterEgo::Fashion::ToJson(existing)!=AlterEgo::Fashion::ToJson(library_.looks[index])&&
       !library_.UpdateDraft(library_.looks[index],existing))return false;
    view.selectedId=existing.id;
    context_.navigateCollection(1);
    return true;
}

bool Controller::SaveNewFashion(const AlterEgo::Fashion::Look& look) {
    const int index=library_.Add(look);
    if(index<0)return false;
    view.selectedId=library_.looks[index].id;
    context_.navigateCollection(1);
    if(APIDefs)APIDefs->GUI_SendAlert("Fashion saved.");
    return true;
}

// The same profession-aware character row and account-qualified ordering as
// Compare/Inventory. An association is an explicit selection, not a filter.
void Controller::RenderFashionAssociations(AlterEgo::Fashion::Look& draft){
    using namespace AlterEgo;
    ImGui::TextUnformatted("Verified characters");
    const auto preview=draft.associations.empty()?std::string("None"):
        std::to_string(draft.associations.size())+" associated";
    ImGui::SetNextItemWidth(-1);
    if(RenderThemedCombo("##fashion_verified_characters",preview.c_str())){
        std::map<CharacterOrder::Key,CharacterIdentity::Address> candidates;
        std::map<std::string,std::string> accountLabels;
        std::set<CharacterOrder::Key> keys;
        const auto linked=NativeAccounts::Linked();
        for(const auto& account:linked){
            accountLabels.emplace(account.id,account.label.empty()?account.name:account.label);
            for(const auto& [name,b]:account.bindings){
                CharacterIdentity::Address address{account.id,name,b,account.generation};
                const auto source=CharacterIdentity::CaptureProvenance(address);
                const auto unique=context_.resolveSource(source);
                if(!unique||!CharacterIdentity::SameAddress(*unique,address))continue;
                const CharacterOrder::Key key{account.id,name};keys.insert(key);candidates.emplace(key,address);
            }
        }
        for(const auto& key:OrderedCharacterKeys(keys)){
            const auto& address=candidates.at(key);
            const auto source=CharacterIdentity::CaptureProvenance(address);
            const auto it=std::find_if(draft.associations.begin(),draft.associations.end(),
                [&](const auto& p){return p.SameEvidence(source);});
            const bool selected=it!=draft.associations.end();
            ImGui::PushID(address.account.c_str());ImGui::PushID(std::to_string(address.binding.id).c_str());
            const auto prefix=linked.size()>1?accountLabels.at(address.account)+" / ":std::string{};
            if(context_.selectCharacterEntry("##association",selected,address.binding.evidence.profession,address.name,
                prefix.empty()?nullptr:prefix.c_str(),ImGuiSelectableFlags_DontClosePopups,address.account)){
                if(selected)draft.associations.erase(it);
                else Fashion::AssociateVerified(draft,source);
            }
            ImGui::PopID();ImGui::PopID();
        }
        // Archived or ambiguous associations remain removable. Their labels
        // cannot create a new association through the current roster.
        for(size_t i=0;i<draft.associations.size();){
            const auto& p=draft.associations[i];
            if(context_.resolveSource(p)){++i;continue;}
            ImGui::PushID(static_cast<int>(i));
            const bool remove=ImGui::Selectable((p.name+" (unavailable)###unresolved_association").c_str(),true,ImGuiSelectableFlags_DontClosePopups);
            ImGui::PopID();
            if(remove)draft.associations.erase(draft.associations.begin()+i);else ++i;
        }
        ImGui::EndCombo();
    }
}
std::vector<std::string> Controller::CurrentFashionNames(const AlterEgo::Fashion::Look& look){
    std::vector<std::string> names;
    for(const auto& p:look.associations)if(const auto a=context_.resolveSource(p))names.push_back(a->name);
    if(look.source_identity)if(const auto a=context_.resolveSource(*look.source_identity))names.push_back(a->name);
    return names;
}
static void RenderFashionAppearance(const AlterEgo::DecodedWardrobeLink& w);
void Controller::RenderFashionDialog() {
    if (!view.dialog||editing_) return;
    // Measure the ordinary collapsed form, not a uniformly scaled
    // workspace. Optional expansion can scroll; a user resize is retained.
    namespace UI=AlterEgo::UI;
    const auto& style=ImGui::GetStyle();
    const float font=ImGui::GetFontSize(),line=ImGui::GetTextLineHeight();
    const float frame=ImGui::GetFrameHeight(),gap=style.ItemSpacing.y;
    const float width=std::min(std::max(440.f,font*26.f),std::max(1.f,ImGui::GetIO().DisplaySize.x-24.f));
    const float inner=std::max(1.f,width-2.f*style.WindowPadding.x-2.f*style.WindowBorderSize);
    const int duplicate = !editing_ ? library_.FindExact(draft_.wardrobe_link) : -1;
    const char* saveLabel=duplicate>=0?"Save Separate Copy":"Save";
    float height=frame+2.f*(style.WindowPadding.y+style.WindowBorderSize)+
        3.f*line+3.f*frame+UI::MultilineHeight(60.f,3)+7.f*gap;
    if(!draft_.complete)height+=ImGui::CalcTextSize("Equipment capture may omit outfit and visibility settings.",nullptr,false,inner).y+gap;
    if(duplicate>=0){
        const auto message="Same appearance saved as '"+library_.looks[duplicate].name+"'.";
        height+=ImGui::CalcTextSize(message.c_str(),nullptr,false,inner).y+gap+UI::ActionButtonHeight()+gap;
    }
    height+=UI::ActionFooterReserveForWidth(inner,saveLabel,"Cancel",false,error_.c_str());
    UI::InitialEditorSize(ImVec2(width,height),ImVec2(std::max(280.f,font*15.f),frame*5.f));
    dialogFocus_.ApplyBeforeBegin();
    bool windowOpen=true;
    if (!AlterEgo::UI::BeginEditorWindow("Save Fashion##ae_fashion", &windowOpen)) {
        ImGui::End();
        return;
    }
    RenderFashionForm(false,windowOpen);
    ImGui::End();
}
void Controller::RenderFashionForm(bool inlineEdit,bool windowOpen){
    namespace UI=AlterEgo::UI;
    const float font=ImGui::GetFontSize();
    const int duplicate=!editing_?library_.FindExact(draft_.wardrobe_link):-1;
    const char* saveLabel=duplicate>=0?"Save Separate Copy":"Save";
    const int current=editing_?AlterEgo::RecordSelection::ById(library_.looks,editBaseline_.id):-1;
    const bool stale=editing_&&(current<0||AlterEgo::Fashion::ToJson(library_.looks[current])!=AlterEgo::Fashion::ToJson(editBaseline_));
    const char* footerError=stale?"Saved Fashion changed. Cancel and reopen.":error_.c_str();
    const auto named=[&]{return std::string(name_).find_first_not_of(" \t\r\n")!=std::string::npos;};
    const auto ready=[&]{return EditorLifecycle::CanSave(named()&&!stale,Dirty(),!editing_);};
    const auto actions=[&]{return UI::SaveCancel("fashion_edit",ready(),saveLabel,
        stale?"Saved Fashion changed. Cancel and reopen.":!named()?"Enter a name.":"No changes to save.",
        false,inlineEdit?footerError:error_.c_str());};
    UI::EditAction action{};
    // The inline and import forms share the same working fields and commit.
    ImGui::TextUnformatted("Name");
    ImGui::SetNextItemWidth(-1);
    AlterEgo::UI::InputTextWithHint("##fashion_name", "Fashion Template Name",
                             name_, sizeof(name_));
    if(inlineEdit){
        ImGui::TextDisabled("%s | Editing",draft_.complete?"Wardrobe Template":"Equipment-derived (partial)");
        action=actions();
        ImGui::Separator();
        UI::BeginChild("##fashion_form_scroll",ImVec2(0,0),false);
    }
    ImGui::TextUnformatted("Armor weight");
    ImGui::SetNextItemWidth(std::min(font*12.f,std::max(1.f,ImGui::GetContentRegionAvail().x)));
    AlterEgo::UI::Combo("##fashion_weight", &weightIndex_, kFashionWeights, IM_ARRAYSIZE(kFashionWeights));
    ImGui::TextUnformatted("Notes");
    AlterEgo::UI::InputTextMultiline("##fashion_notes", notes_, sizeof(notes_), ImVec2(-1, AlterEgo::UI::MultilineHeight(60.f,3)));
    if (ImGui::CollapsingHeader("Associated characters")) {
        RenderFashionAssociations(draft_);
        AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Optional text labels (not verified character links).");
        ImGui::SetNextItemWidth(-1);
        AlterEgo::UI::InputText("##fashion_chars", characterNames_, sizeof(characterNames_));
    }
    if (!draft_.complete)
        AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Equipment capture may omit outfit and visibility settings.");
    if (duplicate >= 0) {
        ImGui::TextWrapped("Same appearance saved as '%s'.", library_.looks[duplicate].name.c_str());
        if (RenderActionButton("Select Existing")) {
            if(SelectExistingFashion(duplicate,draft_))
                view.dialog=false;
            else error_="Could not save character association.";
        }
        ImGui::SameLine();
    }
    if(inlineEdit){
        if(!draft_.source_character.empty())ImGui::TextDisabled("Original: %s, equipment %d",draft_.source_character.c_str(),draft_.source_tab);
        AlterEgo::DecodedWardrobeLink w{};
        if(AlterEgo::Fashion::DecodeValid(draft_.wardrobe_link,w)){
            ImGui::Separator();
            RenderAppearanceEditor(w);
            const auto nextLink=ChatLink::EncodeWardrobe(w);
            if(nextLink!=draft_.wardrobe_link)draft_.wardrobe_link=nextLink;
        }
        ImGui::EndChild();
    }
    // Shared standard-height action buttons, consistent with the existing
    // Save to Library dialog. Keep the duplicate action explicit.
    const bool dirty=FashionFormSnapshot()!=formBaseline_;
    if(!inlineEdit)action=actions();
    if(action==AlterEgo::UI::EditAction::Save&&ready()) {
        AlterEgo::Fashion::Look next = draft_;
        next.name = name_;
        next.notes = notes_;
        next.weight = kFashionWeights[weightIndex_];
        next.characters.clear();
        std::stringstream names(characterNames_);
        std::string n;
        while (std::getline(names, n, ',')) {
            auto first = n.find_first_not_of(" \t");
            if (first == std::string::npos) continue;
            auto last = n.find_last_not_of(" \t");
            AlterEgo::Fashion::Associate(next, n.substr(first, last-first+1));
        }
        bool ok = false;
        if (editing_) {
            ok = library_.UpdateDraft(editBaseline_,next);
            if(ok)view.selectedId=editBaseline_.id;
        } else {
            int added = library_.Add(std::move(next));
            ok = added >= 0;
            if(ok)view.selectedId=library_.looks[added].id;
        }
        if (ok) {
            context_.navigateCollection(1);
            view.dialog = false;
            if (APIDefs) APIDefs->GUI_SendAlert("Fashion saved.");
        } else error_ = library_.error.empty()?"Could not save. Check the name and library file permissions.":library_.error;
    }
    if(view.dialog&&AlterEgo::UI::DiscardRequested("Discard Fashion changes?",
        !windowOpen||action==AlterEgo::UI::EditAction::Cancel||
        ((!inlineEdit||ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows))&&UI::EditorEscape()),dirty))view.dialog=false;
}

// Shared saved/draft swatches; keep exact material rendering and dye identity.
static ImVec4 FashionDyeColor(const std::shared_ptr<const DyeColor>& dye,const std::string& material){
    int r=dye?dye->r:65,g=dye?dye->g:65,b=dye?dye->b:65;
    if(dye&&material=="cloth"){r=dye->cloth_r;g=dye->cloth_g;b=dye->cloth_b;}
    else if(dye&&material=="leather"){r=dye->leather_r;g=dye->leather_g;b=dye->leather_b;}
    else if(dye&&material=="metal"){r=dye->metal_r;g=dye->metal_g;b=dye->metal_b;}
    return ImVec4(r/255.f,g/255.f,b/255.f,1.f);
}
static bool FashionSwatch(const char* label,int id,const std::string& material,
    const std::function<void()>& menu={}){
    const auto dye=id>1?GW2API::GetDyeColor(id):nullptr;
    const bool clicked=ImGui::ColorButton(label,FashionDyeColor(dye,material),
        ImGuiColorEditFlags_NoDragDrop|ImGuiColorEditFlags_NoTooltip,ImVec2(17,17));
    const bool hovered=ImGui::IsItemHovered();
    if(menu)UI::EntityContext("##fashion_dye_menu",menu);
    if(hovered){
        const auto name=TooltipCore::DyeName(id,dye?dye->name:std::string{});
        UI::Hint((name.empty()?"Dye #"+std::to_string(id):name).c_str());
    }
    return clicked;
}
static bool IsOutfit(const Edit::Slot& slot){return std::string(slot.category)=="Outfit";}
static std::string DyeMaterial(const Edit::Slot& slot,const std::shared_ptr<const SkinInfo>& skin,int position){
    if(IsOutfit(slot))return "cloth";
    return skin&&position>=0&&position<(int)skin->dye_slot_materials.size()?skin->dye_slot_materials[position]:std::string{};
}
static int DyeChannel(const Edit::Slot& slot,const std::shared_ptr<const SkinInfo>& skin,int position){
    if(IsOutfit(slot))return 1; // four template positions; not verified outfit geometry
    return skin?Edit::Channel(skin->dye_slot_count,skin->dye_slot_materials,position):-1;
}
static std::shared_ptr<const SkinInfo> DyeSkin(const Edit::Slot& slot,const DecodedWardrobeLink& w){
    return IsOutfit(slot)?nullptr:GW2API::GetSkinInfo(w.*slot.skin);
}
using AppearanceAction=std::function<void(const Edit::Slot&,int,bool)>;
using AppearanceMenu=std::function<void(const Edit::Slot&,int)>;
using OutfitName=std::function<std::string(uint32_t)>;
static void RenderFashionSlot(const Edit::Slot& slot,const DecodedWardrobeLink& w,
    const AppearanceAction& select={},const AppearanceMenu& menu={},const OutfitName& outfitName={}){
    const bool outfit=IsOutfit(slot);
    const auto id=w.*slot.skin;
    if(outfit&&!id&&!select)return;
    ImGui::PushID(slot.label);
    ImGui::TextUnformatted(slot.label);
    ImGui::SameLine(126);
    const auto skin=id&&!outfit?GW2API::GetSkinInfo(id):nullptr;
    const auto cached=id&&!outfit&&!skin?Skinventory::SkinCache::GetSkin(id):std::optional<Skinventory::SkinInfo>{};
    std::string name=outfit?(outfitName?outfitName(id):std::string{}):skin?skin->name:cached?cached->name:std::string{};
    const auto knownName=name;
    const auto icon=skin?skin->icon_url:cached?cached->icon_url:std::string{};
    const auto context=[&]{
        if(id){if(outfit)CopyEntityChatLink(LINK_OUTFIT,id);else CopyEntityMenu(knownName,LINK_SKIN,id);}
        if(menu)menu(slot,-1);
    };
    bool clicked=false;
    if(!icon.empty()){
        const auto* tex=IconManager::GetOrRequestIcon(ArtworkRequest::SkinKey(id),icon);
        if(tex&&tex->Resource){
            ImGui::Image(tex->Resource,ImVec2(22,22));clicked=select&&ImGui::IsItemClicked();
            UI::EntityContext("##fashion_skin_icon",context);ImGui::SameLine();
        }
    }
    if(name.empty())name=id?(outfit?"Outfit #":"Skin #")+std::to_string(id):"(none)";
    if(select)clicked=UI::SelectableOption((name+"##fashion_skin_name").c_str())||clicked;
    else if(!id)ImGui::TextDisabled("(none)");
    else ImGui::TextUnformatted(name.c_str());
    if(id||menu)UI::EntityContext("##fashion_skin_name_menu",context);
    if(select)select(slot,-1,clicked);
    // A context-menu replacement changes the draft immediately. Do not
    // render old-channel hit targets against the new slot in this frame.
    if(slot.dyes&&id==w.*slot.skin&&(!select||id)){
        bool displayed=false;ImGui::Indent(126);
        for(int i=0;i<4;++i){
            const auto channel=DyeChannel(slot,skin,i);
            const int dye=(w.*slot.dyes)[i];
            if(channel==0||(!dye&&channel<0))continue;
            if(displayed)ImGui::SameLine(0,4);
            displayed=true;ImGui::PushID(i);
            const bool hit=FashionSwatch("##fashion_dye",dye,DyeMaterial(slot,skin,i),
                menu?std::function<void()>([&]{menu(slot,i);}):std::function<void()>{});
            if(select)select(slot,i,hit&&channel==1);
            ImGui::PopID();
        }
        ImGui::Unindent(126);
        if(select&&outfit)ImGui::TextDisabled("Outfit template dye positions; channel layout unverified");
        else if(select&&(!skin||skin->dye_slot_count<0))ImGui::TextDisabled("Dye channels not yet verified");
    }
    ImGui::PopID();
}
static void RenderAppearance(const DecodedWardrobeLink& w,const AppearanceAction& select={},
    const AppearanceMenu& menu={},const OutfitName& outfitName={}){
    const auto draw=[&](size_t i){RenderFashionSlot(Edit::Slots[i],w,select,menu,outfitName);};
    ImGui::TextDisabled("Armor, back and outfit");for(size_t i=0;i<8;++i)draw(i);
    ImGui::Spacing();ImGui::TextDisabled("Weapons");for(size_t i=8;i<12;++i)draw(i);
    if(ImGui::TreeNode("Underwater / visibility")){
        for(size_t i=12;i<15;++i)draw(i);
        ImGui::Text("Visibility: 0x%04X",w.visibility_flags);ImGui::TreePop();
    }
}
static void RenderFashionAppearance(const DecodedWardrobeLink& w){RenderAppearance(w);}

void Controller::LoadOutfitChoices(){
    outfitChoices_=std::make_shared<OutfitPickerData>();
    const auto target=outfitChoices_;const auto root=GW2API::GetDataDirectory();
    Background::Workers().Launch([target,root]{
        Background::Checkpoint();
        const auto catalog=AdditionalCatalog::ReadCached(root,"outfits");
        std::vector<OutfitPickerData::Row> rows;
        for(const auto& def:catalog.definitions){
            Background::Checkpoint();
            const auto row=AdditionalCatalog::Decode("outfits",def);
            const auto id=row.at("id").get<uint32_t>();const auto name=row.at("name").get<std::string>();
            if(Edit::WireId(id)&&!name.empty())rows.push_back({id,name});
        }
        target->rows=std::move(rows);target->status.store(1);
    },[target]{target->status.store(2);});
}
static std::string CurrentWeaponType(const Edit::Slot& slot,const DecodedWardrobeLink& w){
    if(std::string(slot.category)!="Weapon")return {};
    const auto current=Skinventory::SkinCache::GetSkin(w.*slot.skin);
    return current?current->subtype:std::string{};
}
static bool TwoHanded(const std::string& type){
    const auto family=EquipmentChoice::CanonicalWeaponType(type);
    for(const auto& p:EquipmentChoice::PhysicalWeaponTypes)if(family==p.name)return p.twoHanded;
    return false;
}
static bool MainHandBlocks(const Edit::Slot& slot,const DecodedWardrobeLink& w){
    if(&slot!=&Edit::Slots[9] && &slot!=&Edit::Slots[11])return false;
    const auto main=Skinventory::SkinCache::GetSkin(&slot==&Edit::Slots[9]?w.weapon_a_main:w.weapon_b_main);
    return main&&TwoHanded(main->subtype);
}
static bool ValidSkinChoice(const Edit::Slot& slot,const DecodedWardrobeLink& w,
    const Skinventory::SkinInfo& skin,const std::string& weight,const std::string& weapon,bool blocked){
    if(!Edit::WireId(skin.id)||!Edit::Compatible(slot,skin.type,skin.subtype,skin.weight_class,weight,weapon))return false;
    if(skin.type!="Weapon")return true;
    // Do not silently displace a different slot's recorded appearance.
    if(&slot==&Edit::Slots[8]&&w.weapon_a_off&&TwoHanded(skin.subtype))return false;
    if(&slot==&Edit::Slots[10]&&w.weapon_b_off&&TwoHanded(skin.subtype))return false;
    return !blocked;
}
bool Controller::ApplyAppearanceSkin(DecodedWardrobeLink& w,const Edit::Slot& slot,uint32_t id){
    if(id==w.*slot.skin){appearanceError_.clear();return true;}
    const bool outfit=IsOutfit(slot);
    if(id&&outfit){
        if(!outfitChoices_||outfitChoices_->status.load()!=1||
            std::none_of(outfitChoices_->rows.begin(),outfitChoices_->rows.end(),[&](const auto& row){return row.id==id;})){
            appearanceError_="Outfit is not in the local catalogue. Open the outfit selector first.";return false;
        }
    }else if(id){
        const auto candidate=Skinventory::SkinCache::GetSkin(id);
        if(!candidate||!ValidSkinChoice(slot,w,*candidate,kFashionWeights[weightIndex_],CurrentWeaponType(slot,w),MainHandBlocks(slot,w))){
            appearanceError_="Skin is missing or incompatible with this slot, armor weight or weapon family.";return false;
        }
    }
    if(id&&!Edit::WireId(id))return false;
    const auto detail=id&&!outfit?GW2API::GetSkinInfo(id):nullptr;
    Edit::SetSkin(w,slot,id,detail?detail->dye_slot_count:-1,detail?detail->dye_slot_materials:std::vector<std::string>{});
    if(id&&!outfit&&!detail)GW2API::FetchSkinDetailsAsync({id});
    appearanceError_.clear();return true;
}
static const CollectionCompletion::Identities* AppearanceOwnership(
    const NativeAccounts::InventorySource::ReadModel& model,const std::string& account,const char* field){
    if(account.empty()||model.blockedCredentials.count(account))return nullptr;
    if(std::none_of(model.accounts.begin(),model.accounts.end(),[&](const auto& a){return a.id==account&&a.permissions.count("unlocks");}))return nullptr;
    const auto a=model.inventory.appearanceUnlocks.find(account);
    if(a==model.inventory.appearanceUnlocks.end())return nullptr;
    const auto f=a->second.find(field);
    return f==a->second.end()?nullptr:&f->second;
}
void Controller::RenderAppearancePicker(DecodedWardrobeLink& w){
    if(!ImGui::IsPopupOpen("##fashion_appearance_picker"))return;
    if(!pickerSlot_){
        if(UI::BeginContainedPopup("##fashion_appearance_picker")){ImGui::CloseCurrentPopup();ImGui::EndPopup();}
        return;
    }
    const auto& slot=*pickerSlot_;
    const bool dye=pickerDye_>=0,outfit=!dye&&IsOutfit(slot);
    const char* hint=dye?"Search dyes...":outfit?"Search outfits, ID or link...":"Search skins, ID or link...";
    float contentWidth=std::max(UI::PickerSearchWidth(hint),UI::CompactButtonWidth("Include locked"));
    if(dye)contentWidth=std::max(contentWidth,UI::ActionPairWidth("Clear","Dye Remover"));
    for(const auto& row:appearanceChoices_)
        contentWidth=std::max(contentWidth,UI::CatalogRowIntrinsicWidth(row.name+(dye&&row.ownership==0?" (Locked)":""),16.f));
    pickerWidth_=std::max(pickerWidth_,contentWidth);
    UI::SetPickerContentWidth(pickerWidth_,appearanceChoices_.size()>UI::DefaultPickerRows);
    if(!UI::BeginContainedPopup("##fashion_appearance_picker"))return;
    const float width=std::max(1.f,ImGui::GetContentRegionAvail().x);
    UI::SearchField("##appearance_search",hint,appearanceSearch_,width);
    const auto inventory=NativeAccounts::InventorySource::Read();
    const auto account=GetEffectiveAccountName();
    const auto* unlocked=(dye||outfit)&&inventory?AppearanceOwnership(*inventory,account,dye?"dyes":"outfits"):nullptr;
    const auto* skins=!dye&&!outfit?&SkinBrowserPresentation::GetSkinBrowserData():nullptr;
    const bool known=skins?skins->hasOwnership&&Skinventory::OwnedSkins::HasDataForAccount(account):unlocked!=nullptr;
    if(known)ImGui::Checkbox("Include locked",&includeLocked_);
    const auto apply=[&](uint32_t id){
        if(dye){
            if(!(w.*slot.skin)||DyeChannel(slot,DyeSkin(slot,w),pickerDye_)!=1||(id>1&&(!Edit::WireId(id)||!GW2API::GetDyeColor((int)id))))return false;
            Edit::SetDye(w,slot,pickerDye_,id,true);return true;
        }
        return ApplyAppearanceSkin(w,slot,id);
    };
    if(RenderActionButton("Clear")&&apply(0))ImGui::CloseCurrentPopup();
    if(dye){
        ImGui::SameLine();
        if(RenderActionButton("Dye Remover")&&apply(1))ImGui::CloseCurrentPopup();
    }
    const int outfitStatus=outfit&&outfitChoices_?outfitChoices_->status.load():0;
    if(outfit&&outfitStatus!=1){
        ImGui::TextDisabled(outfitStatus==0?"Reading local outfit catalogue...":"Local outfit catalogue unavailable.");
        if(outfitStatus==2&&RenderActionButton("Retry"))LoadOutfitChoices();
    }
    const auto weapon=CurrentWeaponType(slot,w);
    const bool blocked=MainHandBlocks(slot,w);
    const std::string key=appearanceSearch_+"\n"+account+"\n"+kFashionWeights[weightIndex_]+"\n"+weapon+"\n"+
        std::to_string(known)+std::to_string(includeLocked_)+std::to_string(outfitStatus)+std::to_string(blocked)+
        (skins?std::to_string(skins->catalog)+":"+std::to_string(skins->ownership):std::string{});
    if(key!=pickerKey_||pickerOwnership_.lock()!=inventory){
        pickerKey_=key;pickerOwnership_=inventory;appearanceChoices_.clear();
        const auto words=Search::Words(appearanceSearch_);
        const bool link=appearanceSearch_.find("[&")!=std::string::npos;
        const auto exact=Edit::LinkIdentity(appearanceSearch_,outfit?LINK_OUTFIT:LINK_SKIN);
        const auto add=[&](uint32_t id,const std::string& name,const std::string& icon,const std::string& rarity,bool owned){
            if(!Edit::WireId(id)||name.empty()||(known&&!includeLocked_&&!owned))return;
            if(link?(!exact||dye||*exact!=id):!Search::MatchesId(name,id,words))return;
            appearanceChoices_.push_back({id,name,icon,rarity,known?int(owned):-1});
        };
        if(skins)for(const auto& row:skins->rows){
            if(ValidSkinChoice(slot,w,row,kFashionWeights[weightIndex_],weapon,blocked))
                add(row.id,row.name,row.icon_url,row.rarity,known&&skins->owned.count(row.id));
        }else if(dye)for(const auto& row:pickerDyes_){
            if(row->id>1)add((uint32_t)row->id,row->name,{}, {},known&&unlocked->count(std::to_string(row->id)));
        }else if(outfit&&outfitStatus==1)for(const auto& row:outfitChoices_->rows){
            add(row.id,row.name,{}, {},known&&unlocked->count(std::to_string(row.id)));
        }
        std::sort(appearanceChoices_.begin(),appearanceChoices_.end(),[](const auto& a,const auto& b){
            if(a.ownership!=b.ownership)return a.ownership>b.ownership;
            return a.name==b.name?a.id<b.id:a.name<b.name;
        });
    }
    const float pitch=dye?std::max(17.f,ImGui::GetTextLineHeight())+ImGui::GetStyle().ItemSpacing.y:UI::CatalogRowHeight();
    UI::BeginChild("##appearance_choices",ImVec2(width,UI::PickerResultsHeight(appearanceChoices_.size(),pitch,UI::ActionButtonHeight()+(appearanceError_.empty()?0.f:ImGui::GetTextLineHeightWithSpacing()))),true);
    if(appearanceChoices_.empty())ImGui::TextDisabled("No compatible local matches.");
    const auto selected=dye?(w.*slot.dyes)[pickerDye_]:w.*slot.skin;
    if(dye){
        const auto material=DyeMaterial(slot,DyeSkin(slot,w),pickerDye_);
        const float gap=ImGui::GetStyle().ItemSpacing.y;
        UI::CatalogLines((int)appearanceChoices_.size(),std::max(17.f,ImGui::GetTextLineHeight())+gap,gap,[&](int index){
            const auto& row=appearanceChoices_[index];
            ImGui::PushID((int)row.id);
            const bool hit=FashionSwatch("##candidate_dye",(int)row.id,material);ImGui::SameLine();
            const auto label=row.name+(row.ownership==0?" (Locked)":"");
            if((UI::SelectableOption(label.c_str(),selected==row.id)||hit)&&apply(row.id))ImGui::CloseCurrentPopup();
            ImGui::PopID();
        });
    }else UI::CatalogRows((int)appearanceChoices_.size(),[&](int index){
        const auto& row=appearanceChoices_[index];ImGui::PushID((int)row.id);
        const auto hit=UI::CatalogRow(index,selected==row.id,outfit?0:ArtworkRequest::SkinKey(row.id),
            outfit?std::string{}:row.icon,row.name,row.rarity,{},row.ownership==0,row.ownership,
            [&]{UI::Hint(row.name.c_str());},16.f,outfit);
        if(hit.clicked&&apply(row.id))ImGui::CloseCurrentPopup();
        ImGui::PopID();
    });
    ImGui::EndChild();
    if(!appearanceError_.empty())ImGui::TextWrapped("%s",appearanceError_.c_str());
    UI::EndSelectionPopup();
}
void Controller::RenderAppearanceEditor(DecodedWardrobeLink& w){
    ImGui::TextWrapped("Select a skin or dye swatch to change it; right-click for clipboard actions.");
    if(UI::NativePreviewButton(context_.canPreview(),"##fashion_draft"))context_.preview(ChatLink::EncodeWardrobe(w));
    bool open=false;
    ImRect anchor;
    const auto choose=[&](const Edit::Slot& slot,int pos,bool clicked){
        if(!clicked)return;
        pickerSlot_=&slot;pickerDye_=pos;appearanceSearch_.clear();appearanceError_.clear();pickerKey_.clear();
        appearanceChoices_.clear();pickerWidth_=0.f;anchor=UI::ContextLaunchAnchor();
        if(pos>=0)pickerDyes_=GW2API::GetDyeCatalogSnapshot();
        else if(IsOutfit(slot))LoadOutfitChoices();
        open=true;
    };
    const auto menu=[&](const Edit::Slot& slot,int pos){
        if(pos>=0){
            const auto value=(w.*slot.dyes)[pos];
            const bool supported=(w.*slot.skin)&&DyeChannel(slot,DyeSkin(slot,w),pos)==1;
            const bool paste=supported&&copiedDye_&&(*copiedDye_<=1||GW2API::GetDyeColor(*copiedDye_));
            UI::RenderFieldConfigurationMenu(false,value!=0,paste,supported&&value!=0,
                [&]{copiedDye_=value;},[&]{Edit::SetDye(w,slot,pos,*copiedDye_,true);},[]{},
                [&]{Edit::SetDye(w,slot,pos,0,true);});
        }else{
            if(UI::MenuAction("Paste Chat Link",UI::MenuIcon::Paste)){
                const char* text=ImGui::GetClipboardText();size_t n=0;
                if(text)while(n<4096&&text[n])++n;
                const auto id=text&&n>0&&n<4096?Edit::LinkIdentity(std::string(text,n),IsOutfit(slot)?LINK_OUTFIT:LINK_SKIN):std::nullopt;
                if(id&&IsOutfit(slot)&&(!outfitChoices_||outfitChoices_->status.load()!=1)){
                    choose(slot,-1,true);appearanceSearch_=std::string(text,n);
                }else if(id)ApplyAppearanceSkin(w,slot,*id);
                else appearanceError_="Clipboard does not contain a valid chat link for this slot.";
            }
            if(UI::MenuAction("Clear Skin",UI::MenuIcon::Clear,(w.*slot.skin)!=0))ApplyAppearanceSkin(w,slot,0);
        }
    };
    const auto outfitName=[&](uint32_t id)->std::string{
        if(outfitChoices_&&outfitChoices_->status.load()==1)
            for(const auto& row:outfitChoices_->rows)if(row.id==id)return row.name;
        return {};
    };
    RenderAppearance(w,choose,menu,outfitName);
    if(open)UI::OpenContainedPopup("##fashion_appearance_picker",anchor);
    RenderAppearancePicker(w);
    if(!appearanceError_.empty())ImGui::TextWrapped("%s",appearanceError_.c_str());
}

// Shared actions for the detail toolbar and the list context menu.
void Controller::CopyFashionWardrobeLink(const AlterEgo::Fashion::Look& look) {
    CopyToClipboard(look.wardrobe_link);
    if (APIDefs) APIDefs->GUI_SendAlert("Chat link copied.");
}

void Controller::RenderFashionClipboardActions(const AlterEgo::Fashion::Look& look){
    CopyNameMenuItem(look.name);
    if(!look.wardrobe_link.empty()&&AlterEgo::UI::MenuAction("Copy Chat Link",AlterEgo::UI::MenuIcon::Link))
        CopyFashionWardrobeLink(look);
}

static bool ReadFashionUsers(const std::string& id,std::map<std::string,std::string>& users){
    nlohmann::json snapshot;AlterEgo::Composable::Document doc;std::string error;
    if(!AlterEgo::GW2API::GetComposableLoadouts(snapshot)||!AlterEgo::Composable::FromJson(snapshot,doc,error))return false;
    users=AlterEgo::Composable::FashionUsers(doc,id);return true;
}
void Controller::RequestFashionDelete(const AlterEgo::Fashion::Look& look){
    if(!ReadFashionUsers(look.id,deleteUsers_)){
        if(APIDefs)APIDefs->GUI_SendAlert("Loadout references unavailable; cannot review deletion.");
        return;
    }
    deleteTarget_=look;deletePending_=true;deleteError_.clear();
}
void Controller::RunFashionAction(FashionAction action,const AlterEgo::Fashion::Look& look){
    if(action==FashionAction::Copy){CopyFashionWardrobeLink(look);return;}
    if(action==FashionAction::Preview){context_.preview(look.wardrobe_link);return;}
    if(action==FashionAction::Edit&&InlineEditOpen()&&draft_.id==look.id)return;
    const bool naming=action==FashionAction::Rename||action==FashionAction::Duplicate;
    if(naming&&nameAction_.open&&nameTarget_&&nameTarget_->id==look.id&&nameAction_.duplicate==(action==FashionAction::Duplicate)){nameAction_.pending=true;return;}
    if(context_.draftOpen()){
        if(action==FashionAction::Delete){if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");return;}
        const auto id=look.id;
        RequestLibraryEditorSwitch([this,id]{return AlterEgo::RecordSelection::ById(library_.looks,id)>=0;},[this,id,action]{
            const int i=AlterEgo::RecordSelection::ById(library_.looks,id);if(i>=0)RunFashionAction(action,library_.looks[i]);
        });return;
    }
    const int index=AlterEgo::RecordSelection::ById(library_.looks,look.id);
    if(index<0)return;
    switch(action){
    case FashionAction::Edit:{
        auto draft=look;AlterEgo::DecodedWardrobeLink w{};
        if(draft.weight=="Unknown"&&AlterEgo::Fashion::DecodeValid(draft.wardrobe_link,w))draft.weight=FashionWeightFromSkins(w);
        StartFashionEdit(draft,index);break;
    }
    case FashionAction::Rename:
    case FashionAction::Duplicate:
        nameTarget_=library_.looks[index];
        nameAction_.Start(look.name,action==FashionAction::Duplicate);break;
    case FashionAction::Delete:RequestFashionDelete(library_.looks[index]);break;
    default:break;
    }
}
void Controller::FashionCreationMenu(){
    using namespace AlterEgo::UI;
    const auto openNew=[this]{newInput_.clear();newError_.clear();newOpen_=true;newFocus_.Request();};
    if(MenuAction("New",MenuIcon::New)){
        if(newOpen_)newFocus_.Request();
        else if(context_.draftOpen())RequestLibraryEditorSwitch([]{return true;},openNew);
        else openNew();
    }
    if(MenuAction("Paste",MenuIcon::Paste)){
        const char* text=ImGui::GetClipboardText();size_t n=0;
        if(text)while(n<4096&&text[n])++n;
        if(text&&n>0&&n<4096&&context_.draftOpen()){
            const std::string input(text,n);AlterEgo::DecodedWardrobeLink decoded{};
            if(AlterEgo::Fashion::DecodeValid(input,decoded)){
                RequestLibraryEditorSwitch([]{return true;},[this,input]{StartFashionImport(input,"");});return;
            }
        }
        if(!text||n==0||n==4096||!StartFashionImport(std::string(text,n),"")){
            if(APIDefs)APIDefs->GUI_SendAlert("Clipboard does not contain a valid Wardrobe Template link.");
        }
    }
}
void Controller::RenderFashionCreationDialog(){
    using namespace AlterEgo::UI;
    if(!newOpen_)return;
    ContentSizedWindow(std::max(470.f,ImGui::GetFontSize()*32.f));
    newFocus_.ApplyBeforeBegin();
    bool windowOpen=true;
    if(BeginEditorWindow("New Fashion##wardrobe",&windowOpen,ImGuiWindowFlags_AlwaysAutoResize)){
        ImGui::TextWrapped("Enter a Guild Wars 2 Wardrobe Template chat link.");
        ImGui::TextUnformatted("Wardrobe link");
        ImGui::SetNextItemWidth(-1);InputText("##wardrobe_link",newInput_);
        const auto action=SaveCancel("new_fashion",!newInput_.empty()&&newInput_.size()<4096,"Continue",
            "Enter a valid Wardrobe Template link.",false,newError_.c_str());
        if(windowOpen&&action==EditAction::Save){
            // Transfer ownership to the typed Fashion editor only on success.
            // On failure retain the exact wardrobe-link entry and its error.
            newOpen_=false;
            if(StartFashionImport(newInput_,""))DiscardCreation();
            else{newOpen_=true;newError_="Invalid or truncated Wardrobe Template chat link, or another editor is open.";}
        }
        if(newOpen_&&DiscardRequested("Discard Wardrobe link?",!windowOpen||action==EditAction::Cancel||EditorEscape(),CreationDirty()))
            DiscardCreation();
    }
    ImGui::End();
}
void Controller::RenderFashionNameDialog(){
    if(!nameAction_.open){nameTarget_.reset();return;}
    const int nameIndex=nameTarget_?AlterEgo::RecordSelection::ById(library_.looks,nameTarget_->id):-1;
    const bool nameValid=nameIndex>=0&&AlterEgo::Fashion::ToJson(library_.looks[nameIndex])==AlterEgo::Fashion::ToJson(*nameTarget_);
    AlterEgo::UI::RenderNameAction("Name Fashion##fashion",nameAction_,nameValid,
        nameAction_.duplicate?"Create an independent appearance. Existing Loadout references stay with the original.":"Only the name will change.",
        [&](const std::string& name,bool duplicate){
            if(!nameTarget_)return false;
            if(duplicate){
                const int added=library_.DuplicateDraft(*nameTarget_,name);
                if(added<0)return false;
                view.selectedId=library_.looks[added].id;
            }else{
                auto copy=*nameTarget_;copy.name=name;
                if(!library_.UpdateDraft(*nameTarget_,copy))return false;
                view.selectedId=copy.id;
            }
            nameTarget_.reset();context_.markNavigation();return true;
        });
    if(!nameAction_.open)nameTarget_.reset();
}

void Controller::RenderFashionLibrary(uint64_t visit) {
    // Collection-wide actions also appear in the native context menus.
    // Keep the shared search/filter toolbar inside the collection sidebar.
    const char* filters[] = {"All weights", "Light", "Medium", "Heavy", "Any", "Unknown"};
    float avail = ImGui::GetContentRegionAvail().x;
    const AlterEgo::UI::SplitPanel split(context_.listWidth,220.f,130.f,220.f);
    AlterEgo::UI::BeginAnchoredListPane("##fashion_list", ImVec2(split.left, 0));
    view.filter = std::max(0, std::min(view.filter, IM_ARRAYSIZE(filters)-1));
    AlterEgo::UI::SearchToolbar("fashion", "Search looks / characters...", view.search,
        [&] {
            AlterEgo::UI::FilterChips chips;
            if(view.filter) chips.push_back({"weight",filters[view.filter],[&] {view.filter=0;}});
            return chips;
        },
        [&] { AlterEgo::UI::FilterChoice("Armor weight", view.filter, filters, IM_ARRAYSIZE(filters)); },
        [&] { view.filter = 0; });
    ImGui::Separator();
    AlterEgo::UI::BeginAnchoredListResults();
    // Defer destructive actions until the details pane owns the confirmation popup.
    bool selectedVisible=false;
    if (library_.looks.empty())
        ImGui::TextWrapped("No saved fashion. Capture an Equipment tab or import a Wardrobe Template.");
    const auto searchWords=AlterEgo::Search::Words(view.search);
    const auto identity=searchWords.empty()?std::shared_ptr<const NativeAccounts::InventorySource::ReadModel>{}:
        NativeAccounts::InventorySource::Read();
    browseProjection_.Update(library_.Revision(),visit,identity,library_.looks,searchWords,
        view.filter?filters[view.filter]:"",[&](const auto& look){return CurrentFashionNames(look);});
    for(auto i:browseProjection_.visible){
        const auto& look=library_.looks[i];
        ImGui::PushID(look.id.c_str());
        const auto label=look.name+"###fashion_row";
        const bool selected=look.id==view.selectedId;
        const bool clicked=ImGui::Selectable(label.c_str(),selected);
        if(clicked&&!selected&&InlineEditOpen())RequestUserNavigation(NavigationIntent::LibraryRecord(1,look.id,"",true));
        else if(!selected&&(clicked||(!context_.draftOpen()&&ImGui::IsItemClicked(ImGuiMouseButton_Right)))){context_.markNavigation();view.selectedId=look.id;}
        if(look.id==view.selectedId)selectedVisible=true;
        if (ImGui::BeginPopupContextItem("##fashion_actions")) {
            using namespace AlterEgo::UI;
            const bool ready=!context_.draftOpen();
            const char* reason="Finish the current Library editor first.";
            FashionCreationMenu();ImGui::Separator();
            if(MenuAction("Edit",MenuIcon::Edit))RunFashionAction(FashionAction::Edit,look);
            if(MenuAction("Rename",MenuIcon::Rename))RunFashionAction(FashionAction::Rename,look);
            if(MenuAction("Duplicate",MenuIcon::Duplicate))RunFashionAction(FashionAction::Duplicate,look);
            ImGui::Separator();RenderFashionClipboardActions(look);
            if(NativePreviewMenuAction(context_.canPreview(),true))RunFashionAction(FashionAction::Preview,look);
            ImGui::Separator();
            if(MenuAction("Delete",MenuIcon::Delete,ready,reason))RunFashionAction(FashionAction::Delete,look);
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    if(ImGui::BeginPopupContextWindow("##fashion_empty_actions",ImGuiPopupFlags_MouseButtonRight|ImGuiPopupFlags_NoOpenOverItems)){
        FashionCreationMenu();ImGui::EndPopup();
    }
    ImGui::EndChild(); // results
    ImGui::EndChild(); // anchored pane
    if(split.Divider("##fashion_split",context_.listWidth))context_.saveSettings();
    AlterEgo::UI::BeginChild("##fashion_detail", ImVec2(0, 0), true);
    const int selectedIndex=AlterEgo::RecordSelection::ById(library_.looks,view.selectedId);
    if(InlineEditOpen()){
        if(!selectedVisible)ImGui::TextDisabled("Edited appearance is outside current filters.");
        ImGui::PushID(editBaseline_.id.c_str());
        RenderFashionForm(true,true);
        ImGui::PopID();
    }else if(selectedIndex<0){view.selectedId.clear();ImGui::TextDisabled("Select a saved appearance.");}
    else{
        auto look=library_.looks[selectedIndex];
        if(!selectedVisible)ImGui::TextDisabled("Selected appearance is outside current filters.");
        AlterEgo::DecodedWardrobeLink w{};
        const bool decoded = AlterEgo::Fashion::DecodeValid(look.wardrobe_link, w);
        if (decoded) {
            DemandSavedFashionAppearance(look,w);
            if (look.weight == "Unknown") {
                const auto resolved = FashionWeightFromSkins(w);
                if (resolved != "Unknown") look.weight = resolved;
            }
        }
        ImGui::TextWrapped("%s",look.name.c_str());
        ImGui::TextDisabled("%s | %s", look.weight.c_str(),
            look.complete ? "Wardrobe Template" : "Equipment-derived (partial)");
        using namespace AlterEgo::UI;
        const bool ready=!context_.draftOpen();
        const char* reason="Finish the current Library editor first.";
        if(AvailableActionButton("Edit##fashion",ButtonRole::Standard,true,nullptr))RunFashionAction(FashionAction::Edit,look);
        SameLineIfActionFits("Rename");
        if(AvailableActionButton("Rename##fashion",ButtonRole::Standard,true,nullptr))RunFashionAction(FashionAction::Rename,look);
        SameLineIfActionFits("Duplicate");
        if(AvailableActionButton("Duplicate##fashion",ButtonRole::Standard,true,nullptr))RunFashionAction(FashionAction::Duplicate,look);
        SameLineIfActionFits("Copy Chat Link");
        if(RenderActionButton("Copy Chat Link##fashion"))RunFashionAction(FashionAction::Copy,look);
        if(ImGui::IsItemHovered())AlterEgo::UI::Hint("Copy Chat Link");
        if(NativePreviewButton(context_.canPreview(),"##fashion"))RunFashionAction(FashionAction::Preview,look);
        SameLineIfActionFits("Delete");
        if(AvailableActionButton("Delete##fashion",ButtonRole::Destructive,ready,reason))RunFashionAction(FashionAction::Delete,look);
        ImGui::Separator();
        AlterEgo::UI::BeginChild("##fashion_appearance",ImVec2(0,0),false);
        if (!look.notes.empty()) { ImGui::Spacing(); ImGui::TextWrapped("%s", look.notes.c_str()); }
        const std::string assocLabel="Associated characters ("+std::to_string(look.associations.size())+")";
        if(ImGui::TreeNode(assocLabel.c_str())){
            std::set<AlterEgo::CharacterOrder::Key> keys;
            std::vector<std::string> unavailable;
            for(const auto& p:look.associations){
                const auto address=context_.resolveSource(p);
                if(address)keys.emplace(address->account,address->name);
                else unavailable.push_back(p.name);
            }
            const auto accounts=AlterEgo::NativeAccounts::Linked();
            for(const auto& key:OrderedCharacterKeys(keys)){
                std::string label=key.second;
                if(accounts.size()>1)for(const auto& a:accounts)if(a.id==key.first){label+=" ("+(a.label.empty()?a.name:a.label)+")";break;}
                ImGui::BulletText("%s",label.c_str());
                ImGui::PushID(key.first.c_str());ImGui::PushID(key.second.c_str());
                NameOptionContext(key.second);ImGui::PopID();ImGui::PopID();
            }
            for(const auto& name:unavailable)ImGui::TextDisabled("%s (unavailable)",name.c_str());
            if(look.associations.empty())ImGui::TextDisabled("(none)");
            for(const auto& name:look.characters)ImGui::TextDisabled("%s (label only)",name.c_str());
            if(!look.source_character.empty())ImGui::TextDisabled("Original: %s, equipment %d",
                look.source_character.c_str(),look.source_tab);
            ImGui::TreePop();
        }
        ImGui::Separator();
        if(decoded)RenderFashionAppearance(w);
        ImGui::EndChild();
    }
    ImGui::EndChild();
    if(deletePending_){deletePending_=false;ImGui::OpenPopup("Delete appearance##fashion");}
    const char* deleteLabel=deleteUsers_.empty()?"Delete":"Delete & Detach";
    if(AlterEgo::UI::BeginConfirmationModal("Delete appearance##fashion",deleteLabel)){
        if(deleteTarget_){
            const auto target=*deleteTarget_;
            const int index=AlterEgo::RecordSelection::ById(library_.looks,target.id);
            const bool valid=index>=0&&AlterEgo::Fashion::ToJson(library_.looks[index])==AlterEgo::Fashion::ToJson(target);
            ImGui::TextWrapped("Delete '%s' from the Fashion Library?",target.name.c_str());
            if(!deleteUsers_.empty()){
                ImGui::TextWrapped("This appearance will be detached from %d Loadout(s). Builds and equipment will remain unchanged.",static_cast<int>(deleteUsers_.size()));
                AlterEgo::UI::BeginChild("##fashion_delete_users",ImVec2(0,std::min(140.f,ImGui::GetTextLineHeightWithSpacing()*static_cast<float>(deleteUsers_.size())+8.f)),true);
                for(const auto& user:deleteUsers_){ImGui::Bullet();ImGui::TextWrapped("%s",user.second.c_str());}
                ImGui::EndChild();
            }
            if(!valid)ImGui::TextWrapped("Saved Fashion changed. Cancel and review again.");
            const auto action=AlterEgo::UI::ConfirmCancel("fashion_delete",valid,deleteLabel,"Fashion changed; review again.",deleteError_.c_str());
            if(action==AlterEgo::UI::EditAction::Save){
                if(library_.RemoveDraft(target,deleteUsers_)){
                    AlterEgo::GW2API::LoadBuildLibrary();
                    if(view.selectedId==target.id)view.selectedId.clear();
                    deleteTarget_.reset();ImGui::CloseCurrentPopup();
                }else deleteError_=library_.error;
            }
            else if(action==AlterEgo::UI::EditAction::Cancel||AlterEgo::UI::EditorEscape()){deleteTarget_.reset();ImGui::CloseCurrentPopup();}
        }else if(RenderActionButton("Cancel##delete_fashion"))ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

}
