#pragma once
// Runtime portrait compositor adapted from Creation Studio's PortraitRenderer.
#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <memory>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace nativeportrait {
using Bytes = std::vector<unsigned char>;
struct Invalid {};
struct Data {
    const Bytes& b;
    void need(size_t p, size_t n) const { if (p > b.size() || n > b.size()-p) throw Invalid(); }
    uint8_t u8(size_t p) const { need(p,1); return b[p]; }
    uint16_t u16(size_t p) const { return uint16_t(u8(p) | (uint16_t(u8(p+1))<<8)); }
    uint32_t u32(size_t p) const { return uint32_t(u16(p)) | (uint32_t(u16(p+2))<<16); }
    uint32_t be(size_t p) const { return (uint32_t(u8(p))<<24)|(uint32_t(u8(p+1))<<16)|(uint32_t(u8(p+2))<<8)|u8(p+3); }
    float f32(size_t p) const { uint32_t v=u32(p); float f; std::memcpy(&f,&v,4); if (!std::isfinite(f)) throw Invalid(); return f; }
    std::string str(size_t p) const { need(p,1); size_t e=p; while(e<b.size() && b[e]) ++e; if(e==b.size()) throw Invalid(); return std::string((const char*)&b[p],e-p); }
    bool has(size_t p, const char* s, size_t n) const { return p<=b.size() && n<=b.size()-p && std::memcmp(b.data()+p,s,n)==0; }
    Bytes sub(size_t p,size_t n) const { need(p,n); return Bytes(b.begin()+p,b.begin()+p+n); }
};
inline bool unpack(Bytes& b) {
    Data d{b}; size_t p=0; if(b.size()<2)return true;
    if (!(b[1]==0xfb && (b[0]&0x10))) { if(b.size()<6 || b[5]!=0xfb || !(b[4]&0x10)) return true; p=4; }
    const unsigned flags=d.u8(p); p+=2; int n=(flags&0x80)?4:3; uint32_t expected=0;
    for(int i=0;i<n;++i) expected=(expected<<8)|d.u8(p++);
    if(!expected || expected>64*1024*1024) throw Invalid(); if(flags&1) { d.need(p,n); p+=n; }
    Bytes out; out.reserve(expected);
    auto lit=[&](int len){ d.need(p,len); if(out.size()+len>expected+4096u)throw Invalid(); out.insert(out.end(),b.begin()+p,b.begin()+p+len); p+=len; };
    auto copy=[&](int distance,int len){ if(distance<=0 || size_t(distance)>out.size() || out.size()+len>expected+4096u)throw Invalid(); for(int i=0;i<len;++i)out.push_back(out[out.size()-distance]); };
    while(p<b.size() && out.size()<expected){ unsigned c=d.u8(p++); int l=0,len=0,dist=0;
        if(c<=0x7f){int x=d.u8(p++);l=c&3;len=((c&0x1c)>>2)+3;dist=((c&0x60)<<3)+x+1;}
        else if(c<=0xbf){int x=d.u8(p++),y=d.u8(p++);l=x>>6;len=(c&0x3f)+4;dist=((x&0x3f)<<8)+y+1;}
        else if(c<=0xdf){int x=d.u8(p++),y=d.u8(p++),z=d.u8(p++);l=c&3;len=((c&0x0c)<<6)+z+5;dist=((c&0x10)<<12)+(x<<8)+y+1;}
        else if(c<=0xfb){lit(((c&31)<<2)+4);continue;} else {lit(c&3);break;}
        lit(l);copy(dist,len);
    }
    if(out.size()<expected)throw Invalid();out.resize(expected);b.swap(out);return true;
}
inline bool load(const std::string& path,Bytes& b) {
    FILE* f=nullptr; if(fopen_s(&f,path.c_str(),"rb") || !f)return false;
    if(fseek(f,0,SEEK_END)!=0){fclose(f);return false;} long n=ftell(f); if(n<0 || n>128*1024*1024){fclose(f);return false;} rewind(f); b.resize(n); bool ok=n==0 || fread(b.data(),1,n,f)==size_t(n);fclose(f);return ok;
}
struct Entry { std::string name; Bytes data; };
inline std::vector<Entry> archive(const Bytes& bytes) {
    Data d{bytes};if(!d.has(0,"BIGF",4)&&!d.has(0,"BIG4",4))throw Invalid(); uint32_t count=d.be(8),end=d.be(12); if(count>100000 || end<16 || end>bytes.size())throw Invalid();
    size_t p=16;std::vector<Entry> out;out.reserve(count);
    for(uint32_t i=0;i<count;++i){uint32_t off=d.be(p),sz=d.be(p+4);p+=8;std::string name=d.str(p);p+=name.size()+1;if(p>end)throw Invalid();Bytes data=d.sub(off,sz);unpack(data);out.push_back({name,std::move(data)});}return out;
}
inline bool ends(const std::string& s,const std::string& suffix){return s.size()>=suffix.size() && _stricmp(s.c_str()+s.size()-suffix.size(),suffix.c_str())==0;}
inline bool safePackage(const char* s){if(!s||!*s)return false;for(;*s;++s)if(!((*s>='a'&&*s<='z')||(*s>='A'&&*s<='Z')||(*s>='0'&&*s<='9')||*s=='_'||*s=='-'||*s=='~'))return false;return true;}
inline bool findBig(const std::string& root,const char* package,Bytes& result){
    if(!safePackage(package))return false;std::string name=std::string("plyrprts~")+package+".big";
    if(load(root+"\\sgsm\\"+name,result)||load(root+"\\nba\\"+name,result)){unpack(result);return true;}
    // Read only the VIV directory and requested entry. The file can be tens of megabytes.
    std::string path=root+"\\fe\\plyrprts.viv";FILE* f=nullptr;if(fopen_s(&f,path.c_str(),"rb")||!f)return false;
    std::unique_ptr<FILE, int(*)(FILE*)> handle(f, fclose);
    bool ok=false;do {unsigned char h[16];if(fread(h,1,16,f)!=16)break;Bytes hb(h,h+16);Data hd{hb};if(!hd.has(0,"BIGF",4)&&!hd.has(0,"BIG4",4))break;uint32_t count=hd.be(8),end=hd.be(12);if(count>100000||end<16||end>16*1024*1024)break;Bytes dir(end);std::memcpy(dir.data(),h,16);if(fread(dir.data()+16,1,end-16,f)!=end-16)break;Data d{dir};size_t p=16;
        for(uint32_t i=0;i<count;++i){uint32_t off=d.be(p),size=d.be(p+4);p+=8;std::string entry=d.str(p);p+=entry.size()+1;if(p>end)throw Invalid();if(_stricmp(entry.c_str(),name.c_str()))continue;if(size>64*1024*1024||fseek(f,long(off),SEEK_SET))break;result.resize(size);ok=fread(result.data(),1,size,f)==size;break;}
    }while(false);if(ok)unpack(result);return ok;
}
struct Transform {float a=1,b=0,c=0,d=1,x=0,y=0;};
inline Transform compose(const Transform& p,const Transform& q){return {p.a*q.a+p.b*q.c,p.a*q.b+p.b*q.d,p.c*q.a+p.d*q.c,p.c*q.b+p.d*q.d,p.a*q.x+p.b*q.y+p.x,p.c*q.x+p.d*q.y+p.y};}
struct Item {int mesh,image;Transform transform;};
inline std::vector<Item> aptItems(const Bytes& bytes,const Bytes& constants){
    Data d{bytes},c{constants};if(!c.has(0,"Apt constant file",17)||!d.has(0,"Apt Data",8))throw Invalid();size_t root=c.u32(20);uint32_t count=d.u32(root+20),table=d.u32(root+24);if(count>100000)throw Invalid();d.need(table,size_t(count)*4);
    struct Record {uint32_t offset=0,type=0;};std::vector<Record> records(count);
    for(uint32_t i=0;i<count;++i){uint32_t off=d.u32(table+i*4);if(off)records[i]={off,d.u32(off)};}
    struct Place{int cid;Transform x;};std::vector<Item> items;std::set<int> active;
    std::function<void(int,const Transform&)> walk=[&](int owner,const Transform& parent){
        if(active.size()>64 || !active.insert(owner).second)throw Invalid();size_t r=owner==0?root:records.at(owner).offset;uint32_t frames=d.u32(r+8),ft=d.u32(r+12);if(!frames){active.erase(owner);return;}uint32_t n=d.u32(ft),list=d.u32(ft+4);if(n>100000)throw Invalid();d.need(list,size_t(n)*4);std::map<int,Place> display;
        for(uint32_t i=0;i<n;++i){uint32_t off=d.u32(list+i*4);if(!off)continue;uint32_t kind=d.u32(off);if(kind==4){display.erase(int(d.u32(off+8)));continue;}if(kind!=3)continue;int depth=int(d.u32(off+8)),cid=int(d.u32(off+12));auto old=display.find(depth);if(cid==-1){if(old==display.end())continue;cid=old->second.cid;}Transform t{d.f32(off+16),d.f32(off+20),d.f32(off+24),d.f32(off+28),d.f32(off+32),d.f32(off+36)};display[depth]={cid,t};}
        for(const auto& pair:display){const Place& p=pair.second;if(p.cid<0||size_t(p.cid)>=records.size())continue;const Record& rec=records[p.cid];Transform t=compose(parent,p.x);if(rec.type==1){int image=0;uint32_t candidate=d.u32(rec.offset+24);if(candidate<records.size()&&records[candidate].type==7)image=int(candidate);else if(p.cid>0&&records[p.cid-1].type==7)image=p.cid-1;items.push_back({p.cid-1,image,t});}else if(rec.type==5)walk(p.cid,t);}
        active.erase(owner);
    };walk(0,Transform{});return items;
}
struct Texture {std::string name;unsigned w,h;Bytes pixels;};
inline std::vector<Texture> textures(const Bytes& bytes){Data d{bytes};if(!d.has(0,"ShpF",4)||d.u32(4)!=bytes.size())throw Invalid();unsigned count=d.be(8);if(count>10000)throw Invalid();size_t p=16;std::vector<Texture> out;
    for(unsigned i=0;i<count;++i){unsigned off=d.be(p),size=d.be(p+4);std::string name=d.str(p+8);p+=9+name.size();d.need(off,size);if(size<32||d.u16(off)!=0x17d||d.u16(off+2))throw Invalid();unsigned header=d.u32(off+8),w=d.u32(off+24),h=d.u32(off+28);if(!w||!h||w>4096||h>4096||header<32||uint64_t(header)+uint64_t(w)*h*4>size)throw Invalid();out.push_back({name,w,h,d.sub(off+header,size_t(w)*h*4)});}
    if(out.empty())throw Invalid();return out;
}
struct Batch {std::string mesh,profile,texture;int material;unsigned count,primitive,positions,colors,indices,matrix;};
inline unsigned buffer(const Data& d,unsigned off,unsigned stride,unsigned count){unsigned size=d.u32(off),s=d.u32(off+4),data=d.u32(off+8);if(s!=stride||uint64_t(count)*stride>size)throw Invalid();d.need(data,size);return data;}
inline std::vector<Batch> batches(const Bytes& bytes){Data d{bytes};if(!d.has(0,"EBO\0",4)||d.u32(4)!=0x11)throw Invalid();unsigned ext=d.u32(24),meshes=d.u32(28),strings=d.u32(32),ec=d.u16(40),mc=d.u16(42);if(uint64_t(meshes)+uint64_t(mc)*12!=strings || ec>10000)throw Invalid();
    std::vector<std::string> names;for(size_t i=0;i<bytes.size();){if(bytes[i]<32||bytes[i]>126){++i;continue;}size_t start=i;while(i<bytes.size()&&bytes[i]>=32&&bytes[i]<=126)++i;if(i<bytes.size()&&bytes[i]==0&&i-start>=4){std::string s((const char*)bytes.data()+start,i-start);bool valid=(std::isalpha((unsigned char)s[0])||s[0]=='_'||s[0]=='$')&&std::isdigit((unsigned char)s.back());for(char ch:s)if(!std::isalnum((unsigned char)ch)&&ch!='_'&&ch!='$'&&ch!='-')valid=false;if(valid&&s!="Float3"&&s!="Matrix4"&&std::find(names.begin(),names.end(),s)==names.end())names.push_back(s);}++i;}
    std::map<int,std::string> profiles;for(unsigned i=0;i<ec;++i){size_t row=ext+i*24;if(row+24>meshes)throw Invalid();std::string name=d.str(strings+d.u32(row+12));unsigned links=row+d.u32(row+16),n=d.u32(row+20);if(uint64_t(links)+uint64_t(n)*4>meshes)throw Invalid();for(unsigned j=0;j<n;++j)profiles[int(row)+int32_t(d.u32(links+j*4))]=name;}
    std::vector<Batch> out;for(unsigned i=0;i<mc;++i){unsigned row=meshes+i*12,kind=d.u32(row);if(kind!=4&&d.str(strings+kind)!="Geometry")throw Invalid();std::string name=d.str(strings+d.u32(row+4));int64_t m=int64_t(row+8)+int32_t(d.u32(row+8));if(m<0)throw Invalid();unsigned n=d.u32(size_t(m)+12),table=d.u32(size_t(m)+16);if(table!=m+104||n>10000)throw Invalid();d.need(table,size_t(n)*48);
        for(unsigned j=0;j<n;++j){unsigned br=table+j*48,desc=d.u32(br+12),kind2=d.u32(desc),v=d.u32(desc+16),pr=d.u32(desc+20);if((kind2!=3&&kind2!=5)||!v||v>100000||pr>100000)throw Invalid();unsigned pos=buffer(d,d.u32(desc+4),12,v),col=buffer(d,d.u32(desc+8),4,v),idx=buffer(d,d.u32(desc+12),2,pr+2);out.push_back({name,profiles[int(br)],"",int(d.u32(desc+32)),v,pr,pos,col,idx,d.u32(desc+24)});}}
    std::set<int> mats;for(auto& b:out)if(b.profile.find("Texture")!=std::string::npos)mats.insert(b.material);if(mats.size()==names.size()){std::map<int,std::string> mapping;size_t i=0;for(int m:mats)mapping[m]=names[i++];for(auto& b:out)b.texture=mapping[b.material];}return out;
}
struct Point {double x,y,u,v;std::array<int,4> color;};
inline void blend(unsigned char* dst,const unsigned char* src){int sa=src[3],da=dst[3],inv=255-sa,oa=sa+(da*inv+127)/255;if(!sa||!oa)return;for(int i=0;i<3;++i)dst[i]=static_cast<unsigned char>((src[i]*sa+(dst[i]*da*inv+127)/255+oa/2)/oa);dst[3]=static_cast<unsigned char>(oa);}
inline bool composeBig(const Bytes& big,Bytes& pixels){auto entries=archive(big);const Entry *apt=nullptr,*con=nullptr,*ebo=nullptr,*fsh=nullptr;std::string base;for(auto& e:entries)if(ends(e.name,".apt")){apt=&e;base=e.name.substr(0,e.name.size()-4);break;}if(!apt)return false;for(auto& e:entries){if(_stricmp(e.name.c_str(),(base+".const").c_str())==0)con=&e;else if(_stricmp(e.name.c_str(),(base+".ebo").c_str())==0)ebo=&e;else if(_stricmp(e.name.c_str(),(base+".fsh").c_str())==0)fsh=&e;}if(!con||!ebo||!fsh)return false;
    auto items=aptItems(apt->data,con->data);auto bs=batches(ebo->data);auto ts=textures(fsh->data);Data d{ebo->data};pixels.assign(128*128*4,0);
    for(const auto& item:items)for(auto it=bs.rbegin();it!=bs.rend();++it){const Batch& b=*it;if(b.mesh!=std::to_string(item.mesh))continue;const Texture* tex=nullptr;for(const auto& t:ts)if(!b.texture.empty()&&b.texture==t.name){tex=&t;break;}if(!tex&&!b.texture.empty())for(const auto& t:ts)if(ends(b.texture,t.name)&&(!tex||t.name.size()>tex->name.size()))tex=&t;if(!tex&&item.image)for(const auto& t:ts)if(t.name==std::to_string(item.image)){tex=&t;break;}
        float m[8]={};if(tex)for(int k=0;k<8;++k)m[k]=d.f32(b.matrix+k*4);std::vector<Point> vs;vs.reserve(b.count);
        for(unsigned i=0;i<b.count;++i){float x=d.f32(b.positions+i*12),y=d.f32(b.positions+i*12+4),z=d.f32(b.positions+i*12+8);Point p{};p.x=item.transform.a*x+item.transform.b*y+item.transform.x;p.y=item.transform.c*x+item.transform.d*y+item.transform.y;if(!std::isfinite(p.x)||!std::isfinite(p.y)||std::abs(p.x)>1000000||std::abs(p.y)>1000000)throw Invalid();if(tex){p.u=(m[0]*x+m[1]*y+m[2]*z+m[3])/tex->w;p.v=(m[4]*x+m[5]*y+m[6]*z+m[7])/tex->h;}for(int k=0;k<4;++k)p.color[k]=d.u8(b.colors+i*4+k);vs.push_back(p);}
        // Rasterize each batch into its own transparent layer before compositing.
        Bytes layer(128*128*4,0);for(unsigned i=2;i<b.primitive+2;++i){unsigned ia=d.u16(b.indices+(i-2)*2),ib=d.u16(b.indices+(i-1)*2),ic=d.u16(b.indices+i*2);if(i&1)std::swap(ia,ib);if(ia==ib||ib==ic||ia==ic)continue;if(ia>=vs.size()||ib>=vs.size()||ic>=vs.size())throw Invalid();const Point&A=vs[ia],&B=vs[ib],&C=vs[ic];double den=(B.y-C.y)*(A.x-C.x)+(C.x-B.x)*(A.y-C.y);if(std::abs(den)<1e-9)continue;int x0=(std::max)(0,int(std::floor((std::min)({A.x,B.x,C.x})))),x1=(std::min)(127,int(std::ceil((std::max)({A.x,B.x,C.x})))),y0=(std::max)(0,int(std::floor((std::min)({A.y,B.y,C.y})))),y1=(std::min)(127,int(std::ceil((std::max)({A.y,B.y,C.y}))));
            for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){double wa=((B.y-C.y)*(x+.5-C.x)+(C.x-B.x)*(y+.5-C.y))/den,wb=((C.y-A.y)*(x+.5-C.x)+(A.x-C.x)*(y+.5-C.y))/den,wc=1-wa-wb;if(wa<-.00001||wb<-.00001||wc<-.00001)continue;unsigned char sample[4];if(tex){double u=(std::max)(0.0,(std::min)(1.0,wa*A.u+wb*B.u+wc*C.u)),v=(std::max)(0.0,(std::min)(1.0,wa*A.v+wb*B.v+wc*C.v));unsigned tx=(std::min)(tex->w-1,unsigned(u*tex->w)),ty=(std::min)(tex->h-1,unsigned(v*tex->h));std::memcpy(sample,&tex->pixels[(ty*tex->w+tx)*4],4);blend(&layer[(y*128+x)*4],sample);}else{for(int k=0;k<4;++k)sample[k]=static_cast<unsigned char>((std::max)(0,(std::min)(255,int(std::lround(wa*A.color[k]+wb*B.color[k]+wc*C.color[k])))));std::memcpy(&layer[(y*128+x)*4],sample,4);}}
        }for(size_t i=0;i<layer.size();i+=4)blend(&pixels[i],&layer[i]);
    }
    for(size_t i=3;i<pixels.size();i+=4)if(pixels[i])return true;return false;
}
inline bool render(const std::string& root,const char* package,Bytes& pixels){try{Bytes big;return findBig(root,package,big)&&composeBig(big,pixels);}catch(...){return false;}}
}
