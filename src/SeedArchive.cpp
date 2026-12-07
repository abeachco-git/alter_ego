#include "SeedArchive.h"
#include "BackupZip.h"
#include "miniz.h"
#include <array>
#include <vector>
#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace AlterEgo::PublicSeed {
namespace {
using namespace BackupZip;
void Require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Entry {std::string name;size_t local,data,compressed,original,end;uint32_t crc;uint16_t method;};
void Extra(const std::string& b,size_t p,size_t n){
    Require(Has(b,p,n),"Invalid ZIP extra fields");
    const auto end=p+n;
    while(p<end){
        Require(end-p>=4,"Invalid ZIP extra field");
        const auto tag=Get16(b,p),length=Get16(b,p+2);
        Require(tag!=1 && length<=end-p-4,"Unsupported ZIP64 or malformed extra field");
        p+=4+length;
    }
}
std::vector<Entry> Directory(const std::string& b,const std::string& filename,bool strict){
    const auto checksum=filename+".sha256";
    Require(b.size()>=22,"Truncated ZIP");
    const size_t lower=b.size()>65557?b.size()-65557:0;
    size_t e=b.size();
    for(size_t p=b.size()-22;;--p){
        if(Get32(b,p)==0x06054b50u&&p+22u+Get16(b,p+20)==b.size()){e=p;break;}
        if(p==lower)break;
    }
    Require(e!=b.size(),"Missing ZIP directory");
    const auto count=Get16(b,e+10);
    Require(!Get16(b,e+4)&&!Get16(b,e+6)&&Get16(b,e+8)==count&&
        (count==2||(!strict&&count==1)),"Unexpected seed archive entry count");
    size_t p=Get32(b,e+16),start=p;
    Require(p<=e&&Get32(b,e+12)==e-p,"Invalid ZIP directory size");
    std::vector<Entry> entries;
    for(unsigned i=0;i<count;++i){
        Require(p<=e&&e-p>=46&&Get32(b,p)==0x02014b50u,"Malformed ZIP directory entry");
        const auto flags=Get16(b,p+8),method=Get16(b,p+10);
        const auto crc=Get32(b,p+16);
        const size_t compressed=Get32(b,p+20),original=Get32(b,p+24),
            nl=Get16(b,p+28),xl=Get16(b,p+30),cl=Get16(b,p+32),local=Get32(b,p+42);
        const auto mode=(Get32(b,p+38)>>16)&0170000u;
        Require((flags&~0x080eu)==0&&(method==0||method==8)&&!Get16(b,p+34)&&
            (mode==0||mode==0100000u)&&!(Get32(b,p+38)&0x10u)&&
            nl+xl+cl<=e-p-46,"Unsupported ZIP entry");
        const auto name=b.substr(p+46,nl);
        Require(name==filename||name==checksum,"Unexpected ZIP entry");
        Require(std::none_of(entries.begin(),entries.end(),[&](const auto& x){return x.name==name;}),"Duplicate ZIP entry");
        Require(original>0&&original<=(name==filename?MaxSeedPayloadBytes:1024u)&&
            compressed>0&&(method!=0||compressed==original),"Invalid ZIP payload size");
        Extra(b,p+46+nl,xl);
        Require(local<=start&&start-local>=30&&Get32(b,local)==0x04034b50u&&
            Get16(b,local+6)==flags&&Get16(b,local+8)==method,"ZIP local header mismatch");
        const size_t ln=Get16(b,local+26),lx=Get16(b,local+28);
        Require(ln+lx<=start-local-30&&ln==nl&&b.compare(local+30,ln,name)==0,"ZIP filename mismatch");
        Extra(b,local+30+ln,lx);
        const auto data=local+30+ln+lx;
        Require(compressed<=start-data,"Truncated ZIP payload");
        auto end=data+compressed;
        if(flags&8){
            Require((Get32(b,local+14)==0||Get32(b,local+14)==crc)&&
                (Get32(b,local+18)==0||Get32(b,local+18)==compressed)&&
                (Get32(b,local+22)==0||Get32(b,local+22)==original),"ZIP descriptor header mismatch");
            if(start-end>=16&&Get32(b,end)==0x08074b50u)end+=4;
            Require(start-end>=12&&Get32(b,end)==crc&&Get32(b,end+4)==compressed&&Get32(b,end+8)==original,
                "Invalid ZIP data descriptor");
            end+=12;
        }else Require(Get32(b,local+14)==crc&&Get32(b,local+18)==compressed&&
            Get32(b,local+22)==original,"ZIP local size or CRC mismatch");
        entries.push_back({name,local,data,compressed,original,end,crc,method});
        p+=46+nl+xl+cl;
    }
    Require(p==e&&std::any_of(entries.begin(),entries.end(),[&](const auto& x){return x.name==filename;}),
        "Missing database or unexpected ZIP directory data");
    std::sort(entries.begin(),entries.end(),[](const auto& a,const auto& b){return a.local<b.local;});
    size_t next=0;
    for(const auto& entry:entries){Require(entry.local==next,"Overlapping or unexpected ZIP payload");next=entry.end;}
    Require(next==start,"Unexpected ZIP local entries");
    return entries;
}
template<class Sink> std::string Decode(const std::string& bytes,const Entry& entry,Sink sink,const SeedCancellation& cancel){
    Sha256 sha;uint32_t crc=0;size_t total=0;
    auto emit=[&](const unsigned char* p,size_t n){
        cancel.Checkpoint();
        Require(n<=entry.original-total,"ZIP expansion exceeds declared size");
        crc=static_cast<uint32_t>(mz_crc32(crc,p,n));
        sha.Update(reinterpret_cast<const char*>(p),n);
        sink(reinterpret_cast<const char*>(p),n);total+=n;
    };
    const auto* input=reinterpret_cast<const unsigned char*>(bytes.data()+entry.data);
    if(entry.method==0){
        for(size_t i=0;i<entry.compressed;){
            const auto n=std::min<size_t>(32768,entry.compressed-i);emit(input+i,n);i+=n;
        }
    }else{
        tinfl_decompressor state{};tinfl_init(&state);
        std::array<unsigned char,TINFL_LZ_DICT_SIZE> ring{};
        size_t consumed=0,offset=0;
        for(;;){
            cancel.Checkpoint();
            size_t in=std::min<size_t>(65536,entry.compressed-consumed);
            const bool more=in<entry.compressed-consumed;
            size_t out=ring.size()-offset;
            const auto status=tinfl_decompress(&state,input+consumed,&in,ring.data(),ring.data()+offset,&out,
                more?TINFL_FLAG_HAS_MORE_INPUT:0);
            Require(status>=TINFL_STATUS_DONE&&in<=entry.compressed-consumed,"Invalid deflate stream");
            consumed+=in;
            emit(ring.data()+offset,out);offset=(offset+out)%ring.size();
            if(status==TINFL_STATUS_DONE){Require(consumed==entry.compressed,"Trailing compressed ZIP bytes");break;}
            Require(in||out,"Stalled deflate stream");
        }
    }
    Require(total==entry.original&&crc==entry.crc,"ZIP size or CRC mismatch");
    return sha.Finish();
}
}
std::string ParseSeedChecksum(const std::string& contents,const std::string& filename){
    auto s=contents;
    if(!s.empty()&&s.back()=='\n')s.pop_back();
    if(!s.empty()&&s.back()=='\r')s.pop_back();
    const auto valid=[](char c){return(c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F');};
    Require(s.size()>=64&&std::all_of(s.begin(),s.begin()+64,valid),"Malformed SHA-256 checksum");
    const auto suffix=s.substr(64);
    Require(suffix.empty()||suffix==" "+filename||suffix=="  "+filename||suffix==" *"+filename,
        "Unexpected checksum filename");
    auto digest=s.substr(0,64);
    for(char& c:digest)if(c>='A'&&c<='F')c=static_cast<char>(c-'A'+'a');
    return digest;
}
std::string ExtractSeedArchive(const std::filesystem::path& archive,const std::filesystem::path& database,
    bool requireChecksum,const SeedCancellation& cancel){
    return ExtractSeedArchive(archive,database,Storage::Rev1::ArenaNet,requireChecksum,cancel);
}
std::string ExtractSeedArchive(const std::filesystem::path& archive,const std::filesystem::path& database,
    Storage::Rev1::PublicDatabaseIdentity owner,bool requireChecksum,const SeedCancellation& cancel){
    cancel.Checkpoint();
    Require(std::filesystem::is_regular_file(std::filesystem::symlink_status(archive)),"Invalid seed archive path");
    const auto size=std::filesystem::file_size(archive);
    Require(size>=22&&size<=MaxSeedArchiveBytes,"Invalid seed archive size");
    std::string bytes(static_cast<size_t>(size),'\0');
    std::ifstream file(archive,std::ios::binary);
    Require(bool(file.read(bytes.data(),static_cast<std::streamsize>(bytes.size())))&&file.peek()==std::char_traits<char>::eof()&&!file.bad(),
        "Cannot read bounded seed archive");
    const std::string filename=owner.filename;
    const auto checksumName=filename+".sha256";
    const auto entries=Directory(bytes,filename,requireChecksum);
    std::string expected;
    for(const auto& entry:entries)if(entry.name==checksumName){
        std::string checksum;
        Decode(bytes,entry,[&](const char* p,size_t n){checksum.append(p,n);},cancel);
        expected=ParseSeedChecksum(checksum,filename);
    }
    Require(!requireChecksum||!expected.empty(),"Missing distribution checksum");
    Require(!std::filesystem::exists(std::filesystem::symlink_status(database))&&
        !std::filesystem::is_symlink(std::filesystem::symlink_status(database)),"Seed destination already exists");
    struct Cleanup{std::filesystem::path p;bool done=false;~Cleanup(){if(!done){std::error_code ec;std::filesystem::remove(p,ec);}}} cleanup{database};
    std::ofstream output(database,std::ios::binary);
    Require(bool(output),"Cannot open seed extraction stage");
    const auto entry=std::find_if(entries.begin(),entries.end(),[&](const auto& x){return x.name==filename;});
    const auto digest=Decode(bytes,*entry,[&](const char* p,size_t n){
        Require(bool(output.write(p,static_cast<std::streamsize>(n))),"Cannot write seed extraction stage");
    },cancel);
    output.close();
    Require(bool(output)&&(expected.empty()||digest==expected),"Seed checksum mismatch or failed extraction");
    cancel.Checkpoint();cleanup.done=true;return digest;
}
}
