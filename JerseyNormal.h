#pragma once
// Portable helpers for the runtime-only missing buninormal resource.
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace JerseyNormal {
constexpr char kNormalName[] = "texture2:buninormal";
constexpr char kBaseName[] = "texture0:buni";
constexpr unsigned kSide = 256;
constexpr unsigned kGray = 66; // median RGB of supplied native 06 donor
constexpr std::size_t kMaxDirectory = 64 * 1024;
constexpr std::size_t kMaxArchive = 16 * 1024 * 1024;
inline std::uint32_t BE32(const unsigned char* p) {
    return (std::uint32_t(p[0])<<24)|(std::uint32_t(p[1])<<16)|(std::uint32_t(p[2])<<8)|p[3];
}
inline std::uint32_t LE32(const unsigned char* p) {
    return std::uint32_t(p[0])|(std::uint32_t(p[1])<<8)|(std::uint32_t(p[2])<<16)|(std::uint32_t(p[3])<<24);
}
inline bool EqualName(const unsigned char* p, std::size_t n, const char* name) {
    if(n!=std::strlen(name))return false;
    for(std::size_t i=0;i<n;++i) {
        unsigned char c=p[i]; if(c>='A'&&c<='Z') c=static_cast<unsigned char>(c+32);
        if(c!=static_cast<unsigned char>(name[i]))return false;
    }
    return true;
}
enum class Decision { Invalid, NotUniform, Present, Missing };
// Only the directory is needed; offsets and sizes are checked against the
// declared archive extent. The caller separately verifies the native count.
inline Decision Inspect(const unsigned char* d, std::size_t n, unsigned nativeCount) {
    if(!d||n<16||std::memcmp(d,"ShpF",4)!=0)return Decision::Invalid;
    const auto total=LE32(d+4), count=BE32(d+8), end=BE32(d+12);
    if(total<16||total>kMaxArchive||count==0||count>512||count!=nativeCount||
       end<16||end>total||end>n||end>kMaxDirectory)return Decision::Invalid;
    std::size_t p=16;bool base=false,normal=false;
    for(unsigned i=0;i<count;++i){
        if(p+9>end)return Decision::Invalid;
        const auto off=BE32(d+p), size=BE32(d+p+4);p+=8;
        if(off<end||off>total||size==0||size>total-off)return Decision::Invalid;
        const auto zero=static_cast<const unsigned char*>(std::memchr(d+p,0,end-p));
        if(!zero||zero==d+p)return Decision::Invalid;
        const std::size_t len=static_cast<std::size_t>(zero-(d+p));
        if(EqualName(d+p,len,kBaseName))base=true;
        if(EqualName(d+p,len,kNormalName))normal=true;
        p+=len+1;
    }
    return normal?Decision::Present:(base?Decision::Missing:Decision::NotUniform);
}
// Same 32-byte native shape header as goldc66h_06's buninormal; a single
// level, BGRA8, no secondary section. Keep the buffer alive for the process.
// Constant grayscale is a generic experimental fallback, not the donor art.
struct alignas(16) Shape {
    std::uint32_t header[8];
    std::uint32_t pixels[kSide*kSide];
    Shape():header{0x0000017d,0,32,kSide*kSide*4,0,0,kSide,kSide} {
        const std::uint32_t pixel=0xff000000u|kGray|(kGray<<8)|(kGray<<16);
        for(auto& p:pixels)p=pixel;
    }
};
static_assert(offsetof(Shape,pixels)==32,"Unexpected native shape layout");
static_assert(sizeof(Shape)==32+kSide*kSide*4,"Unexpected native shape extent");
}
