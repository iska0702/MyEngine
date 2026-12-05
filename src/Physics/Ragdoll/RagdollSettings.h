#pragma once
#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>
#include <sstream>
#include <string>
namespace EnginePhysics {
struct RagdollSettings {
    bool useProjectDefaults=true,gravity=true,ccd=true;
    float mass=70,radius=.08f,angularDamping=.5f,linearDamping=.1f,jointLimit=45;
    bool activeRagdoll = false;
    float muscleStrength = 1.f, braceTime = .45f, impactThreshold = 3.f;
    void Sanitize(){
        auto clamp=[](float& value,float lo,float hi,float fallback){value=std::isfinite(value)?(std::clamp)(value,lo,hi):fallback;};
        clamp(mass,1,1000,70);clamp(radius,.01f,.5f,.08f);clamp(angularDamping,0,20,.5f);clamp(linearDamping,0,20,.1f);clamp(jointLimit,5,120,45);
        clamp(muscleStrength,.1f,2.f,1.f);clamp(braceTime,.1f,1.5f,.45f);clamp(impactThreshold,1.f,12.f,3.f);
    }
};
inline void WriteRagdoll(std::ostream& out,const RagdollSettings& s){out<<"RAGDOLL_SETTINGS "<<s.useProjectDefaults<<' '<<s.mass<<' '<<s.radius<<' '<<s.angularDamping<<' '<<s.linearDamping<<' '<<s.jointLimit<<' '<<s.gravity<<' '<<s.ccd<<' '<<s.activeRagdoll<<' '<<s.muscleStrength<<' '<<s.braceTime<<' '<<s.impactThreshold<<'\n';}
inline bool ReadRagdoll(const std::string& tag,std::istream& in,RagdollSettings& s){
    if(tag!="RAGDOLL_SETTINGS")return false;
    RagdollSettings candidate;
    if (in >> candidate.useProjectDefaults >> candidate.mass >> candidate.radius >> candidate.angularDamping
        >> candidate.linearDamping >> candidate.jointLimit >> candidate.gravity >> candidate.ccd) {
        std::string tail;
        std::getline(in, tail);
        std::istringstream extra(tail);
        bool active; float strength, duration, threshold;
        if (extra >> active >> strength >> duration >> threshold) {
            candidate.activeRagdoll = active;
            candidate.muscleStrength = strength;
            candidate.braceTime = duration;
            candidate.impactThreshold = threshold;
        }
        candidate.Sanitize();
        s = candidate;
    }
    return true;
}
}
