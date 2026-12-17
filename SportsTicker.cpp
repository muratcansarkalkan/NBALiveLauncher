#include "SportsTicker.h"
#include "PopupFont.h"
#include "PopupTheme.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace sportsticker {
namespace {

struct Vertex { float x, y, z, rhw; D3DCOLOR color; };
struct Item {
    std::string label, text, detail;
    std::string away, awayScore, home, homeScore, awayImage, homeImage, image, performer;
    bool score = false, game = false;
    float width = 0;
};
struct Layer {
    std::string id, scope, type, binding, text, image, fit, align;
    float x=0, y=0, width=20, height=20, fontHeight=17;
    int z=0, opacity=255, fontWeight=600;
    bool visible=true;
    std::string textTransform="none";
    std::string overflowMode="compress";
    D3DCOLOR color=0xFFFFFFFFu;
};
struct Frame {
    float referenceWidth=1280, referenceHeight=720;
    float barWidth=1280, barHeight=43, labelWidth=200;
    float scoreCardWidth=465, newsCardWidth=620;
    float offsetX=0, offsetY=0;
    std::string anchor="center", scaleMode="contain";
};
struct TickerBounds {
    float referenceWidth=1280, referenceHeight=720;
    float x=0, y=677, width=1280, height=43, contentX=219;
    float scoreCardWidth=465, newsCardWidth=620;
    std::string scaleMode="contain", verticalAnchor="bottom";
};
struct Region {
    float x,y,width,height;
    Region(float px=0,float py=0,float w=0,float h=0):x(px),y(py),width(w),height(h){}
};
struct TickerStyle {
    std::string mode = "scroll";
    std::string title = "LIVE  |  SPORTS";
    float barHeight = 43, labelWidth = 151, speed = 70;
    float scoreHoldSeconds = 5, newsHoldSeconds = 5;
    float scoreFontHeight = 17, newsFontHeight = 17;
    float scoreAwayTeamWidth = 50, scoreAwayScoreWidth = 36;
    float scoreHomeTeamWidth = 50, scoreHomeScoreWidth = 36;
    float scoreGap = 9, scoreImageWidth = 0, newsImageWidth = 0;
    float transitionMilliseconds = 300;
    float performerHoldSeconds=4, slideSpeed=45;
    std::string performerMode="off";
    Region contentRegion, leagueRegion, imageRegion;
    std::string scoreAwayTeamAlign = "left", scoreAwayScoreAlign = "center";
    std::string scoreHomeTeamAlign = "left", scoreHomeScoreAlign = "center";
    std::string scoreFontFace = "Arial", newsFontFace = "Arial";
    std::string scoreFontFile, newsFontFile, scoreImage, newsImage;
    std::string scoreAwayImage, scoreHomeImage;
    float scoreCardWidth=465, newsCardWidth=620;
    std::vector<Layer> layers;
    std::vector<Layer> classicLayers;
    Frame wideFrame, classicFrame;
    TickerBounds bounds;
    bool hasBounds=false;
    bool hasFrames=false;
    bool hasClassicLayers=false;
    D3DCOLOR backgroundColor = 0xF0101C2B, titleColor = 0xFF203A56;
    D3DCOLOR scoreColor = 0xFFE94D58, newsColor = 0xFF4EC5EB;
    D3DCOLOR scoreTextColor = 0xFFFFFFFF, newsTextColor = 0xFFFFFFFF;
    D3DCOLOR scoreDetailColor = 0xFFAFC0D0, newsDetailColor = 0xFFAFC0D0;
};
TickerStyle style;
const std::vector<Layer>* renderLayers=&style.layers;
const char* activeFontPrefix="layer_";
float activeScoreCardWidth=465,activeNewsCardWidth=620;
std::vector<Item> items;
std::string feedPath;
std::string configPath;
std::string currentTheme;
FILETIME feedWriteTime = {};
FILETIME configWriteTime = {};
DWORD lastPoll = 0;
DWORD lastConfigPoll = 0;
DWORD lastFrame = 0;
float scroll = 0.0f;
size_t flipIndex = 0;
DWORD flipStarted = 0;
DWORD previousFlipStarted = 0;
DWORD transitionStarted = 0;
size_t previousFlipIndex = 0;
bool performerPhase=false, previousPerformerPhase=false;
bool visible = false;
bool keyWasDown = false;
bool feedPaused = false;
bool fontDirty = false;
std::vector<std::string> failedImages;
std::vector<std::string> loadedImages;
std::map<std::string,std::pair<unsigned,unsigned>> sourceImageSizes;

void LogImageFailure(const std::string& path)
{
    if (configPath.empty() || failedImages.size() >= 16 ||
        std::find(failedImages.begin(), failedImages.end(), path) != failedImages.end()) return;
    failedImages.push_back(path);
    const std::string logPath=configPath.substr(0,configPath.find_last_of("\\/")+1)+"ticker_image.log";
    FILE* log=std::fopen(logPath.c_str(),"a");
    if (!log) return;
    std::fprintf(log,"Image %s: %s\n",path.c_str(),popup::GetLastError());
    std::fclose(log);
}

void Rectangle(IDirect3DDevice9* device, float l, float t, float r, float b,
    D3DCOLOR color, float raster)
{
    const Vertex v[4] = {
        {l * raster, t * raster, 0, 1, color},
        {r * raster, t * raster, 0, 1, color},
        {l * raster, b * raster, 0, 1, color},
        {r * raster, b * raster, 0, 1, color}
    };
    device->SetTexture(0, nullptr);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
    device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
    device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(Vertex));
}

void TextLeft(IDirect3DDevice9* device, const char* value, float x, float y,
    float height, D3DCOLOR color, float raster, float horizontalScale = 1.0f)
{
    popupfont::DrawLeft(device, value, x * raster, y * raster,
        height * raster, color, horizontalScale);
}

bool SafeAsset(const std::string& path)
{
    return !path.empty() && path.size() < 180 && path.find("..") == std::string::npos &&
        path.find(':') == std::string::npos && path[0] != '/' && path[0] != '\\';
}

std::pair<unsigned,unsigned> SourceImageSize(const std::string& path,
    unsigned fallbackWidth,unsigned fallbackHeight)
{
    const auto cached=sourceImageSizes.find(path);
    if (cached!=sourceImageSizes.end()) return cached->second;
    std::pair<unsigned,unsigned> result(fallbackWidth,fallbackHeight);
    if (!configPath.empty()) {
        std::string full=configPath.substr(0,configPath.find_last_of("\\/")+1)+path;
        for (char& c:full) if (c=='/') c='\\';
        FILE* file=std::fopen(full.c_str(),"rb");
        if (file) {
            unsigned char header[24]={};
            if (std::fread(header,1,sizeof(header),file)==sizeof(header) &&
                std::memcmp(header,"\x89PNG\r\n\x1a\n",8)==0 &&
                std::memcmp(header+12,"IHDR",4)==0) {
                const auto be32=[&](int at) -> unsigned {
                    return (static_cast<unsigned>(header[at])<<24)|
                        (static_cast<unsigned>(header[at+1])<<16)|
                        (static_cast<unsigned>(header[at+2])<<8)|header[at+3];
                };
                const unsigned w=be32(16),h=be32(20);
                if (w && h && w<=7680 && h<=4320) result={w,h};
            }
            std::fclose(file);
        }
    }
    sourceImageSizes[path]=result;
    return result;
}

void Image(IDirect3DDevice9* device, const char* theme, const std::string& path,
    float x, float y, float w, float h, float raster,
    const std::string& fitMode="contain", unsigned opacity=255)
{
    if (w <= 0 || h <= 0 || !SafeAsset(path)) return;
    IDirect3DTexture9* texture = popup::GetOverlayTexture(device, theme, "ticker", path.c_str());
    if (!texture) { LogImageFailure(path); return; }
    D3DSURFACE_DESC desc = {};
    if (FAILED(texture->GetLevelDesc(0, &desc)) || !desc.Height || !desc.Width) return;
    const auto source=SourceImageSize(path,desc.Width,desc.Height);
    if (!configPath.empty() && loadedImages.size() < 16 &&
        std::find(loadedImages.begin(),loadedImages.end(),path)==loadedImages.end()) {
        loadedImages.push_back(path);
        const std::string logPath=configPath.substr(0,configPath.find_last_of("\\/")+1)+"ticker_image.log";
        if (FILE* log=std::fopen(logPath.c_str(),"a")) {
            std::fprintf(log,"Loaded image %s: source %u x %u, texture %u x %u.\n",
                path.c_str(),source.first,source.second,desc.Width,desc.Height);
            std::fclose(log);
        }
    }
    const float sourceW=static_cast<float>(source.first),sourceH=static_cast<float>(source.second);
    const float fit=(std::min)(w/sourceW,h/sourceH);
    const float tw=fitMode=="contain" ? sourceW*fit : w;
    const float th=fitMode=="contain" ? sourceH*fit : h;
    float u0=0,v0=0,u1=1,v1=1;
    if (fitMode=="cover") {
        const float visibleW=w/h*sourceH;
        const float visibleH=h/w*sourceW;
        if (visibleW<sourceW) {u0=(1-visibleW/sourceW)*.5f;u1=1-u0;}
        else if (visibleH<sourceH) {v0=(1-visibleH/sourceH)*.5f;v1=1-v0;}
    }
    const float l = (x + (w - tw) * 0.5f) * raster;
    const float t = (y + (h - th) * 0.5f) * raster;
    struct TV { float x,y,z,rhw; D3DCOLOR color; float u,v; };
    const TV v[4] = {
        {l,t,0,1,(opacity<<24)|0xFFFFFFu,u0,v0},
        {l+tw*raster,t,0,1,(opacity<<24)|0xFFFFFFu,u1,v0},
        {l,t+th*raster,0,1,(opacity<<24)|0xFFFFFFu,u0,v1},
        {l+tw*raster,t+th*raster,0,1,(opacity<<24)|0xFFFFFFu,u1,v1}
    };
    device->SetTexture(0, texture);
    device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    device->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_MODULATE);
    device->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    device->SetTextureStageState(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
    device->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_MODULATE);
    device->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);
    device->SetTextureStageState(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE);
    device->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE);
    device->SetTextureStageState(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE);
    device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,v,sizeof(TV));
}

void TextCell(IDirect3DDevice9* device, const std::string& value, float x,
    float y, float w, float height, const std::string& align, D3DCOLOR color,
    float raster, float horizontalScale=1.0f)
{
    const float measured = popupfont::Measure(value.c_str(), height)*horizontalScale;
    const float compression = measured > w && measured > 0 ?
        (std::max)(0.45f,w / measured) : 1.0f;
    const float drawn = measured * compression;
    const float origin = align == "right" ? x + w - drawn :
        align == "center" ? x + (w - drawn) * 0.5f : x;
    TextLeft(device,value.c_str(),origin,y,height,color,raster,compression*horizontalScale);
}

bool GameIsFocused()
{
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

void UpdateKey()
{
    const bool down = GameIsFocused() && (GetAsyncKeyState(VK_F7) & 0x8000);
    if (down && !keyWasDown) {
        visible = !visible;
        lastFrame = GetTickCount();
        lastPoll = 0;
    }
    keyWasDown = down;
}

std::string Trim(const std::string& input)
{
    const size_t begin = input.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return {};
    const size_t end = input.find_last_not_of(" \t\r\n");
    return input.substr(begin, end - begin + 1);
}

void SetTheme(const char* themeName)
{
    const std::string theme = themeName ? themeName : "";
    if (theme == currentTheme) return;
    currentTheme = theme;
    failedImages.clear();
    loadedImages.clear();
    sourceImageSizes.clear();
    items.clear();
    feedWriteTime = {};
    feedPaused = false;
    configWriteTime = {};
    lastPoll = 0;
    lastConfigPoll = 0;
    style = TickerStyle();
    scroll = 0;
    flipIndex = 0;
    flipStarted = 0;
    transitionStarted = 0;
    feedPath.clear();
    configPath.clear();
    if (theme.empty() || theme.find("..") != std::string::npos ||
        theme.find_first_of("/\\:") != std::string::npos) return;
    char path[MAX_PATH] = {};
    if (!GetModuleFileNameA(nullptr, path, MAX_PATH)) return;
    char* slash = std::strrchr(path, '\\');
    if (!slash) return;
    *(slash + 1) = 0;
    const std::string dir = std::string(path) + "assets\\popups\\" + theme + "\\ticker\\";
    feedPath = dir + "feed.txt";
    configPath = dir + "ticker.json";
}

size_t JsonValue(const std::string& data, const char* key)
{
    // A quoted value can equal a key name (for example "type": "image").
    // Only accept the token when the next non-whitespace character is ':'.
    const std::string token = std::string("\"") + key + "\"";
    size_t pos = 0;
    while ((pos = data.find(token,pos)) != std::string::npos) {
        const size_t colon = data.find_first_not_of(" \t\r\n",pos + token.size());
        if (colon != std::string::npos && data[colon] == ':')
            return data.find_first_not_of(" \t\r\n",colon + 1);
        pos += token.size();
    }
    return std::string::npos;
}

float JsonNumber(const std::string& data, const char* key, float fallback,
    float low, float high)
{
    const size_t pos = JsonValue(data, key);
    if (pos == std::string::npos) return fallback;
    char* end = nullptr;
    const float value = std::strtof(data.c_str() + pos, &end);
    return end == data.c_str() + pos || !std::isfinite(value) || value < low || value > high
        ? fallback : value;
}

std::string JsonString(const std::string& data, const char* key,
    const std::string& fallback, size_t limit = 180)
{
    const size_t pos = JsonValue(data,key);
    if (pos == std::string::npos || data[pos] != '"') return fallback;
    const size_t end = data.find('"',pos + 1);
    if (end == std::string::npos || end - pos > limit + 1) return fallback;
    return data.substr(pos + 1,end - pos - 1);
}

std::string JsonAlign(const std::string& data,const char* key,
    const std::string& fallback)
{
    const std::string value = JsonString(data,key,fallback,12);
    return value == "left" || value == "center" || value == "right" ? value : fallback;
}

D3DCOLOR JsonColor(const std::string& data, const char* key, D3DCOLOR fallback)
{
    const size_t pos = JsonValue(data, key);
    if (pos == std::string::npos || data[pos] != '"' || pos + 8 >= data.size() ||
        data[pos + 1] != '#') return fallback;
    const std::string value = data.substr(pos + 2, 6);
    if (data[pos + 8] != '"' ||
        value.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
        return fallback;
    return 0xFF000000u | std::strtoul(value.c_str(), nullptr, 16);
}

std::string JsonObject(const std::string& json,const char* key)
{
    const size_t value=JsonValue(json,key);
    if (value==std::string::npos || json[value]!='{') return {};
    bool quoted=false,escaped=false;
    int depth=0;
    for (size_t i=value;i<json.size();++i) {
        const char c=json[i];
        if (escaped) { escaped=false; continue; }
        if (quoted && c=='\\') { escaped=true; continue; }
        if (c=='"') { quoted=!quoted; continue; }
        if (quoted) continue;
        if (c=='{') ++depth;
        else if (c=='}' && --depth==0) return json.substr(value,i-value+1);
    }
    return {};
}

Frame ParseFrame(const std::string& json,const Frame& fallback)
{
    Frame frame=fallback;
    frame.referenceWidth=JsonNumber(json,"referenceWidth",frame.referenceWidth,320,7680);
    frame.referenceHeight=JsonNumber(json,"referenceHeight",frame.referenceHeight,240,4320);
    frame.barWidth=JsonNumber(json,"barWidth",frame.barWidth,100,7680);
    frame.barHeight=JsonNumber(json,"barHeight",frame.barHeight,24,150);
    frame.labelWidth=JsonNumber(json,"labelWidth",frame.labelWidth,40,400);
    frame.scoreCardWidth=JsonNumber(json,"scoreCardWidth",frame.scoreCardWidth,80,1800);
    frame.newsCardWidth=JsonNumber(json,"newsCardWidth",frame.newsCardWidth,80,1800);
    frame.offsetX=JsonNumber(json,"offsetX",frame.offsetX,-1000,1000);
    frame.offsetY=JsonNumber(json,"offsetY",frame.offsetY,-1000,1000);
    frame.anchor=JsonString(json,"anchor",frame.anchor,12);
    if (frame.anchor!="left" && frame.anchor!="center" && frame.anchor!="right")
        frame.anchor=fallback.anchor;
    frame.scaleMode=JsonString(json,"scaleMode",frame.scaleMode,12);
    if (frame.scaleMode!="contain" && frame.scaleMode!="fixed")
        frame.scaleMode=fallback.scaleMode;
    return frame;
}

TickerBounds ParseBounds(const std::string& json)
{
    TickerBounds b;
    b.referenceWidth=JsonNumber(json,"referenceWidth",b.referenceWidth,320,7680);
    b.referenceHeight=JsonNumber(json,"referenceHeight",b.referenceHeight,240,4320);
    b.x=JsonNumber(json,"x",b.x,-7680,7680);
    b.y=JsonNumber(json,"y",b.y,-4320,4320);
    b.width=JsonNumber(json,"width",b.width,1,7680);
    b.height=JsonNumber(json,"height",b.height,1,4320);
    b.contentX=JsonNumber(json,"contentX",b.contentX,0,7680);
    b.scoreCardWidth=JsonNumber(json,"scoreCardWidth",b.scoreCardWidth,1,7680);
    b.newsCardWidth=JsonNumber(json,"newsCardWidth",b.newsCardWidth,1,7680);
    b.scaleMode=JsonString(json,"scaleMode",b.scaleMode,12);
    if (b.scaleMode!="contain" && b.scaleMode!="fixed" && b.scaleMode!="stretch")
        b.scaleMode="contain";
    b.verticalAnchor=JsonString(json,"verticalAnchor",b.verticalAnchor,12);
    if (b.verticalAnchor!="top" && b.verticalAnchor!="center" && b.verticalAnchor!="bottom")
        b.verticalAnchor="bottom";
    return b;
}

Region ParseRegion(const std::string& json,const char* key,const Region& fallback)
{
    const std::string object=JsonObject(json,key);
    if (object.empty()) return fallback;
    Region r=fallback;
    r.x=JsonNumber(object,"x",r.x,-7680,7680);
    r.y=JsonNumber(object,"y",r.y,-4320,4320);
    r.width=JsonNumber(object,"width",r.width,1,7680);
    r.height=JsonNumber(object,"height",r.height,1,4320);
    return r;
}

std::vector<Layer> ParseLayers(const std::string& json,const char* arrayKey="layers")
{
    std::vector<Layer> result;
    const size_t key=json.find(std::string("\"")+arrayKey+"\"");
    if (key==std::string::npos) return result;
    const size_t start=json.find('[',key+std::strlen(arrayKey)+2);
    if (start==std::string::npos) return result;
    bool quoted=false,escaped=false;
    int depth=0;
    size_t begin=std::string::npos;
    for (size_t i=start+1;i<json.size() && result.size()<256;++i) {
        const char c=json[i];
        if (escaped) { escaped=false; continue; }
        if (quoted && c=='\\') { escaped=true; continue; }
        if (c=='"') { quoted=!quoted; continue; }
        if (quoted) continue;
        if (c==']' && depth==0) break;
        if (c=='{') { if (depth++==0) begin=i; continue; }
        if (c!='}' || depth<=0 || --depth!=0 || begin==std::string::npos) continue;
        const std::string obj=json.substr(begin,i-begin+1);
        Layer l;
        l.id=JsonString(obj,"id","");
        l.scope=JsonString(obj,"scope","score",12);
        l.type=JsonString(obj,"type","text",12);
        if ((l.scope!="bar" && l.scope!="score" && l.scope!="news") ||
            (l.type!="rectangle" && l.type!="image" && l.type!="text")) continue;
        l.binding=JsonString(obj,"binding","");
        l.text=JsonString(obj,"text","");
        l.image=JsonString(obj,"image","");
        l.fit=JsonString(obj,"fit","contain",12);
        l.align=JsonAlign(obj,"alignment","left");
        l.x=JsonNumber(obj,"x",0,-7680,7680);
        l.y=JsonNumber(obj,"y",0,-4320,4320);
        l.width=JsonNumber(obj,"width",20,1,7680);
        l.height=JsonNumber(obj,"height",20,1,4320);
        l.fontHeight=JsonNumber(obj,"fontHeight",17,6,300);
        l.fontWeight=static_cast<int>(JsonNumber(obj,"fontWeight",600,100,900));
        l.textTransform=JsonString(obj,"textTransform","none",12);
        l.overflowMode=JsonString(obj,"overflowMode","compress",12);
        if (l.overflowMode!="slide") l.overflowMode="compress";
        l.z=static_cast<int>(JsonNumber(obj,"z",0,-100,100));
        l.opacity=static_cast<int>(JsonNumber(obj,"opacity",255,0,255));
        const size_t v=JsonValue(obj,"visible");
        l.visible=v==std::string::npos || obj.compare(v,5,"false")!=0;
        l.color=JsonColor(obj,"color",0xFFFFFFFFu);
        result.push_back(l);
    }
    std::stable_sort(result.begin(),result.end(),[](const Layer& a,const Layer& b){return a.z<b.z;});
    return result;
}

void PollConfig(DWORD now)
{
    if (now - lastConfigPoll < 1000) return;
    lastConfigPoll = now;
    if (configPath.empty()) return;
    WIN32_FILE_ATTRIBUTE_DATA data = {};
    if (!GetFileAttributesExA(configPath.c_str(), GetFileExInfoStandard, &data)) {
        if (configWriteTime.dwLowDateTime || configWriteTime.dwHighDateTime) {
            configWriteTime = {};
            style = TickerStyle();
        }
        return;
    }
    if (CompareFileTime(&configWriteTime, &data.ftLastWriteTime) == 0) return;
    FILE* file = std::fopen(configPath.c_str(), "rb");
    if (!file) return;
    std::string json;
    char buffer[1024];
    while (!std::feof(file) && json.size() <= 65536) {
        const size_t n = std::fread(buffer, 1, sizeof(buffer), file);
        json.append(buffer, n);
        if (!n) break;
    }
    std::fclose(file);
    if (json.empty() || json.size() > 65536) return;
    TickerStyle next;
    const size_t mode = JsonValue(json, "mode");
    if (mode != std::string::npos && json.compare(mode, 6, "\"flip\"") == 0)
        next.mode = "flip";
    next.title = JsonString(json,"title",next.title,30);
    next.barHeight = JsonNumber(json, "barHeight", next.barHeight, 24, 150);
    next.labelWidth = JsonNumber(json, "labelWidth", next.labelWidth, 40, 400);
    next.speed = JsonNumber(json, "scrollSpeed", next.speed, 10, 500);
    next.scoreHoldSeconds = JsonNumber(json, "scoreHoldSeconds", next.scoreHoldSeconds, 1, 30);
    next.newsHoldSeconds = JsonNumber(json, "newsHoldSeconds", next.newsHoldSeconds, 1, 30);
    next.scoreFontHeight = JsonNumber(json, "scoreFontHeight", next.scoreFontHeight, 8, 54);
    next.newsFontHeight = JsonNumber(json, "newsFontHeight", next.newsFontHeight, 8, 54);
    next.scoreAwayTeamWidth = JsonNumber(json,"scoreAwayTeamWidth",next.scoreAwayTeamWidth,12,240);
    next.scoreAwayScoreWidth = JsonNumber(json,"scoreAwayScoreWidth",next.scoreAwayScoreWidth,12,240);
    next.scoreHomeTeamWidth = JsonNumber(json,"scoreHomeTeamWidth",next.scoreHomeTeamWidth,12,240);
    next.scoreHomeScoreWidth = JsonNumber(json,"scoreHomeScoreWidth",next.scoreHomeScoreWidth,12,240);
    next.scoreGap = JsonNumber(json,"scoreGap",next.scoreGap,0,60);
    next.scoreImageWidth = JsonNumber(json,"scoreImageWidth",next.scoreImageWidth,0,90);
    next.newsImageWidth = JsonNumber(json,"newsImageWidth",next.newsImageWidth,0,90);
    next.transitionMilliseconds = JsonNumber(json,"transitionMilliseconds",next.transitionMilliseconds,0,1500);
    next.performerHoldSeconds=JsonNumber(json,"performerHoldSeconds",4,1,30);
    next.slideSpeed=JsonNumber(json,"slideSpeed",45,1,500);
    next.performerMode=JsonString(json,"performerMode","off",12);
    if (next.performerMode!="together" && next.performerMode!="rotate") next.performerMode="off";
    next.scoreAwayTeamAlign = JsonAlign(json,"scoreAwayTeamAlign",next.scoreAwayTeamAlign);
    next.scoreAwayScoreAlign = JsonAlign(json,"scoreAwayScoreAlign",next.scoreAwayScoreAlign);
    next.scoreHomeTeamAlign = JsonAlign(json,"scoreHomeTeamAlign",next.scoreHomeTeamAlign);
    next.scoreHomeScoreAlign = JsonAlign(json,"scoreHomeScoreAlign",next.scoreHomeScoreAlign);
    next.scoreFontFace = JsonString(json,"scoreFontFace",next.scoreFontFace,40);
    next.newsFontFace = JsonString(json,"newsFontFace",next.newsFontFace,40);
    next.scoreFontFile = JsonString(json,"scoreFontFile",next.scoreFontFile);
    next.newsFontFile = JsonString(json,"newsFontFile",next.newsFontFile);
    next.scoreImage = JsonString(json,"scoreImage",next.scoreImage);
    next.scoreAwayImage = JsonString(json,"scoreAwayImage",next.scoreAwayImage);
    next.scoreHomeImage = JsonString(json,"scoreHomeImage",next.scoreHomeImage);
    next.newsImage = JsonString(json,"newsImage",next.newsImage);
    next.scoreCardWidth=JsonNumber(json,"scoreCardWidth",next.scoreCardWidth,80,1800);
    next.newsCardWidth=JsonNumber(json,"newsCardWidth",next.newsCardWidth,80,1800);
    next.layers=ParseLayers(json);
    std::stable_sort(next.layers.begin(),next.layers.end(),
        [](const Layer& a,const Layer& b) { return a.z < b.z; });
    const std::string bounds=JsonObject(json,"tickerBounds");
    if (!bounds.empty()) { next.bounds=ParseBounds(bounds); next.hasBounds=true; }
    const std::string regions=JsonObject(json,"flipBounds");
    const float contentX=next.hasBounds ? next.bounds.contentX : next.labelWidth;
    const float barWidth=next.hasBounds ? next.bounds.width : 1280;
    const float barHeight=next.hasBounds ? next.bounds.height : next.barHeight;
    float leagueX=contentX,leagueWidth=90;
    for (const Layer& layer:next.layers)
        if (layer.binding=="league" && (layer.scope=="score" || layer.scope=="news")) {
            leagueX=(std::min)(leagueX,contentX+layer.x);
            leagueWidth=(std::max)(leagueWidth,contentX+layer.x+layer.width-leagueX);
        }
    next.contentRegion=ParseRegion(regions,"content",{contentX,0,(std::max)(1.0f,barWidth-contentX),barHeight});
    next.leagueRegion=ParseRegion(regions,"league",{leagueX,0,leagueWidth,barHeight});
    next.imageRegion=ParseRegion(regions,"image",{contentX,0,(std::max)(1.0f,barWidth-contentX),barHeight});
    next.hasClassicLayers=json.find("\"classicLayers\"")!=std::string::npos;
    next.classicLayers=ParseLayers(json,"classicLayers");
    std::stable_sort(next.classicLayers.begin(),next.classicLayers.end(),
        [](const Layer& a,const Layer& b) { return a.z < b.z; });
    const std::string frames=JsonObject(json,"frames");
    if (!frames.empty()) {
        const std::string wide=JsonObject(frames,"wide");
        const std::string classic=JsonObject(frames,"classic");
        if (!wide.empty() && !classic.empty()) {
            Frame classicDefault;
            classicDefault.referenceWidth=1024; classicDefault.referenceHeight=768;
            classicDefault.barWidth=960; classicDefault.barHeight=50;
            next.wideFrame=ParseFrame(wide,Frame());
            next.classicFrame=ParseFrame(classic,classicDefault);
            next.hasFrames=true;
        }
    }
    next.backgroundColor = JsonColor(json, "backgroundColor", next.backgroundColor);
    next.titleColor = JsonColor(json, "titleColor", next.titleColor);
    next.scoreColor = JsonColor(json, "scoreColor", next.scoreColor);
    next.newsColor = JsonColor(json, "newsColor", next.newsColor);
    next.scoreTextColor = JsonColor(json, "scoreTextColor", next.scoreTextColor);
    next.newsTextColor = JsonColor(json, "newsTextColor", next.newsTextColor);
    next.scoreDetailColor = JsonColor(json, "scoreDetailColor", next.scoreDetailColor);
    next.newsDetailColor = JsonColor(json, "newsDetailColor", next.newsDetailColor);
    if (next.mode != style.mode || next.performerMode!=style.performerMode) {
        scroll=0;flipStarted=0;previousFlipStarted=0;transitionStarted=0;
        performerPhase=previousPerformerPhase=false;
    }
    style = next;
    fontDirty = true;
    configWriteTime = data.ftLastWriteTime;
    const std::string logPath=configPath.substr(0,configPath.find_last_of("\\/")+1)+"ticker_image.log";
    if (FILE* log=std::fopen(logPath.c_str(),"a")) {
        std::fprintf(log,"Loaded ticker.json %s: %zu layers; bounds %g,%g %gx%g on %gx%g (%s).\n",
            configPath.c_str(),style.layers.size(),style.bounds.x,style.bounds.y,
            style.bounds.width,style.bounds.height,style.bounds.referenceWidth,
            style.bounds.referenceHeight,style.hasBounds ? "unified":"legacy");
        std::fclose(log);
    }
}

void PollFeed(DWORD now)
{
    if (now - lastPoll < 1000) return;
    lastPoll = now;
    if (feedPath.empty()) return;
    WIN32_FILE_ATTRIBUTE_DATA data = {};
    if (!GetFileAttributesExA(feedPath.c_str(), GetFileExInfoStandard, &data)) {
        if (!items.empty()) { items.clear(); feedWriteTime = {}; scroll = 0; }
        feedPaused = false;
        return;
    }
    FILETIME currentTime = {};
    GetSystemTimeAsFileTime(&currentTime);
    ULARGE_INTEGER current = {}, modified = {};
    current.LowPart = currentTime.dwLowDateTime;
    current.HighPart = currentTime.dwHighDateTime;
    modified.LowPart = data.ftLastWriteTime.dwLowDateTime;
    modified.HighPart = data.ftLastWriteTime.dwHighDateTime;
    if (current.QuadPart > modified.QuadPart + 600ULL * 10000000ULL) {
        items.clear();
        feedPaused = true;
        return;
    }
    feedPaused = false;
    if (CompareFileTime(&feedWriteTime, &data.ftLastWriteTime) == 0) return;
    FILE* file = std::fopen(feedPath.c_str(), "rb");
    if (!file) return; // Atomic rename by the feed producer avoids partial reads.
    std::vector<Item> next;
    char line[1024];
    while (next.size() < 128 && std::fgets(line, sizeof(line), file)) {
        std::string row(line);
        if (row.find('\n') == std::string::npos && !std::feof(file)) {
            int ch;
            do { ch = std::fgetc(file); } while (ch != '\n' && ch != EOF);
            continue;
        }
        if (row.empty() || row[0] == '#') continue;
        std::vector<std::string> columns;
        size_t begin = 0;
        do {
            const size_t end = row.find('|',begin);
            columns.push_back(Trim(row.substr(begin,end == std::string::npos ?
                end : end - begin)));
            if (end == std::string::npos) break;
            begin = end + 1;
        } while (columns.size() < 9);
        if (columns.size() < 2) continue;
        const std::string type = columns[0];
        Item item;
        if (type.compare(0, 5, "GAME:") == 0 && columns.size() >= 6) {
            item.label = type.substr(5,12);
            item.score = item.game = true;
            item.away = columns[1]; item.awayScore = columns[2];
            item.home = columns[3]; item.homeScore = columns[4];
            item.detail = columns[5];
            if (columns.size() > 6) item.awayImage = columns[6];
            if (columns.size() > 7) item.homeImage = columns[7];
            if (columns.size() > 8) item.performer=columns[8];
            item.text = item.away + " " + item.awayScore + " - " + item.home + " " + item.homeScore;
        }
        else if (type == "SCORE" || type.compare(0, 6, "SCORE:") == 0) {
            item.label = type.size() > 6 ? type.substr(6, 12) : "SCORE";
            item.score = true;
        }
        else if (type == "NEWS" || type.compare(0, 5, "NEWS:") == 0) {
            item.label = type.size() > 5 ? type.substr(5, 12) : "NEWS";
            item.score = false;
        }
        else continue;
        if (!item.game) {
            item.text = columns[1];
            item.detail = columns.size() > 2 ? columns[2] : "";
            if (columns.size() > 3) item.image = columns[3];
        }
        // The existing popup font atlas covers printable ASCII. Strip control
        // and non-ASCII bytes until the renderer gains UTF-8 glyph support.
        for (std::string* s : {&item.text, &item.detail, &item.away,
                &item.awayScore, &item.home, &item.homeScore, &item.performer})
            for (char& c : *s) if (static_cast<unsigned char>(c) < 32 ||
                static_cast<unsigned char>(c) > 126) c = ' ';
        if (item.text.empty()) continue;
        item.width = 0;
        next.push_back(item);
    }
    std::fclose(file);
    const bool wasEmpty = items.empty();
    const Item oldCard=!items.empty() ? items[flipIndex%items.size()] : Item();
    items.swap(next);
    feedWriteTime = data.ftLastWriteTime;
    // Score and headline refreshes must not restart a long, ordered playlist.
    if (wasEmpty || items.empty()) {
        scroll = 0;
        flipIndex = 0;
        flipStarted = 0;
        transitionStarted = 0;
        previousFlipStarted=0;
        performerPhase=previousPerformerPhase=false;
    } else {
        flipIndex %= items.size();
        previousFlipIndex %= items.size();
        if (!items[flipIndex].game || items[flipIndex].performer.empty()) performerPhase=false;
        if (style.mode=="flip" && !oldCard.score && !items[flipIndex].score &&
            oldCard.text!=items[flipIndex].text) {
            // A refreshed headline is a new card, even if it kept its slot.
            flipStarted=now;
            transitionStarted=0;
        }
    }
}

void SelectItemFont(IDirect3DDevice9* device,const char* theme,const Item& item)
{
    popupfont::SelectFont(device,theme,item.score ? "score" : "news","ticker");
}

std::string LayerValue(const Layer& layer,const Item* item,const TickerStyle& cfg)
{
    const std::string& b=layer.binding;
    if (b=="title") return cfg.title;
    if (!item) return layer.text;
    if (b=="league") return item->label;
    if (b=="awayTeam") return item->away;
    if (b=="awayScore") return item->awayScore;
    if (b=="homeTeam") return item->home;
    if (b=="homeScore") return item->homeScore;
    if (b=="headline" || b=="scoreText") return item->text;
    if (b=="status" || b=="source") return item->detail;
    if (b=="performer") return item->performer;
    return layer.text;
}

void DrawLayer(IDirect3DDevice9* device,const char* theme,const Layer& layer,
    const Item* item,float originX,float originY,float sx,float sy,float raster,
    DWORD cardStart=0,DWORD cardHold=0)
{
    if (!layer.visible) return;
    const float x=originX+layer.x*sx,y=originY+layer.y*sy;
    const float w=layer.width*sx,h=layer.height*sy;
    const D3DCOLOR color=(layer.color&0xFFFFFFu)|
        (static_cast<D3DCOLOR>(layer.opacity)<<24);
    if (layer.type=="rectangle") {
        Rectangle(device,x,y,x+w,y+h,color,raster);
        return;
    }
    if (layer.type=="image") {
        std::string path=layer.image;
        if (item && layer.binding=="awayImage" && !item->awayImage.empty())
            path=item->awayImage;
        if (item && layer.binding=="homeImage" && !item->homeImage.empty())
            path=item->homeImage;
        if (item && layer.binding=="externalImage" && !item->image.empty())
            path=item->image;
        Image(device,theme,path,x,y,w,h,raster,layer.fit,layer.opacity);
        return;
    }
    std::string value=LayerValue(layer,item,style);
    if (layer.textTransform=="uppercase")
        for (char& c:value) c=static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (layer.textTransform=="lowercase")
        for (char& c:value) c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (value.empty()) return;
    const std::string fontId=std::string(activeFontPrefix)+layer.id;
    if (!popupfont::SelectFont(device,theme,fontId.c_str(),"ticker"))
        popupfont::SelectFont(device,theme,item && item->score ? "score":"news","ticker");
    const float fontH=layer.fontHeight*sy;
    const float horizontalScale=sx/sy;
    const float measured=popupfont::Measure(value.c_str(),fontH)*horizontalScale;
    const bool slide=layer.overflowMode=="slide" && measured>w;
    const float compression=!slide && measured>w && measured>0 ?
        (std::max)(.35f,w/measured):1.0f;
    const float occupied=measured*compression;
    float start=layer.align=="right" ? x+w-occupied :
        layer.align=="center" ? x+(w-occupied)*.5f : x;
    RECT oldClip={}; DWORD oldEnabled=FALSE;
    if (slide) {
        device->GetScissorRect(&oldClip);
        device->GetRenderState(D3DRS_SCISSORTESTENABLE,&oldEnabled);
        D3DVIEWPORT9 viewport={};device->GetViewport(&viewport);
        RECT field={static_cast<LONG>(viewport.X+x*raster),static_cast<LONG>(viewport.Y+y*raster),
            static_cast<LONG>(viewport.X+(x+w)*raster),static_cast<LONG>(viewport.Y+(y+h)*raster)};
        if (oldEnabled) {
            field.left=(std::max)(field.left,oldClip.left);
            field.top=(std::max)(field.top,oldClip.top);
            field.right=(std::min)(field.right,oldClip.right);
            field.bottom=(std::min)(field.bottom,oldClip.bottom);
        }
        if (field.right<=field.left || field.bottom<=field.top) return;
        device->SetScissorRect(&field);
        device->SetRenderState(D3DRS_SCISSORTESTENABLE,TRUE);
        const float distance=measured-w;
        float offset=0;
        if (cardStart && cardHold) {
            // Hold the beginning for one second, traverse during the middle,
            // then hold the end for the final second. Very short cards stay put.
            if (cardHold>2000) {
                const DWORD elapsed=GetTickCount()-cardStart;
                const float progress=(std::min)(1.0f,
                    (elapsed>1000 ? elapsed-1000 : 0)/static_cast<float>(cardHold-2000));
                offset=distance*progress;
            }
        } else {
            const float travel=distance/(std::max)(1.0f,style.slideSpeed*sx);
            const float phase=std::fmod(GetTickCount()/1000.0f,travel+2.0f);
            offset=(std::min)(distance,(std::max)(0.0f,phase-1.0f)*style.slideSpeed*sx);
        }
        start=x-offset;
    }
    TextLeft(device,value.c_str(),start,y+(h-fontH)*.5f,fontH,color,raster,
        compression*horizontalScale);
    if (slide) {
        device->SetScissorRect(&oldClip);
        device->SetRenderState(D3DRS_SCISSORTESTENABLE,oldEnabled);
    }
}

void DrawScope(IDirect3DDevice9* device,const char* theme,const char* scope,
    const Item* item,float x,float y,float sx,float sy,float raster,int barPass=0)
{
    for (const Layer& layer:*renderLayers)
        if (layer.scope==scope && (barPass==0 ||
            (barPass<0 ? layer.z<=0 : layer.z>0)) &&
            ((layer.binding!="performer" && layer.binding!="performerBackground") ||
             (style.performerMode=="together" && item && !item->performer.empty())))
            DrawLayer(device,theme,layer,item,x,y,sx,sy,raster);
}

float ItemWidth(const Item& item,float sx,float sy)
{
    if (!renderLayers->empty() && (item.game || !item.score))
        return (item.score ? activeScoreCardWidth:activeNewsCardWidth)*sx;
    const float h=(item.score ? style.scoreFontHeight : style.newsFontHeight)*sy;
    const float horizontalScale=sx/sy;
    const float tag=popupfont::Measure(item.label.c_str(),h)*horizontalScale;
    const float detail=popupfont::Measure(item.detail.c_str(),h)*horizontalScale;
    if (item.game) return tag+detail+(style.scoreAwayTeamWidth+
        style.scoreAwayScoreWidth+style.scoreHomeTeamWidth+
        style.scoreHomeScoreWidth+style.scoreGap*7+style.scoreImageWidth*
        (SafeAsset(style.scoreImage) ? 3 : 2))*sx+38*sx;
    return tag+popupfont::Measure(item.text.c_str(),h)*horizontalScale+detail+
        (item.score ? style.scoreImageWidth : style.newsImageWidth)*sx+78*sx;
}

void DrawItem(IDirect3DDevice9* device,const char* theme,const Item& item,
    float x,float y,float sx,float sy,float raster,float right,bool fitToScreen)
{
    if (!renderLayers->empty() && (item.game || !item.score)) {
        DrawScope(device,theme,item.score ? "score":"news",&item,x,y,sx,sy,raster);
        return;
    }
    SelectItemFont(device,theme,item);
    const float h=(item.score ? style.scoreFontHeight : style.newsFontHeight)*sy;
    const float horizontalScale=sx/sy;
    const float gap=(item.game ? style.scoreGap : 13)*sx;
    const D3DCOLOR accent=item.score ? style.scoreColor : style.newsColor;
    const D3DCOLOR body=item.score ? style.scoreTextColor : style.newsTextColor;
    const D3DCOLOR detail=item.score ? style.scoreDetailColor : style.newsDetailColor;
    const float textY=y+12*sy;
    const float imgY=y+5*sy;
    const float imgH=(std::max)(h,(style.barHeight-10)*sy);
    if (item.game) {
        const float imageW=style.scoreImageWidth*sx;
        if (imageW && SafeAsset(style.scoreImage)) {
            Image(device,theme,style.scoreImage,x,imgY,imageW,imgH,raster);
            x+=imageW+gap;
        }
        TextLeft(device,item.label.c_str(),x,textY,h,accent,raster,horizontalScale);
        x+=popupfont::Measure(item.label.c_str(),h)*horizontalScale+gap;
        Image(device,theme,item.awayImage.empty() ? style.scoreAwayImage : item.awayImage,
            x,imgY,imageW,imgH,raster);
        if (imageW) x+=imageW+gap;
        TextCell(device,item.away,x,textY,style.scoreAwayTeamWidth*sx,h,
            style.scoreAwayTeamAlign,body,raster,horizontalScale);
        x+=(style.scoreAwayTeamWidth+style.scoreGap)*sx;
        TextCell(device,item.awayScore,x,textY,style.scoreAwayScoreWidth*sx,h,
            style.scoreAwayScoreAlign,body,raster,horizontalScale);
        x+=(style.scoreAwayScoreWidth+style.scoreGap)*sx;
        Image(device,theme,item.homeImage.empty() ? style.scoreHomeImage : item.homeImage,
            x,imgY,imageW,imgH,raster);
        if (imageW) x+=imageW+gap;
        TextCell(device,item.home,x,textY,style.scoreHomeTeamWidth*sx,h,
            style.scoreHomeTeamAlign,body,raster,horizontalScale);
        x+=(style.scoreHomeTeamWidth+style.scoreGap)*sx;
        TextCell(device,item.homeScore,x,textY,style.scoreHomeScoreWidth*sx,h,
            style.scoreHomeScoreAlign,body,raster,horizontalScale);
        x+=(style.scoreHomeScoreWidth+style.scoreGap)*sx;
        TextLeft(device,item.detail.c_str(),x,textY,h,detail,raster,horizontalScale);
    } else {
        const float imageW=(item.score ? style.scoreImageWidth : style.newsImageWidth)*sx;
        const std::string& path=item.image.empty() ?
            (item.score ? style.scoreImage : style.newsImage) : item.image;
        if (imageW) { Image(device,theme,path,x,imgY,imageW,imgH,raster); x+=imageW+gap; }
        TextLeft(device,item.label.c_str(),x,textY,h,accent,raster,horizontalScale);
        x+=popupfont::Measure(item.label.c_str(),h)*horizontalScale+gap;
        const float textWidth=popupfont::Measure(item.text.c_str(),h)*horizontalScale;
        const float detailWidth=popupfont::Measure(item.detail.c_str(),h)*horizontalScale;
        const float fit=fitToScreen && textWidth+detailWidth>0 ?
            (std::max)(0.5f,(std::min)(1.0f,(right-x-40*sx)/(textWidth+detailWidth))) : 1.0f;
        TextLeft(device,item.text.c_str(),x,textY,h,body,raster,fit*horizontalScale);
        x+=textWidth*fit+gap;
        TextLeft(device,item.detail.c_str(),x,textY,h,detail,raster,fit*horizontalScale);
    }
}

} // namespace

void Render(IDirect3DDevice9* device, const char* themeName,
    float renderTargetScale, bool inGame)
{
    UpdateKey();
    if (!visible || !inGame || !device || !themeName || !*themeName) return;
    SetTheme(themeName);
    const DWORD now = GetTickCount();
    PollConfig(now);
    PollFeed(now);
    if (fontDirty) {
        popupfont::Reload(device,themeName,"ticker");
        fontDirty = false;
    }
    D3DVIEWPORT9 viewport = {};
    if (FAILED(device->GetViewport(&viewport)) || !viewport.Width || !viewport.Height)
        return;
    const float raster = renderTargetScale > 0 ? renderTargetScale : 1.0f;
    const float width = viewport.Width / raster;
    const float height = viewport.Height / raster;
    const bool classic=!style.hasBounds && style.hasFrames && width/height<1.5f;
    const Frame& frame=classic ? style.classicFrame:style.wideFrame;
    renderLayers=classic && style.hasClassicLayers ?
        &style.classicLayers:&style.layers;
    activeFontPrefix=style.hasBounds ? "layer_" : style.hasFrames ?
        (classic && style.hasClassicLayers ? "c_":"w_") : "layer_";
    activeScoreCardWidth=style.hasBounds ? style.bounds.scoreCardWidth :
        style.hasFrames ? frame.scoreCardWidth:style.scoreCardWidth;
    activeNewsCardWidth=style.hasBounds ? style.bounds.newsCardWidth :
        style.hasFrames ? frame.newsCardWidth:style.newsCardWidth;
    const float scale=style.hasBounds ?
        (style.bounds.scaleMode=="fixed" ? (std::min)(1.0f,
            (std::min)(width/style.bounds.referenceWidth,height/style.bounds.referenceHeight)) :
            (std::min)(width/style.bounds.referenceWidth,height/style.bounds.referenceHeight)) :
        style.hasFrames ?
        (frame.scaleMode=="fixed" ? (std::min)(1.0f,
            (std::min)(width/frame.barWidth,height/frame.barHeight)) :
            (std::min)(width/frame.referenceWidth,height/frame.referenceHeight)) :
        (std::min)(width/1280.0f,height/720.0f);
    if (scale <= 0) return;
    const bool stretch=style.hasBounds && style.bounds.scaleMode=="stretch";
    const float sx=stretch ? width/style.bounds.referenceWidth : scale;
    const float sy=stretch ? height/style.bounds.referenceHeight : scale;
    const float barHeight=(style.hasBounds ? style.bounds.height :
        style.hasFrames ? frame.barHeight:style.barHeight)*sy;
    const float barWidth=style.hasBounds ? style.bounds.width*sx :
        style.hasFrames ? (std::min)(width,frame.barWidth*sx):width;
    const float anchored=frame.anchor=="left" ? 0 :
        frame.anchor=="right" ? width-barWidth : (width-barWidth)*0.5f;
    const float barLeft=style.hasBounds ?
        (width-style.bounds.referenceWidth*sx)*.5f+style.bounds.x*sx :
        style.hasFrames ? (std::max)(0.0f,
        (std::min)(width-barWidth,anchored+frame.offsetX*sx)):0.0f;
    const float barRight=barLeft+barWidth;
    const float top=style.hasBounds ?
        (style.bounds.verticalAnchor=="top" ? 0.0f :
         style.bounds.verticalAnchor=="bottom" ? height-style.bounds.referenceHeight*sy :
         (height-style.bounds.referenceHeight*sy)*.5f)+style.bounds.y*sy :
        style.hasFrames ? (std::max)(0.0f,
        (std::min)(height-barHeight,height-barHeight-frame.offsetY*sy)):
        height-barHeight;
    const float bottom=top+barHeight;
    float labelWidth=(style.hasBounds ? style.bounds.contentX :
        style.hasFrames ? frame.labelWidth:style.labelWidth)*sx;
    const auto clipRect=[&](float l,float t,float r,float b) {
        const float cl=(std::max)(0.0f,(std::min)(width,l));
        const float ct=(std::max)(0.0f,(std::min)(height,t));
        const float cr=(std::max)(cl,(std::max)(0.0f,(std::min)(width,r)));
        const float cb=(std::max)(ct,(std::max)(0.0f,(std::min)(height,b)));
        RECT rect={static_cast<LONG>(viewport.X+cl*raster),
            static_cast<LONG>(viewport.Y+ct*raster),
            static_cast<LONG>(viewport.X+cr*raster),
            static_cast<LONG>(viewport.Y+cb*raster)};
        return rect;
    };
    IDirect3DStateBlock9* state = nullptr;
    if (FAILED(device->CreateStateBlock(D3DSBT_ALL, &state))) return;
    state->Capture();
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    device->SetRenderState(D3DRS_ZENABLE, FALSE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device->SetRenderState(D3DRS_LIGHTING, FALSE);
    device->SetVertexShader(nullptr);
    device->SetPixelShader(nullptr);
    device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    // The title's measured text needs room even when the chosen font/theme
    // renders wider than the default. Clamp to keep a content area visible.
    const bool fontReady = popupfont::Begin(device, themeName);
    if (fontReady && renderLayers->empty() && !style.hasBounds)
        labelWidth = (std::max)(labelWidth,
            popupfont::Measure(style.title.c_str(), 17 * scale) + 32 * scale);
    if (!style.hasBounds) labelWidth = (std::min)(labelWidth, barWidth * 0.70f);
    if (renderLayers->empty() && !style.hasBounds) {
        Rectangle(device, barLeft, top, barRight, bottom, style.backgroundColor, raster);
        Rectangle(device, barLeft, top, barRight, top + 3 * sy, style.scoreColor, raster);
    }
    if (renderLayers->empty() && !style.hasBounds)
        Rectangle(device,barLeft,top,barLeft+labelWidth,bottom,style.titleColor,raster);
    else {
        RECT barClip=clipRect(barLeft,top,barRight,bottom);
        device->SetScissorRect(&barClip);
        device->SetRenderState(D3DRS_SCISSORTESTENABLE,TRUE);
        DrawScope(device,themeName,"bar",nullptr,barLeft,top,sx,sy,raster,-1);
    }

    // Reuse the scoreboard's cached font atlas, so reset/hot reload remain
    // under the current renderer's ownership.
    if (fontReady) {
        RECT titleClip=clipRect(barLeft,top,barLeft+labelWidth,bottom);
        device->SetScissorRect(&titleClip);
        device->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
        if (renderLayers->empty() && !style.hasBounds)
            TextLeft(device, style.title.c_str(), barLeft+16 * sx,
                top + 12 * sy, 17 * sy, 0xFFFFFFFFu, raster,sx/sy);
        RECT clip=clipRect(barLeft+labelWidth,top,barRight,bottom);
        device->SetScissorRect(&clip);
        device->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
        const float left = barLeft+labelWidth + (style.hasBounds ? 0.0f : 19 * sx);
        float total = 0;
        for (Item& item : items) {
            SelectItemFont(device,themeName,item);
            item.width=ItemWidth(item,sx,sy);
            total += item.width;
        }
        const float elapsed = lastFrame ? (std::min<DWORD>)(now - lastFrame, 100) / 1000.0f : 0;
        lastFrame = now;
        if (total > 0) {
            if (style.mode == "flip") {
                if (!flipStarted) flipStarted = now;
                flipIndex %= items.size();
                const bool canRotate=style.performerMode=="rotate" &&
                    items[flipIndex].game && !items[flipIndex].performer.empty();
                const DWORD hold = static_cast<DWORD>((performerPhase && canRotate ?
                    style.performerHoldSeconds : items[flipIndex].score ?
                    style.scoreHoldSeconds : style.newsHoldSeconds) * 1000);
                if (now - flipStarted >= hold) {
                    previousFlipIndex = flipIndex;
                    previousPerformerPhase=performerPhase;
                    previousFlipStarted=flipStarted;
                    if (canRotate && !performerPhase) performerPhase=true;
                    else {
                        performerPhase=false;
                        flipIndex=(flipIndex+1)%items.size();
                    }
                    flipStarted = now;
                    transitionStarted = now;
                }
            } else {
                scroll += elapsed * style.speed * sx;
                if (scroll >= total) scroll = std::fmod(scroll, total);
            }
            if (style.mode == "flip") {
                const float duration=style.transitionMilliseconds;
                if (!renderLayers->empty() && style.hasBounds) {
                    const bool transitioning=duration>0 && transitionStarted &&
                        now-transitionStarted<duration &&
                        (items.size()>1 || previousPerformerPhase!=performerPhase);
                    const float progress=transitioning ? (now-transitionStarted)/duration : 1.0f;
                    const Item& current=items[flipIndex];
                    const Item& previous=items[previousFlipIndex];
                    const bool hasPerformerBackground=std::any_of(renderLayers->begin(),renderLayers->end(),
                        [](const Layer& layer) { return layer.visible && layer.scope=="score" &&
                            layer.type=="image" && layer.binding=="performerBackground" &&
                            !layer.image.empty(); });
                    const bool imageChanged=previous.score!=current.score ||
                        (hasPerformerBackground && previousPerformerPhase!=performerPhase);
                    const bool leagueChanged=previous.label!=current.label;
                    const auto drawGroup=[&](const Item& card,bool performer,int group,float shift,
                                             DWORD cardStart) {
                        const Region& region=group==0 ? style.imageRegion :
                            group==1 ? style.leagueRegion : style.contentRegion;
                        RECT clip=clipRect(barLeft+region.x*sx,top+region.y*sy,
                            barLeft+(region.x+region.width)*sx,top+(region.y+region.height)*sy);
                        RECT bar=clipRect(barLeft,top,barRight,bottom);
                        clip.left=(std::max)(clip.left,bar.left);
                        clip.top=(std::max)(clip.top,bar.top);
                        clip.right=(std::min)(clip.right,bar.right);
                        clip.bottom=(std::min)(clip.bottom,bar.bottom);
                        if (clip.right<=clip.left || clip.bottom<=clip.top) return;
                        device->SetScissorRect(&clip);
                        for (const Layer& layer:*renderLayers) {
                            if (layer.scope!=(card.score ? "score":"news")) continue;
                            const bool background=((layer.type=="image" || layer.type=="rectangle") && layer.binding.empty()) ||
                                (layer.type=="image" && layer.binding=="performerBackground");
                            const int layerGroup=background ? 0 : layer.binding=="league" ? 1 : 2;
                            if (layerGroup!=group) continue;
                            if (layer.binding=="performer" || layer.binding=="performerBackground") {
                                if (style.performerMode=="off" || card.performer.empty() ||
                                    (style.performerMode=="rotate" && !performer)) continue;
                            } else if (performer && group==2) continue;
                            const DWORD hold=static_cast<DWORD>((performer ? style.performerHoldSeconds :
                                card.score ? style.scoreHoldSeconds : style.newsHoldSeconds)*1000);
                            DrawLayer(device,themeName,layer,&card,left,top+shift,sx,sy,raster,cardStart,hold);
                        }
                    };
                    for (int group=0;group<3;++group) {
                        const bool changed=group==0 ? imageChanged : group==1 ? leagueChanged : true;
                        if (transitioning && changed) {
                            drawGroup(previous,previousPerformerPhase,group,-barHeight*progress,previousFlipStarted);
                            drawGroup(current,performerPhase,group,barHeight*(1-progress),flipStarted);
                        } else drawGroup(current,performerPhase,group,0,flipStarted);
                    }
                } else if (duration > 0 && transitionStarted && now - transitionStarted < duration &&
                    items.size() > 1) {
                    const float progress=(now-transitionStarted)/duration;
                    DrawItem(device,themeName,items[previousFlipIndex],left,
                        top-barHeight*progress,sx,sy,raster,barRight,true);
                    DrawItem(device,themeName,items[flipIndex],left,
                        top+barHeight*(1-progress),sx,sy,raster,barRight,true);
                } else {
                    DrawItem(device,themeName,items[flipIndex],left,top,
                        sx,sy,raster,barRight,true);
                }
            } else {
                float x=left-scroll;
                for (int repeat=0;repeat<64 && x<barRight;++repeat) {
                    for (const Item& item:items) {
                        if (x+item.width>left && x<barRight)
                            DrawItem(device,themeName,item,x,top,sx,sy,raster,barRight,false);
                        x+=item.width;
                    }
                }
            }
        } else {
            TextLeft(device, feedPaused ? "Sports feed paused or outdated..." :
                "Waiting for sports feed...", left,
                top + 12 * sy, 17 * sy, 0xFFAFC0D0u, raster,sx/sy);
        }
        if (!renderLayers->empty()) {
            RECT barClip=clipRect(barLeft,top,barRight,bottom);
            device->SetScissorRect(&barClip);
            DrawScope(device,themeName,"bar",nullptr,barLeft,top,sx,sy,raster,1);
        }
    }
    state->Apply();
    state->Release();
}

} // namespace sportsticker
