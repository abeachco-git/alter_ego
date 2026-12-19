#pragma once
// Fashion owns its draft, library projection and presentation in a DLL-only
// module. The existing Native Library database owner remains authoritative.
#include "AddonShared.h"
#include "UIControlTypes.h"
#include "GW2API.h"
#include "FashionLibrary.h"
#include "FashionBrowseCore.h"
#include "FashionEditCore.h"
#include "CharacterProvenance.h"

namespace AlterEgo::FashionView {
enum class FashionAction {Edit,Rename,Duplicate,Copy,Preview,Delete};
struct ViewState {
    std::string selectedId;
    char search[160] = "";
    int filter = 0;
    bool dialog = false;
};
struct Context {
    float& listWidth;
    bool (*libraryEditing)();
    bool (*otherEditorOpen)();
    bool (*draftOpen)();
    std::string (*wardrobeLink)(const Character&,int);
    std::optional<CharacterIdentity::Address> (*characterAddress)(const Character&);
    std::optional<CharacterIdentity::Address> (*resolveSource)(const CharacterIdentity::Provenance&);
    void (*navigateCollection)(int);
    bool (*selectCharacterEntry)(const char*,bool,const std::string&,const std::string&,const char*,ImGuiSelectableFlags,const std::string&);
    void (*preview)(const std::string&);
    bool (*canPreview)();
    void (*markNavigation)();
    bool (*saveSettings)();
};
struct OutfitPickerData;
class Controller {
public:
    explicit Controller(Context context):context_(context){}
    ViewState view;
    bool Reload(const std::string& directory){return library_.Load(directory);}
    const std::vector<Fashion::Look>& Looks()const{return library_.looks;}
    int FindExact(const std::string& link)const{return library_.FindExact(link);}
    bool Dirty(){return FashionFormSnapshot()!=formBaseline_;}
    bool InlineEditOpen()const{return view.dialog&&editing_;}
    bool ModelessEditOpen()const{return view.dialog&&!editing_;}
    bool StartFashionImport(const std::string& input,const std::string& title);
    bool CaptureLiveFashion(const Character& ch,int tab,const std::string& name,Fashion::Look& look);
    bool SelectExistingFashion(int index,const Fashion::Look& captured);
    bool SaveNewFashion(const Fashion::Look& look);
    void RenderFashionDialog();
    void RenderFashionCreationDialog();
    void RenderFashionNameDialog();
    bool NameEditorOpen()const{return nameAction_.open;}
    bool NameEditorDirty()const{return nameAction_.open&&nameAction_.Dirty();}
    void DiscardNameEditor(){nameAction_={};nameTarget_.reset();}
    bool CreationOpen()const{return newOpen_;}
    bool CreationDirty()const{return newOpen_&&!newInput_.empty();}
    void DiscardCreation(){newOpen_=false;newInput_.clear();newError_.clear();}
    void RenderFashionClipboardActions(const Fashion::Look& look);
    void RunFashionAction(FashionAction action,const Fashion::Look& look);
    void RenderFashionLibrary(uint64_t visit);
private:
    Context context_;
    AlterEgo::Fashion::Library library_;
    AlterEgo::Fashion::BrowseProjection browseProjection_;
    std::optional<AlterEgo::Fashion::Look> deleteTarget_;
    bool deletePending_=false;
    std::map<std::string,std::string> deleteUsers_;
    AlterEgo::UI::NameActionDraft nameAction_;
    std::optional<AlterEgo::Fashion::Look> nameTarget_;
    bool newOpen_=false;
    AddonWindowFocusRequest newFocus_;
    std::string newInput_,newError_;
    std::string deleteError_;
    AddonWindowFocusRequest dialogFocus_;
    bool editing_=false;
    AlterEgo::Fashion::Look draft_,editBaseline_;
    char name_[256] = "";
    char notes_[1024] = "";
    char characterNames_[2048] = "";
    int weightIndex_ = 0;
    std::string error_;
    nlohmann::json formBaseline_;
    struct AppearanceChoice {uint32_t id;std::string name,icon,rarity;int ownership=-1;};
    const Fashion::Edit::Slot* pickerSlot_=nullptr;
    int pickerDye_=-1;
    float pickerWidth_=0.f;
    bool includeLocked_=true;
    std::optional<uint16_t> copiedDye_;
    std::string appearanceSearch_,appearanceError_,pickerKey_;
    std::vector<AppearanceChoice> appearanceChoices_;
    std::vector<std::shared_ptr<const DyeColor>> pickerDyes_;
    std::shared_ptr<OutfitPickerData> outfitChoices_;
    std::weak_ptr<const void> pickerOwnership_;
    void RenderAppearanceEditor(DecodedWardrobeLink& w);
    void RenderAppearancePicker(DecodedWardrobeLink& w);
    bool ApplyAppearanceSkin(DecodedWardrobeLink& w,const Fashion::Edit::Slot& slot,uint32_t id);
    void LoadOutfitChoices();
    nlohmann::json FashionFormSnapshot();
    bool StartFashionEdit(const Fashion::Look& look,int index=-1);
    void RenderFashionForm(bool inlineEdit,bool windowOpen);
    void RenderFashionAssociations(Fashion::Look& draft);
    std::vector<std::string> CurrentFashionNames(const Fashion::Look& look);
    void CopyFashionWardrobeLink(const Fashion::Look& look);
    void RequestFashionDelete(const Fashion::Look& look);
    void FashionCreationMenu();
};
}
