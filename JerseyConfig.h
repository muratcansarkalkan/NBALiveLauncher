#pragma once
#include <string>
#include <set>
#include <map>
namespace JerseyConfig {
inline char Lower(char c) { return c >= 'A' && c <= 'Z' ? char(c+32) : c; }
inline bool KeyChar(char c) { c=Lower(c); return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'; }
struct Config {
    std::set<std::string> numbers2005;
    std::set<std::string> nobOnLower;
};
// Parse the original flat schema or the new sectioned schema, never a mixture.
// A failed parse leaves the caller's configuration unchanged.
inline bool Parse(const std::string& s, Config& config) {
    size_t p=0;
    if(s.compare(0,3,"\xef\xbb\xbf")==0) p=3;
    auto ws=[&](){while(p<s.size() && (s[p]==' '||s[p]=='\t'||s[p]=='\r'||s[p]=='\n')) ++p;};
    auto take=[&](char c){ws(); if(p==s.size()||s[p]!=c)return false; ++p;return true;};
    auto key=[&](std::string& k){
        if(!take('"'))return false;
        k.clear();
        while(p<s.size()&&KeyChar(s[p])) { if(k.size()>=63)return false; k+=Lower(s[p++]); }
        return !k.empty()&&p<s.size()&&s[p++]=='"'&&take(':');
    };
    auto boolean=[&](bool& v){ws();if(s.compare(p,4,"true")==0){p+=4;v=true;return true;}if(s.compare(p,5,"false")==0){p+=5;v=false;return true;}return false;};
    auto entries=[&](std::set<std::string>& result){
        std::map<std::string,bool> values;
        if(!take('{'))return false;
        if(!take('}'))for(;;){std::string k;bool v;if(!key(k)||!boolean(v))return false;values[k]=v;if(take('}'))break;if(!take(','))return false;}
        result.clear();for(const auto& kv:values)if(kv.second)result.insert(kv.first);return true;
    };
    Config result;
    std::map<std::string,bool> flat;
    int mode=0; // 1=legacy flat, 2=sections
    std::set<std::string> sections;
    if(!take('{'))return false;
    if(!take('}'))for(;;){
        std::string k;if(!key(k))return false;ws();
        if(p<s.size()&&s[p]=='{'){
            if(mode==1||!sections.insert(k).second)return false;mode=2;
            if(k=="2005numbers"){if(!entries(result.numbers2005))return false;}
            else if(k=="nobonlower"){if(!entries(result.nobOnLower))return false;}
            else return false;
        }else{
            if(mode==2||k=="2005numbers"||k=="nobonlower")return false;mode=1;bool v;if(!boolean(v))return false;flat[k]=v;
        }
        if(take('}'))break;if(!take(','))return false;
    }
    ws();if(p!=s.size())return false;
    if(mode==1)for(const auto& kv:flat)if(kv.second)result.numbers2005.insert(kv.first);
    config.numbers2005.swap(result.numbers2005);config.nobOnLower.swap(result.nobOnLower);return true;
}
// Compatibility overload for callers that only implement legacy numbers.
inline bool Parse(const std::string& s,std::set<std::string>& enabled){Config c;if(!Parse(s,c))return false;enabled.swap(c.numbers2005);return true;}
}
