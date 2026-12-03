#pragma once
#include <string>

namespace AlterEgo::UI {
inline constexpr float ActionHeight = 30.0f;

enum class ComboRole { Native, Gold };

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
