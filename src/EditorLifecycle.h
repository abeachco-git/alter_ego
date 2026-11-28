#pragma once
// Pure draft lifecycle decisions, independent of ImGui, persistence and host input.
namespace AlterEgo::EditorLifecycle {
enum class CloseDecision { KeepOpen, Close, ConfirmDiscard };
// Destination is retained separately from the draft and consumed only
// after clean close or explicit discard. A second click cannot replace a
// pending confirmation's original destination.
struct NavigationIntent {
    int page=-1,collection=-1,history=0,subview=-1,grouped=-1;
    bool operator==(const NavigationIntent& other)const{
        return page==other.page&&collection==other.collection&&history==other.history&&subview==other.subview&&grouped==other.grouped;
    }
    bool Valid()const{return page>=0||history!=0;}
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
inline CloseDecision RequestClose(bool requested,bool dirty,bool pending=false){
    return !requested||pending?CloseDecision::KeepOpen:dirty?CloseDecision::ConfirmDiscard:CloseDecision::Close;
}
inline bool CanSave(bool valid,bool dirty,bool creating=false,bool pending=false){
    return valid&&!pending&&(creating||dirty);
}
inline bool CanReplaceEditor(bool open,bool pending=false){return !open&&!pending;}
}
