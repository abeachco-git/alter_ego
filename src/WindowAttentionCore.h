#pragma once
#include <cmath>

namespace AlterEgo::WindowAttention {
// Session-only visual state; never persisted or coupled to notification audio.
inline constexpr double Duration=1.6, OscillationPeriod=.8/3., Pi=3.14159265358979323846;
inline constexpr double MaxRadians=5.*Pi/180.;
class Pulse {
    bool visible_=false,requested_=false,running_=false;
    double began_=0.;
public:
    void Reset() noexcept{*this={};}
    void Request() noexcept{requested_=true;}
    // A missed interval starts one new pulse, not a backlog. Hover cancels
    // movement and defers due attention until the pointer leaves.
    float Update(double now,bool visible,bool hovered,double interval) noexcept{
        if(!visible||!std::isfinite(now)){Reset();return 0.f;}
        if(!visible_){visible_=true;requested_=true;}
        if(running_&&(now<began_||now-began_>=Duration))running_=false;
        if(hovered){
            if(running_){running_=false;requested_=true;}
            return 0.f;
        }
        // Re-evaluate the current interval against the last actual pulse,
        // so crossing an urgency boundary shortens an already scheduled wait.
        if(requested_||now-began_>=interval){
            requested_=false;running_=true;began_=now;
        }
        if(!running_)return 0.f;
        const double t=(now-began_)/Duration;
        return static_cast<float>(MaxRadians*(1.-t)*std::sin(2.*Pi*(now-began_)/OscillationPeriod));
    }
};
}
