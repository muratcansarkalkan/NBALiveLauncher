#pragma once
#include "vendor/nlohmann/json.hpp"
#include "GameSetup.h"
#include <cmath>
#include <fstream>

namespace wipe {
using Json = nlohmann::json;
enum class Scale { Stretch, Fit, Cover, Height, Width };
inline Scale scaleMode(const std::string& name) {
    if (name=="stretch") return Scale::Stretch;
    if (name=="fit") return Scale::Fit;
    if (name=="cover") return Scale::Cover;
    if (name=="fitHeight") return Scale::Height;
    if (name=="fitWidth") return Scale::Width;
    throw std::invalid_argument("scaleMode");
}
struct Transform { float sx,sy,left,top; };
inline Transform transform(Scale mode,float width,float height) {
    float x=width/1920.f, y=height/1080.f;
    switch (mode) {
    case Scale::Fit: x=y=(std::min)(x,y); break;
    case Scale::Cover: x=y=(std::max)(x,y); break;
    case Scale::Height: x=y; break;
    case Scale::Width: y=x; break;
    default: return {x,y,0,0};
    }
    return {x,y,(width-1920*x)*.5f,(height-1080*y)*.5f};
}
enum Variant { Regular, Playoffs, East, West, Finals, Count };
constexpr const char* keys[Count]={"elements","playoffs","ecf","wcf","finals"};
template<class Scene>
Variant choose(const Scene (&scenes)[Count],bool active,int stage) {
    if (!active) return Regular;
    Variant round=Playoffs;
    switch (stage) {
    case GAME_SETUP_STAGE_ECF: round=East; break;
    case GAME_SETUP_STAGE_WCF: round=West; break;
    case GAME_SETUP_STAGE_FINALS: round=Finals; break;
    }
    if (!scenes[round].layers.empty()) return round;
    return scenes[Playoffs].layers.empty()?Regular:Playoffs;
}
struct Layer {
    Scale scale;
    std::string type, text, image, enter, exit;
    int x,y,w,h,fontSize,opacity,skew,dx,dy,delay,in,hold,out;
    unsigned rgb;
};
using Layout = std::vector<Layer>;
inline bool effect(const std::string& s) {
    return s=="none" || s=="slide" || s=="slideFade" || s=="fade" ||
           s=="zoomIn" || s=="zoomOut" || s=="wipe";
}
inline bool parse(const Json& array, Layout& result, Scale inherited=Scale::Stretch) {
    if (!array.is_array() || array.empty() || array.size()>64) return false;
    Layout tmp;
    for (const auto& j : array) {
        Layer l{};
        auto num = [&](const char* key,int fallback,int low,int high) {
            if (!j.contains(key)) return fallback;
            const auto& v=j.at(key);
            if (!v.is_number_integer() || v<low || v>high)
                throw std::invalid_argument(key);
            return v.get<int>();
        };
        auto mode=j.value("scaleMode","inherit");
        l.scale=mode=="inherit"?inherited:scaleMode(mode);
        l.type=j.at("type").get<std::string>();
        if (l.type!="rect" && l.type!="text" && l.type!="image") return false;
        l.text=j.value("text","");
        l.image=j.value("image","");
        if (l.type=="text" && (l.text.empty() || l.text.size()>512 ||
            l.text.find_first_of("\r\n")!=std::string::npos || l.text.find('\0')!=std::string::npos)) return false;
        if (l.type=="image" && (l.image.empty() || l.image.size()>120 ||
            l.image.find_first_of("\\/:*?\"<>|")!=std::string::npos ||
            l.image.find('\0')!=std::string::npos || l.image=="." || l.image=="..")) return false;
        l.enter=j.value("enter","slide");
        l.exit=j.value("exit","slide");
        if (!effect(l.enter) || !effect(l.exit)) return false;
        l.x=num("x",0,-8192,8192); l.y=num("y",0,-8192,8192);
        l.w=num("w",1920,1,8192); l.h=num("h",1080,1,8192);
        l.dx=num("dx",-2200,-16384,16384); l.dy=num("dy",0,-16384,16384);
        l.skew=num("skew",0,-60,60);
        l.fontSize=num("fontSize",96,8,512);
        l.opacity=num("opacity",100,1,100);
        l.delay=num("delayMs",0,0,10000);
        l.in=num("inMs",180,0,10000);
        l.hold=num("holdMs",250,0,10000);
        l.out=num("outMs",180,0,10000);
        if (!l.in && !l.hold && !l.out) return false;
        auto color=j.value("color","#FFFFFF");
        if (color.size()!=7 || color[0]!='#' ||
            color.find_first_not_of("0123456789ABCDEFabcdef",1)!=std::string::npos) return false;
        l.rgb=std::stoul(color.substr(1),nullptr,16);
        tmp.push_back(l);
    }
    result.swap(tmp);
    return true;
}
template<class Scene>
bool load(const std::string& path, Scene (&scenes)[Count]) {
    for (auto& scene:scenes) scene.layers.clear();
    try {
        std::ifstream f(path,std::ios::binary|std::ios::ate);
        if (!f || f.tellg()>262144) return false;
        f.seekg(0);
        auto j=Json::parse(f,[](int depth,Json::parse_event_t,Json&) {
            if (depth>8) throw std::invalid_argument("depth");
            return true;
        });
        Scale mode=scaleMode(j.value("scaleMode","stretch"));
        if (!parse(j.at(keys[Regular]),scenes[Regular].layers,mode)) return false;
        for (int i=1;i<Count;i++) {
            if (!j.contains(keys[i])) continue;
            // Malformed overrides are independent. Keep all other rounds usable.
            try { parse(j.at(keys[i]),scenes[i].layers,mode); }
            catch (const std::exception&) { scenes[i].layers.clear(); }
        }
    } catch (...) { return false; }
    return true;
}
struct Frame { float x,y,w,h,shear,alpha; };
inline bool sample(const Layer& l,unsigned ms,Frame& f) {
    if (ms<unsigned(l.delay) || ms>=unsigned(l.delay+l.in+l.hold+l.out)) return false;
    int t=int(ms)-l.delay;
    bool leaving=t>=l.in+l.hold;
    float p=leaving ? float(t-l.in-l.hold)/l.out : t<l.in ? 1.f-float(t)/l.in : 0.f;
    p=p*p*(3-2*p);
    const auto& e=leaving ? l.exit : l.enter;
    float shift=(e=="slide" || e=="slideFade" || e=="wipe") ? (leaving?-p:p) : 0;
    float scale=1;
    if (e=="zoomIn") scale=1+(leaving?1.f:-1.f)*p;
    if (e=="zoomOut") scale=1+(leaving?-1.f:1.f)*p;
    float alpha=(e=="fade" || e=="slideFade" || e=="zoomIn" || e=="zoomOut") ? 1-p : 1;
    int angle=l.skew ? l.skew : (l.enter=="wipe" || l.exit=="wipe" ? -12 : 0);
    f={l.x+l.w*.5f+l.dx*shift,l.y+l.h*.5f+l.dy*shift,l.w*scale,l.h*scale,
       std::tan(angle*.01745329252f),alpha*l.opacity*.01f};
    return f.alpha>0;
}
}
