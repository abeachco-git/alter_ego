#pragma once
#include <cstdint>
#include <string_view>
#include <string>
#include <set>
#include <filesystem>
#include <fstream>

namespace AlterEgo::ExternalResource {
enum class Origin { Unknown, Wiki, Render, SnowCrows, MetaBattle, Relay };
inline bool SafeUrlText(std::string_view url) {
    if(url.empty()||url.size()>16384)return false;
    for(unsigned char c:url)if(c<=32||c==127||c=='\\')return false;
    return true;
}
inline Origin Classify(std::string_view url) {
    if(!SafeUrlText(url))return Origin::Unknown;
    auto starts=[&](std::string_view p){return url.substr(0,p.size())==p;};
    if(starts("https://wiki.guildwars2.com/"))return Origin::Wiki;
    if(starts("https://render.guildwars2.com/"))return Origin::Render;
    if(starts("https://snowcrows.com/")||starts("https://www.snowcrows.com/"))return Origin::SnowCrows;
    if(starts("https://metabattle.com/")||starts("https://www.metabattle.com/"))return Origin::MetaBattle;
    if(starts("https://pie.rocks.cc/"))return Origin::Relay;
    return Origin::Unknown;
}
inline bool ArtworkUrl(std::string_view url) {
    auto origin=Classify(url);
    return (origin==Origin::Wiki && url.substr(0,std::string_view("https://wiki.guildwars2.com/images/").size())=="https://wiki.guildwars2.com/images/") ||
           origin==Origin::Render;
}
inline bool SafeRedirect(std::string_view from,std::string_view to,bool customHeaders=false) {
    const auto origin=Classify(from);
    if(origin==Origin::Unknown||origin!=Classify(to))return false;
    // Artwork must stay within the artwork path policy.
    if(ArtworkUrl(from)&&!ArtworkUrl(to))return false;
    // A same-origin alias is not permission to forward custom headers.
    if(customHeaders&&from.substr(0,from.find('/',8))!=to.substr(0,to.find('/',8)))return false;
    return true;
}
inline constexpr std::size_t ArtworkBytes=32u*1024u*1024u;
inline bool Dimensions(std::uint32_t w,std::uint32_t h) {
    return w && h && w<=8192 && h<=8192 && std::uint64_t(w)*h<=32u*1024u*1024u;
}
inline bool ImageHeader(std::string_view s) {
    if(s.size()<3||s.size()>ArtworkBytes)return false;
    auto b=[&](std::size_t i){return static_cast<unsigned char>(s[i]);};
    auto u16=[&](std::size_t i){return (std::uint32_t(b(i))<<8)|b(i+1);};
    auto u32=[&](std::size_t i){return (std::uint32_t(b(i))<<24)|(std::uint32_t(b(i+1))<<16)|(std::uint32_t(b(i+2))<<8)|b(i+3);};
    if(s.size()>=33 && s.substr(0,8)==std::string_view("\x89PNG\r\n\x1a\n",8))
        return u32(8)==13 && s.substr(12,4)=="IHDR" && Dimensions(u32(16),u32(20));
    if(b(0)!=0xff||b(1)!=0xd8)return false;
    std::size_t p=2;
    while(p<s.size()){
        if(b(p++)!=0xff)return false;
        while(p<s.size()&&b(p)==0xff)++p;
        if(p==s.size())return false;
        const auto m=b(p++);
        if(m==0xd9||m==0xda||m==0x00)return false;
        if(m==0x01||(m>=0xd0&&m<=0xd7))continue;
        if(s.size()-p<2)return false;
        const auto len=u16(p);
        if(len<2||len>s.size()-p)return false;
        const bool sof=(m>=0xc0&&m<=0xcf&&m!=0xc4&&m!=0xc8&&m!=0xcc);
        if(sof)return len>=8 && Dimensions(u16(p+5),u16(p+3));
        p+=len;
    }
    return false;
}
// Structural admission, not a decoder. Reuse the existing size and dimension
// limits; require complete container framing before passing local/remote bytes
// to the host or replacing an existing asset.
inline bool ImageContainer(std::string_view s){
    if(!ImageHeader(s))return false;
    auto b=[&](size_t i){return static_cast<unsigned char>(s[i]);};
    auto u16=[&](size_t i){return (uint32_t(b(i))<<8)|b(i+1);};
    auto u32=[&](size_t i){return (uint32_t(b(i))<<24)|(uint32_t(b(i+1))<<16)|(uint32_t(b(i+2))<<8)|b(i+3);};
    if(s.substr(0,8)==std::string_view("\x89PNG\r\n\x1a\n",8)){
        bool data=false;
        for(size_t p=8;p<s.size();){
            if(s.size()-p<12)return false;
            const auto len=u32(p);const auto tag=s.substr(p+4,4);
            if(len>s.size()-p-12)return false;
            if(p!=8&&tag=="IHDR")return false;
            if(tag=="IDAT"&&len)data=true;
            if(tag=="IEND")return len==0&&data&&p+12==s.size();
            p+=12+len;
        }
        return false;
    }
    // JPEG marker framing, including entropy byte stuffing and restart
    // markers. Multiple scans (progressive JPEG) are permitted.
    bool scan=false,seenScan=false;
    size_t p=2;
    while(p<s.size()){
        if(scan&&b(p)!=0xff){++p;continue;}
        if(b(p++)!=0xff)return false;
        while(p<s.size()&&b(p)==0xff)++p;
        if(p==s.size())return false;
        const auto m=b(p++);
        if(scan&&(m==0||(m>=0xd0&&m<=0xd7)))continue;
        if(m==0xd9)return seenScan&&p==s.size();
        scan=false;
        if(m==0xd8||m==0||(m>=0xd0&&m<=0xd7))return false;
        if(m==1)continue;
        if(s.size()-p<2)return false;
        const auto len=u16(p);
        if(len<2||len>s.size()-p)return false;
        if(m==0xda){if(len<6)return false;seenScan=true;scan=true;}
        p+=len;
    }
    return false;
}
inline bool ArtworkPayloadValid(int status,std::string_view bytes){
    return status>=200&&status<300&&ImageContainer(bytes);
}
// Both fixed-path Wiki artwork and extension-qualified render artwork use
// the same local publication path. The caller owns path qualification.
template<class Stop,class Replace,class Remove>
bool PublishQualifiedArtwork(std::string_view bytes,const std::string& path,
                             Stop stop,Replace replace,Remove remove){
    if(stop())return false;
    const auto temporary=path+".part";
    std::ofstream file(temporary,std::ios::binary|std::ios::trunc);
    if(!file.is_open())return false;
    file.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));
    file.close();
    if(!file.good()||stop()||!replace(temporary,path)){
        remove(temporary);return false;
    }
    return true;
}
// Only an admitted, non-cancelled HTTP response reaches artwork qualification.
// Publication errors are local; the caller retains the successful HTTP evidence.
template<class Stop,class Replace,class Remove>
bool PublishArtwork(int status,std::string_view bytes,const std::string& path,
                    bool* remoteFailure,Stop stop,Replace replace,Remove remove){
    if(remoteFailure)*remoteFailure=false;
    if(stop())return false;
    if(!ArtworkPayloadValid(status,bytes)){
        if(remoteFailure)*remoteFailure=true;
        return false;
    }
    return PublishQualifiedArtwork(bytes,path,stop,replace,remove);
}
inline constexpr size_t FontBytes=32u*1024u*1024u;
// Bounded single-face sfnt directory (TrueType or OpenType/CFF).
// Collections and WOFF are not the supported TTF/OTF input format.
inline bool FontContainer(std::string_view s){
    if(s.size()<12||s.size()>FontBytes)return false;
    const bool cff=s.substr(0,4)=="OTTO";
    if(!cff&&s.substr(0,4)!=std::string_view("\0\1\0\0",4)&&s.substr(0,4)!="true")return false;
    auto b=[&](size_t i){return static_cast<unsigned char>(s[i]);};
    auto u16=[&](size_t i){return (uint32_t(b(i))<<8)|b(i+1);};
    auto u32=[&](size_t i){return (uint32_t(b(i))<<24)|(uint32_t(b(i+1))<<16)|(uint32_t(b(i+2))<<8)|b(i+3);};
    const auto n=u16(4);
    if(!n||n>4096||n>(s.size()-12)/16)return false;
    const size_t end=12+16*n;
    std::set<std::string_view> tags;
    bool head=false,cmap=false,maxp=false,hhea=false,hmtx=false,glyf=false,loca=false,outlines=false;
    for(size_t p=12;p<end;p+=16){
        const auto tag=s.substr(p,4);const auto offset=u32(p+8),length=u32(p+12);
        if(!tags.insert(tag).second||offset<end||offset>s.size()||length>s.size()-offset)return false;
        if(tag=="head")head=length>=54;
        else if(tag=="cmap")cmap=length>=4;
        else if(tag=="maxp")maxp=length>=6;
        else if(tag=="hhea")hhea=length>=36;
        else if(tag=="hmtx")hmtx=length>=4;
        else if(tag=="glyf")glyf=true;
        else if(tag=="loca")loca=length>=2;
        else if(tag=="CFF "||tag=="CFF2")outlines=length>=4;
    }
    return head&&cmap&&maxp&&hhea&&hmtx&&(cff?outlines:(glyf&&loca));
}
inline bool ReadBoundedFile(const std::filesystem::path& path,std::string& bytes,size_t limit){
    try{
        std::error_code ec;
        if(!std::filesystem::is_regular_file(path,ec)||ec)return false;
        std::ifstream f(path,std::ios::binary|std::ios::ate);
        if(!f)return false;
        const auto size=f.tellg();
        if(size<=0||static_cast<uint64_t>(size)>limit)return false;
        bytes.resize(static_cast<size_t>(size));f.seekg(0);
        return bool(f.read(bytes.data(),static_cast<std::streamsize>(bytes.size())));
    }catch(...){return false;}
}
inline bool LocalAssetValid(const std::filesystem::path& path,bool font=false){
    std::string bytes;
    return ReadBoundedFile(path,bytes,font?FontBytes:ArtworkBytes)&&
        (font?FontContainer(bytes):ImageContainer(bytes));
}
inline bool SafeCacheKey(std::string_view key){
    if(key.empty()||key.size()>120||key=="."||key=="..")return false;
    for(unsigned char c:key)if(c<32||c==127||c=='/'||c=='\\'||c==':'||c=='*'||c=='?'||c=='"'||c=='<'||c=='>'||c=='|')return false;
    return true;
}
} // namespace AlterEgo::ExternalResource
