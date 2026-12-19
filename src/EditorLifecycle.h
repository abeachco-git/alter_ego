#pragma once
#include "CharacterSelectionCore.h"
#include <cstdint>
#include <functional>
#include <utility>
#include <string>
// Pure draft lifecycle decisions, independent of ImGui, persistence and host input.
namespace AlterEgo::EditorLifecycle {
enum class CloseDecision { KeepOpen, Close, ConfirmDiscard };
// Destination is retained separately from the draft and consumed only
// after clean close or explicit discard. A second click cannot replace a
// pending confirmation's original destination.
enum class NavigationTarget { Page, LibraryRecord, InventoryItem, Skin, Achievement, Account, Character, Compare, InventorySearch, EditorSwitch };
struct NavigationIntent {
    int page=-1,collection=-1,history=0,inventoryPresentation=-1;
    NavigationTarget target=NavigationTarget::Page;
    std::string id{},kind{};
    uint32_t record=0;
    CharacterIdentity::Selection character{};
    // Same-list selection retains the originating Library search and filters.
    bool preserveComponentFilters=false;
    static NavigationIntent SwitchEditor(){NavigationIntent n;n.target=NavigationTarget::EditorSwitch;return n;}
    static NavigationIntent InventorySearch(){NavigationIntent n{7};n.target=NavigationTarget::InventorySearch;return n;}
    static NavigationIntent LibraryRecord(int collection,const std::string& id,const std::string& kind={},bool preserveFilters=false){
        NavigationIntent n{1,collection};n.target=NavigationTarget::LibraryRecord;n.id=id;n.kind=kind;
        n.preserveComponentFilters=(collection==1||collection==2||collection==3)&&preserveFilters;return n;
    }
    static NavigationIntent Entity(NavigationTarget target,uint32_t id){
        NavigationIntent n;n.target=target;n.record=id;return n;
    }
    static NavigationIntent Account(const std::string& id){
        NavigationIntent n;n.target=NavigationTarget::Account;n.id=id;return n;
    }
    static NavigationIntent Character(CharacterIdentity::Selection selection){
        NavigationIntent n;n.target=NavigationTarget::Character;n.character=std::move(selection);return n;
    }
    static NavigationIntent Compare(const std::string& id,CharacterIdentity::Selection selection={}){
        NavigationIntent n;n.target=NavigationTarget::Compare;n.id=id;n.character=std::move(selection);return n;
    }
    bool operator==(const NavigationIntent& other)const{
        return page==other.page&&collection==other.collection&&history==other.history&&inventoryPresentation==other.inventoryPresentation&&
            target==other.target&&id==other.id&&kind==other.kind&&record==other.record&&character.SameIdentity(other.character)&&
            preserveComponentFilters==other.preserveComponentFilters;
    }
    bool Valid()const{
        switch(target){
        case NavigationTarget::LibraryRecord:return collection>=0&&collection<=3&&!id.empty()&&(collection!=2||!kind.empty());
        case NavigationTarget::InventoryItem:case NavigationTarget::Skin:case NavigationTarget::Achievement:return record!=0;
        case NavigationTarget::InventorySearch:return page==7;
        case NavigationTarget::EditorSwitch:return true;
        case NavigationTarget::Account:return true; // empty means All Accounts
        case NavigationTarget::Character:return !character.Empty();
        case NavigationTarget::Compare:return !id.empty()||!character.Empty();
        default:return page>=0||history!=0;
        }
    }
};
struct PendingNavigation {
    NavigationIntent destination;
    bool requested=false;
    bool Queue(NavigationIntent next,bool pendingSave){
        if(!next.Valid()||destination.Valid()||pendingSave)return false;
        destination=next;requested=true;return true;
    }
    bool TakeRequest(){const bool value=requested;requested=false;return value;}
    void Clear(){destination={};requested=false;}
    NavigationIntent TakeDestination(){const auto result=destination;Clear();return result;}
};
// The launch is distinct from the working reference payload. Reopening the
// same owner focuses the draft; a different initialized action replaces it
// only through the established discard lifecycle.
enum class ReferenceAction { Open, AssignComponent, ApplySet, DetachSet };
struct ReferenceLaunch {
    bool isSet=false;
    std::string owner{},kind{},target{};
    ReferenceAction action=ReferenceAction::Open;
    bool SameOwner(const ReferenceLaunch& other)const{return isSet==other.isSet&&owner==other.owner;}
    bool operator==(const ReferenceLaunch& other)const{
        return SameOwner(other)&&action==other.action&&kind==other.kind&&target==other.target;
    }
    bool Focuses(const ReferenceLaunch& current)const{
        return SameOwner(current)&&(action==ReferenceAction::Open||*this==current);
    }
    bool Valid()const{
        if(owner.empty())return false;
        if(action==ReferenceAction::Open)return kind.empty()&&target.empty();
        if(isSet||target.empty())return false;
        return action==ReferenceAction::AssignComponent?!kind.empty():kind.empty();
    }
};
// Nested replacements may discard just the child, never its parent.
struct EditorSwitchScope {
    std::function<bool()> dirty{};
    std::function<bool()> discard{};
    bool ChildOnly()const{return bool(dirty)&&bool(discard);}
};
// A deferred launch owns its target evidence and is consumed only once.
struct PendingEditorAction {
    std::function<bool()> available;
    std::function<void()> open;
    EditorSwitchScope scope{};
    bool Available() const{return available&&open&&available();}
    bool Run(){
        auto action=std::move(*this);*this={};
        if(!action.Available())return false;
        action.open();return true;
    }
};
inline CloseDecision RequestClose(bool requested,bool dirty,bool pending=false){
    return !requested||pending?CloseDecision::KeepOpen:dirty?CloseDecision::ConfirmDiscard:CloseDecision::Close;
}
inline bool CanSave(bool valid,bool dirty,bool creating=false,bool pending=false){
    return valid&&!pending&&(creating||dirty);
}
inline bool CanReplaceEditor(bool open,bool pending=false){return !open&&!pending;}
// Async work belongs to the exact submitted payload and editor generation.
// A matching value in a newly opened editor never authorizes an old result.
template<class Payload> struct Submission {
    uint64_t generation=0;
    Payload payload{};
    bool Current(uint64_t currentGeneration,const Payload& current,bool open)const{
        return open&&generation==currentGeneration&&payload==current;
    }
};
}
