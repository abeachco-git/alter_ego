#pragma once
#include "seed_candidate_stage.h"
#include <algorithm>
#include <vector>

namespace AlterEgo::WikiSeedHost {
using PublicSeed::Json;
namespace CollectionFs=std::filesystem;
// Independent immutable page directories. A committed page is always complete
// and checksummed; a failed write/cancellation cannot replace an earlier page.
inline constexpr size_t CollectionRecordBytes=5u*1024u*1024u;
inline constexpr size_t CollectionJournalBytes=512u*1024u*1024u;
inline constexpr size_t CollectionJournalRecords=4096;
inline std::string ReadCollectionFile(const CollectionFs::path& path,size_t limit){
    PublicSeed::RequireSeed(PublicSeed::RegularSeedFile(path,limit),"Invalid Wiki checkpoint file");
    std::string bytes(static_cast<size_t>(CollectionFs::file_size(path)),'\0');
    std::ifstream in(path,std::ios::binary);
    PublicSeed::RequireSeed(bool(in.read(bytes.data(),static_cast<std::streamsize>(bytes.size())))&&
        in.peek()==std::char_traits<char>::eof(),"Cannot read Wiki checkpoint");
    return bytes;
}
inline void WriteCollectionFile(const CollectionFs::path& path,const std::string& bytes){
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));out.close();
    PublicSeed::RequireSeed(bool(out),"Cannot write Wiki checkpoint");
}
class CollectionJournal {
    CollectionFs::path root_;
    std::vector<Json> records_;
    size_t bytes_=0;
    static std::string Name(size_t n){
        auto name=std::to_string(n);
        return std::string(8-name.size(),'0')+name;
    }
    static void WriteChecked(const CollectionFs::path& dir,const Json& record){
        const auto bytes=record.dump();
        WriteCollectionFile(dir/"record.json",bytes);
        WriteCollectionFile(dir/"record.sha256",PublicSeed::Digest(bytes));
    }
public:
    CollectionJournal(const CollectionFs::path& root,const std::string& priorDigest,
            bool create,const PublicSeed::SeedCancellation& cancel={}):root_(root){
        namespace fs=CollectionFs;
        using namespace PublicSeed;
        if(!fs::exists(root_)&&!fs::is_symlink(root_)){
            RequireSeed(create,"Missing Wiki collection journal");
            StageSeedOutputIfChanged(root_,[&](const auto& stage){
                fs::create_directory(stage/"pages");
                WriteCollectionFile(stage/"header.json",Json{{"format",1},{"prior_sha256",priorDigest}}.dump());
                return true;
            },cancel);
        }
        RequireSeed(fs::is_directory(root_)&&!fs::is_symlink(root_)&&
            fs::is_directory(root_/"pages")&&!fs::is_symlink(root_/"pages"),"Invalid Wiki journal directory");
        const auto header=Untrusted::Parse(ReadCollectionFile(root_/"header.json",4096),{4096,100,256,8});
        RequireSeed(header==Json{{"format",1},{"prior_sha256",priorDigest}},"Wiki journal baseline mismatch");
        std::vector<fs::path> entries;
        for(const auto& entry:fs::directory_iterator(root_/"pages")){
            cancel.Checkpoint();
            const auto name=entry.path().filename().string();
            // An interrupted private StageSeedOutput directory is not evidence.
            if(name.rfind(".public-seed-",0)==0)continue;
            RequireSeed(!entry.is_symlink()&&entry.is_directory()&&entries.size()<CollectionJournalRecords,
                "Unexpected Wiki checkpoint directory");
            entries.push_back(entry.path());
        }
        std::sort(entries.begin(),entries.end());
        for(const auto& path:entries){
            cancel.Checkpoint();
            RequireSeed(path.filename().string()==Name(records_.size()),"Missing or unordered Wiki checkpoint");
            const auto bytes=ReadCollectionFile(path/"record.json",CollectionRecordBytes);
            RequireSeed(Digest(bytes)==ReadCollectionFile(path/"record.sha256",128),"Wiki checkpoint checksum mismatch");
            RequireSeed(bytes_+bytes.size()<=CollectionJournalBytes,"Wiki journal resource limit");
            bytes_+=bytes.size();
            records_.push_back(Untrusted::Parse(bytes,{CollectionRecordBytes,100000,Untrusted::Wiki.stringBytes,50}));
        }
    }
    const std::vector<Json>& Records() const{return records_;}
    bool CanAppend(size_t bytes) const{
        return records_.size()<CollectionJournalRecords&&bytes<=CollectionRecordBytes&&
            bytes_+bytes<=CollectionJournalBytes;
    }
    void Append(Json record,const PublicSeed::SeedCancellation& cancel={}){
        using namespace PublicSeed;
        const auto bytes=record.dump().size();
        RequireSeed(CanAppend(bytes),"Wiki journal resource limit");
        StageSeedOutputIfChanged(root_/"pages"/Name(records_.size()),[&](const auto& stage){
            WriteChecked(stage,record);
            return true;
        },cancel);
        bytes_+=bytes;records_.push_back(std::move(record));
    }
};
}
