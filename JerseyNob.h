#pragma once
#include <string>
#include <set>
#include "JerseyConfig.h"
namespace JerseyNob {
// Native selectors 0..7 all encode odd/even in the low bit.
inline unsigned Select(unsigned native, bool enabled) { return enabled && native<=7 ? 4u|(native&1u) : native; }
inline bool Code(const char* team,const char* suffix,std::string& out){
    if(!team||!suffix)return false;
    std::string code;
    for(const char* part:{team,suffix}){
        for(unsigned i=0;i<4;++i){char c=JerseyConfig::Lower(part[i]);if(!JerseyConfig::KeyChar(c))return false;code+=c;}
        if(part[4])return false;
    }
    out.swap(code);return true;
}
}
