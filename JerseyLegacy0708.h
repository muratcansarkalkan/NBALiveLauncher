#pragma once
// Portable archive builder. All C++ storage is private to the plugin, never
// assigned to an EA asset object. Native VIV loading owns all native buffers.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
namespace JerseyLegacy0708 {
using Bytes=std::vector<unsigned char>;
using Entries=std::map<std::string,Bytes>;
constexpr size_t Limit=64u*1024u*1024u;
inline void Check(bool b,const char* why){if(!b)throw std::runtime_error(why);}
inline uint32_t U32(const Bytes& b,size_t p){Check(p<=b.size()&&b.size()-p>=4,"truncated LE word");return uint32_t(b[p])|uint32_t(b[p+1])<<8|uint32_t(b[p+2])<<16|uint32_t(b[p+3])<<24;}
inline uint32_t BE(const Bytes& b,size_t p){Check(p<=b.size()&&b.size()-p>=4,"truncated BE word");return uint32_t(b[p])<<24|uint32_t(b[p+1])<<16|uint32_t(b[p+2])<<8|uint32_t(b[p+3]);}
inline void Put(Bytes& b,size_t p,uint32_t v,bool big=false){Check(p<=b.size()&&b.size()-p>=4,"write outside buffer");for(unsigned i=0;i<4;++i)b[p+i]=static_cast<unsigned char>(v>>(8*(big?3-i:i)));}
inline size_t Align(size_t n,size_t a){return (n+a-1)/a*a;}
inline Bytes Slice(const Bytes& b,size_t p,size_t n){Check(p<=b.size()&&n<=b.size()-p,"truncated data");return Bytes(b.begin()+p,b.begin()+p+n);}
inline std::string Lower(std::string s){for(auto& c:s)if(c>='A'&&c<='Z')c+=32;return s;}
inline Entries Parse(const Bytes& b,const char* magic){
    Check(b.size()>=16&&b.size()<=Limit&&memcmp(b.data(),magic,4)==0,"invalid archive");
    // Some FSH tools append bytes outside the logical archive. Never use
    // that trailer as an entry or allow an entry to cross the declared end.
    size_t logical=U32(b,4),count=BE(b,8),end=BE(b,12),p=16;
    Check(logical>=16&&logical<=b.size(),"invalid archive length");
    Check(count&&count<=1024&&end>=16&&end<=logical,"invalid directory");
    Entries result;std::vector<std::pair<size_t,size_t>> ranges;
    for(size_t i=0;i<count;++i){Check(p<=end&&end-p>=9,"truncated directory");size_t o=BE(b,p),n=BE(b,p+4);p+=8;size_t q=p;while(q<end&&b[q])++q;Check(q<end&&q>p&&q-p<256,"bad name");std::string name=Lower(std::string(b.begin()+p,b.begin()+q));p=q+1;
        Check(n&&o>=end&&o<=logical&&n<=logical-o,"bad entry extent");Check(result.emplace(name,Slice(b,o,n)).second,"duplicate entry");ranges.emplace_back(o,o+n);
    }
    std::sort(ranges.begin(),ranges.end());for(size_t i=1;i<ranges.size();++i)Check(ranges[i-1].second<=ranges[i].first,"overlapping entries");return result;
}
inline const Bytes& Get(const Entries& e,const std::string& n){auto i=e.find(n);Check(i!=e.end(),("missing "+n).c_str());return i->second;}
inline Bytes Decode(const Bytes& b){if(b.size()<2||b[0]!=0x10||b[1]!=0xfb)return b;Check(b.size()>=6,"RefPack header");size_t len=(size_t(b[2])<<16)|(size_t(b[3])<<8)|b[4];Bytes out;out.reserve(len);size_t p=5;auto next=[&](){Check(p<b.size(),"RefPack truncated");return unsigned(b[p++]);};while(p<b.size()){
    unsigned c=next(),lit=0,n=0,d=0;if(c>=0xfc)lit=c&3;else if(c>=0xe0)lit=((c&31)<<2)+4;else if(c>=0xc0){unsigned a=next(),z=next(),k=next();lit=c&3;n=((c&12)<<6)+k+5;d=((c&16)<<12)+(a<<8)+z+1;}else if(c>=0x80){unsigned a=next(),z=next();lit=a>>6;n=(c&63)+4;d=((a&63)<<8)+z+1;}else{unsigned a=next();lit=c&3;n=((c&28)>>2)+3;d=((c&96)<<3)+a+1;}
    Check(lit<=b.size()-p&&out.size()+lit+n<=len,"RefPack range");out.insert(out.end(),b.begin()+p,b.begin()+p+lit);p+=lit;if(n){Check(d&&d<=out.size(),"RefPack distance");while(n--)out.push_back(out[out.size()-d]);}if(c>=0xfc){Check(out.size()==len,"RefPack length");return out;}}
    throw std::runtime_error("RefPack terminator missing");
}
// Literal-only RefPack, accepted by the same decompressor as native assets.
inline Bytes Encode(const Bytes& b){Check(b.size()<0x1000000,"FSH too large");Bytes o={0x10,0xfb,static_cast<unsigned char>(b.size()>>16),static_cast<unsigned char>(b.size()>>8),static_cast<unsigned char>(b.size())};size_t p=0;while(b.size()-p>=4){size_t n=(std::min)(size_t(112),(b.size()-p)/4*4);o.push_back(static_cast<unsigned char>(0xe0+(n-4)/4));o.insert(o.end(),b.begin()+p,b.begin()+p+n);p+=n;}o.push_back(static_cast<unsigned char>(0xfc+b.size()-p));o.insert(o.end(),b.begin()+p,b.end());return o;}
using Ordered=std::vector<std::pair<std::string,Bytes>>;
inline Bytes Build(const Ordered& e,bool big){size_t header=24;for(auto& x:e)header+=9+x.first.size();size_t alignment=big?128:16;Bytes b(Align(header,alignment));memcpy(b.data(),big?"BIGF":"ShpF",4);Put(b,8,uint32_t(e.size()),true);Put(b,12,uint32_t(header),true);size_t p=16;for(auto& x:e){size_t off=Align(b.size(),alignment);Check(off+x.second.size()<=Limit,"generated archive too large");b.resize(off);b.insert(b.end(),x.second.begin(),x.second.end());Put(b,p,uint32_t(off),true);Put(b,p+4,uint32_t(x.second.size()),true);p+=8;memcpy(b.data()+p,x.first.c_str(),x.first.size()+1);p+=x.first.size()+1;}memcpy(b.data()+p,big?"L234":"G427",4);b[p+7]=big?1:0;Put(b,4,uint32_t(b.size()));return b;}
inline Bytes Fsh(const Ordered& e){return Encode(Build(e,false));}
struct Rect{unsigned x,y,w,h;};
inline Rect ReadRect(const Bytes& b,size_t p){Rect r{U32(b,p),U32(b,p+4),U32(b,p+8),U32(b,p+12)};Check(r.w&&r.h&&r.w<=4096&&r.h<=4096&&r.x<=4096&&r.y<=4096,"invalid rectangle");return r;}
inline void WriteRect(Bytes& b,size_t p,Rect r){Put(b,p,r.x);Put(b,p+4,r.y);Put(b,p+8,r.w);Put(b,p+12,r.h);}
inline size_t Meta(const Bytes& b,size_t len){size_t m=U32(b,4);Check(m>=32&&m<=b.size()&&len<=b.size()-m&&U32(b,m)==0x17c&&U32(b,m+4)==len&&U32(b,m+8)==32&&U32(b,m+24)==2,"unsupported placement metadata");return m;}
inline void Names(Bytes& b){size_t p=b.size();b.resize(Align(p+16+36,16));Put(b,p,0x16f);Put(b,p+8,16);Put(b,p+12,36);const char names[]=",buni,buni,buni,buni,buni,buni,buni";static_assert(sizeof(names)==36,"names");memcpy(b.data()+p+16,names,sizeof(names));}
inline Bytes StripMeta(const Bytes& s,bool reflection){size_t p=U32(s,4);Check(s.size()>=32,"invalid shape");if(!p)return s;Check(p>=32&&p<=s.size(),"bad metadata start");Bytes b=Slice(s,0,p);if(reflection){Names(b);}else Put(b,4,0);return b;}
struct Layout {std::array<Rect,3> back,front;}; // right, left, center
inline std::array<Rect,3> Region(const Bytes& size,const Bytes& nreg){size_t m=Meta(size,80),n=Meta(nreg,80);unsigned ox=U32(size,m+16),oy=U32(size,m+20);Check(ox<=4096&&oy<=4096,"invalid size origin");std::array<Rect,3> r;for(size_t i=0;i<3;++i){r[i]=ReadRect(nreg,n+32+i*16);r[i].x+=ox;r[i].y+=oy;}return r;}
// 06 maps a stamped _nreg texture onto the area described by the _size
// shape header and metadata origin. Convert edges to base texture pixels,
// not just the unscaled stamp rectangle. Only use for reconstructed bases.
inline std::array<Rect,3> ReconstructedRegion(const Bytes& size,const Bytes& nreg){
    size_t m=Meta(size,80),n=Meta(nreg,80);
    unsigned ox=U32(size,m+16),oy=U32(size,m+20);
    unsigned sw=U32(size,24),sh=U32(size,28),nw=U32(nreg,24),nh=U32(nreg,28);
    Check(ox<=4096&&oy<=4096&&sw&&sh&&nw&&nh&&sw<=4096&&sh<=4096&&nw<=4096&&nh<=4096,"invalid reconstructed projection dimensions");
    auto edge=[](unsigned p,unsigned target,unsigned source){return unsigned((uint64_t(p)*target+source/2)/source);};
    std::array<Rect,3> r;
    for(unsigned i=0;i<3;++i){auto v=ReadRect(nreg,n+32+i*16);
        Check(v.x<=nw&&v.y<=nh&&v.w<=nw-v.x&&v.h<=nh-v.y,"stamp outside original nreg");
        unsigned x=edge(v.x,sw,nw),y=edge(v.y,sh,nh),right=edge(v.x+v.w,sw,nw),bottom=edge(v.y+v.h,sh,nh);
        Check(right>x&&bottom>y,"zero reconstructed digit size");
        r[i]={ox+x,oy+y,right-x,bottom-y};
    }return r;
}
inline bool HasBaseMetadata(const Bytes& b){size_t m=U32(b,4);return m>=32&&m<=b.size()&&b.size()-m>=176;}
struct Atlas {unsigned w=128,h=64;};
constexpr uint32_t AtlasMagic=0x35414a4eu; // NJA5, private marker in generated names padding
inline Bytes ConvertBase(const Bytes& b,const Layout& l,Atlas atlas){
    Check(b.size()>=32&&(U32(b,0)&0x1000000u)==0,"special vertical scaling flag unsupported");
    size_t m=U32(b,4);Bytes result;Rect full{};
    if(HasBaseMetadata(b)){
        m=Meta(b,176);result=Slice(b,0,m);result.resize(m+144);
        std::copy(b.begin()+m,b.begin()+m+32,result.begin()+m);full=ReadRect(b,m+160);
    }else{
        // Custom editor output: the DXT3 base's metadata was stripped but
        // the original next-chunk pointer survived. Reconstruct only this
        // known three-level DXT3 layout, never silently accept arbitrary data.
        unsigned w=U32(b,24),h=U32(b,28);
        Check((U32(b,0)&255)==0x61&&U32(b,8)==32&&w>=16&&h>=16&&w<=4096&&h<=4096,"unsupported missing base metadata");
        size_t expected=32;for(unsigned i=0;i<3;++i)expected+=size_t(( (w>>i)+3)/4)*(((h>>i)+3)/4)*16;
        Check(m==expected&&U32(b,12)==m&&b.size()<=m&&m-b.size()<=16&&b.size()>=48,"unsupported truncated base texture");
        result=b;
        // The supplied custom FSH lacks the last BC2 block of its lowest mip.
        // Replicate the previous block for that missing edge block only.
        if(b.size()!=m){Check(m-b.size()==16,"partial base texture block");result.insert(result.end(),b.end()-16,b.end());}
        result.resize(m+144);Put(result,m,0x17c);Put(result,m+8,32);Put(result,m+24,2);full={0,0,w,h};
    }
    Put(result,m+4,144);Put(result,m+12,112);Put(result,m+16,l.back[0].x);Put(result,m+20,l.back[0].y);Put(result,m+28,14);
    for(size_t i=0;i<3;++i){WriteRect(result,m+32+i*16,l.back[i]);WriteRect(result,m+80+i*16,l.front[i]);}
    WriteRect(result,m+128,full);Names(result);
    if(atlas.w!=128||atlas.h!=64){Check(result.size()>=m+208,"atlas marker range");Put(result,m+196,AtlasMagic);Put(result,m+200,atlas.w);Put(result,m+204,atlas.h);}return result;
}
struct Digit{unsigned w,h;Bytes pixels;};
// Decode legacy uncompressed BGRA and BC1/DXT1 and BC2/DXT3 into the common BGRA canvas.
inline std::array<unsigned char,4> Color565(unsigned v){
    unsigned r=(v>>11)&31,g=(v>>5)&63,b=v&31;
    return {static_cast<unsigned char>((b<<3)|(b>>2)),static_cast<unsigned char>((g<<2)|(g>>4)),static_cast<unsigned char>((r<<3)|(r>>2)),255};
}
inline Digit ReadDigit(const Bytes& b){
    unsigned format=U32(b,0)&255,w=U32(b,24),h=U32(b,28),p=U32(b,8);
    const std::string detail="format="+std::to_string(format)+" size="+std::to_string(w)+"x"+std::to_string(h)+" pixelOffset="+std::to_string(p)+" shapeBytes="+std::to_string(b.size());
    Check(w&&h&&w<=512&&h<=512&&p>=32&&p<=b.size(),("invalid digit dimensions/header: "+detail).c_str());
    if(format==0x7d)return {w,h,Slice(b,p,size_t(w)*h*4)};
    Check(format==0x60||format==0x61,("unsupported digit pixel format: "+detail).c_str());
    size_t bw=(w+3)/4,bh=(h+3)/4;
    const bool dxt3=format==0x61;
    const size_t blockBytes=dxt3?16:8;
    Check(bw*bh*blockBytes<=b.size()-p,("truncated compressed digit: "+detail).c_str());
    Digit d{w,h,Bytes(size_t(w)*h*4)};
    for(size_t by=0;by<bh;++by)for(size_t bx=0;bx<bw;++bx){
        size_t block=p+(by*bw+bx)*blockBytes;
        size_t q=block+(dxt3?8:0);unsigned a=b[q]|unsigned(b[q+1])<<8,c=b[q+2]|unsigned(b[q+3])<<8;
        std::array<std::array<unsigned char,4>,4> palette{};palette[0]=Color565(a);palette[1]=Color565(c);
        if(dxt3||a>c){for(unsigned k=0;k<3;++k){palette[2][k]=static_cast<unsigned char>((2*palette[0][k]+palette[1][k])/3);palette[3][k]=static_cast<unsigned char>((palette[0][k]+2*palette[1][k])/3);}palette[2][3]=palette[3][3]=255;}
        else {for(unsigned k=0;k<3;++k)palette[2][k]=static_cast<unsigned char>((unsigned(palette[0][k])+palette[1][k])/2);palette[2][3]=255;}
        uint32_t bits=U32(b,q+4);
        for(unsigned y=0;y<4;++y)for(unsigned x=0;x<4;++x){size_t px=bx*4+x,py=by*4+y;if(px>=w||py>=h)continue;const auto& color=palette[(bits>>(2*(y*4+x)))&3];auto* pixel=d.pixels.data()+(py*w+px)*4;memcpy(pixel,color.data(),4);
            if(dxt3){unsigned i=y*4+x;pixel[3]=static_cast<unsigned char>(((b[block+i/2]>>(4*(i%2)))&15)*17);}}
    }
    return d;
}
inline Digit NamedDigit(const Entries& digits,const std::string& name){try{return ReadDigit(Get(digits,name));}catch(const std::exception& e){throw std::runtime_error(name+": "+e.what());}}

inline Bytes Shape(unsigned w,unsigned h){Bytes b(Align(32+size_t(w)*h*4+8,16));Put(b,0,0x17d);Put(b,8,32);Put(b,12,w*h*4+8);Put(b,24,w);Put(b,28,h);return b;}
inline unsigned Scale(unsigned x,unsigned a,unsigned b){Check(b&&a&&x<=4096&&a<=4096,"invalid scale");return (x*a+b/2)/b;}
// The native UV routine projects a fixed 128x64 reference canvas. For larger
// artwork retain every pixel, expand the canvas to a power of two, and have
// the runtime hook adjust the UV scale/offset by reference/actual dimensions.
inline Rect Project(const std::array<Rect,3>& r,const Rect& backRef,unsigned slot,bool reconstructed=false){
    auto v=r[slot];const auto& origin=r[1];const auto& ref=r[reconstructed?0:1];Check(v.x>=origin.x&&v.y>=origin.y,"negative number position");
    return {Scale(v.x-origin.x,backRef.w,ref.w),Scale(v.y-origin.y,backRef.h,ref.h),Scale(v.w,backRef.w,ref.w),Scale(v.h,backRef.h,ref.h)};
}
inline Atlas ChooseAtlas(const Layout& l,bool reconstructed=false){Atlas a;for(const auto* side:{&l.back,&l.front})for(unsigned slot=0;slot<3;++slot){auto r=Project(*side,l.back[reconstructed?0:1],slot,reconstructed);Check(r.w&&r.h,"zero scaled digit");while(a.w<r.x+r.w)a.w*=2;while(a.h<r.y+r.h)a.h*=2;}Check(a.w<=512&&a.h<=512&&size_t(a.w)*a.h*8*101<Limit-1024*1024,"number atlas too large");return a;}
inline void Place(Bytes& dest,const Digit& d,Rect r,Atlas a){Check(r.w&&r.h&&r.x<=a.w&&r.y<=a.h&&r.w<=a.w-r.x&&r.h<=a.h-r.y,"digit placement outside atlas");for(unsigned j=0;j<r.h;++j)for(unsigned i=0;i<r.w;++i){size_t s=(size_t(j)*d.h/r.h*d.w+size_t(i)*d.w/r.w)*4;size_t t=32+(size_t(r.y+j)*a.w+r.x+i)*4;memcpy(dest.data()+t,d.pixels.data()+s,4);}}
inline Bytes Number(const std::array<Digit,10>& d,const std::array<Rect,3>& r,const Rect& backRef,const std::string& n,Atlas a,bool reconstructed=false){Bytes b=Shape(a.w,a.h);auto stamp=[&](unsigned slot,char digit){Place(b,d[digit-'0'],Project(r,backRef,slot,reconstructed),a);};if(n.size()==1)stamp(2,n[0]);else{stamp(1,n[0]);stamp(0,n[1]);}return b;}
// Portable UV math shared with runtime. Native matrices use the same values.
inline void AdjustUV(float* scale,float* offset,float* matrix,Atlas a){const float x=128.0f/a.w,y=64.0f/a.h;scale[0]*=x;scale[1]*=y;offset[0]*=x;offset[1]*=y;matrix[0]=scale[0];matrix[5]=scale[1];matrix[8]=offset[0];matrix[9]=offset[1];}
// Return false for native/non-legacy archives. Invalid legacy assets throw.
inline bool Convert(const Bytes& src,const std::string& code,Bytes& output){auto a=Parse(src,"BIGF");if(!a.count(code+"_num.fsh")||!a.count(code+"_size.fsh")||!a.count(code+"_nreg.fsh"))return false;
    auto base=Parse(Decode(Get(a,code+".fsh")),"ShpF");auto refl=Parse(Decode(Get(a,code+"r.fsh")),"ShpF");auto digits=Parse(Decode(Get(a,code+"_num.fsh")),"ShpF");auto size=Parse(Decode(Get(a,code+"_size.fsh")),"ShpF");auto nreg=Parse(Decode(Get(a,code+"_nreg.fsh")),"ShpF");const auto& buni=Get(base,"texture0:buni");const bool reconstruct=!HasBaseMetadata(buni);
    auto region=[&](const char* name){return reconstruct?ReconstructedRegion(Get(size,name),Get(nreg,name)):Region(Get(size,name),Get(nreg,name));};
    Layout l{region("texture1:back"),region("texture1:frnt")};
    if(reconstruct){unsigned w=U32(buni,24),h=U32(buni,28);for(const auto* side:{&l.back,&l.front})for(auto r:*side)Check(r.x<=w&&r.y<=h&&r.w<=w-r.x&&r.h<=h-r.y,"reconstructed number outside base texture");}
    Atlas atlas=ChooseAtlas(l,reconstruct);Bytes jersey=ConvertBase(buni,l,atlas);std::array<Digit,10> back,front;
    for(unsigned i=0;i<10;++i){auto s=std::to_string(i);back[i]=NamedDigit(digits,"nbk"+s);front[i]=NamedDigit(digits,"nfr"+s);}
    Ordered entries;entries.emplace_back(code+"r.fsh",Fsh({{"texture0:bunir",StripMeta(Get(refl,"texture0:bunir"),true)}}));
    for(int i=99;i>=-1;--i){std::string n=i<0?"00":std::to_string(i);entries.emplace_back(code+"nbk"+n+".fsh",Fsh({{"texture1:back",Number(back,l.back,l.back[reconstruct?0:1],n,atlas,reconstruct)},{"texture1:j05front",Number(front,l.front,l.back[reconstruct?0:1],n,atlas,reconstruct)}}));}
    entries.emplace_back(code+"blet.fsh",Fsh({{"texture0:blet",StripMeta(Get(base,"texture0:blet"),false)}}));entries.emplace_back(code+".fsh",Fsh({{"texture0:buni",std::move(jersey)}}));
    output=Build(entries,true);return true;
}
}
