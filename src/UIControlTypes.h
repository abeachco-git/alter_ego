#pragma once
#include <string>

namespace AlterEgo::UI {
inline constexpr float ActionHeight = 30.0f;
// Presentation-only locale-independent grouping; preserve signs and decimal suffixes.
inline std::string GroupDigits(std::string s){
    const auto dot=s.find('.');
    size_t end=dot==std::string::npos?s.size():dot;
    const size_t first=!s.empty()&&(s.front()=='-'||s.front()=='+')?1u:0u;
    while(end>first+3){end-=3;s.insert(end,",");}
    return s;
}

enum class ComboRole { Native, Gold };

// Transient presentation state only. The owning editor retains its working
// copy and revision; native popup visibility never owns the transaction.
struct DraftFlyoutState {
    float left=0.f,top=0.f,right=0.f,bottom=0.f;
    float bodyHeight=0.f,bodyLimit=1.f;
    int lastFrame=-1;
    bool dismissRequested=false;
};

struct NameActionDraft{
    enum class Mode { Existing, Custom, Automatic };
    std::string name,error,initialName;
    Mode mode=Mode::Existing,initialMode=Mode::Existing;
    bool open=false,pending=false,duplicate=false,closeRequested=false;
    void Start(const std::string& original,bool copy,Mode origin=Mode::Existing){
        name=original+(copy?" - Copy":"");initialName=name;error.clear();duplicate=copy;open=true;pending=true;closeRequested=false;
        mode=initialMode=origin;
    }
    void ManualEdit(){mode=Mode::Custom;}
    void Regenerate(const std::string& generated){name=generated;mode=Mode::Automatic;}
    bool Dirty() const{return name!=initialName||mode!=initialMode;}
};
}
