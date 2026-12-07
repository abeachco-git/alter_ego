#pragma once
#include "../src/PublicDatabaseIdentity.h"
#include "../src/SeedFileValidation.h"
#include "../src/UntrustedInput.h"
#include <chrono>

namespace AlterEgo::PublicSeed {
namespace fs=std::filesystem;
using Json=nlohmann::json;

template<class Produce>
bool StageSeedOutputIfChanged(const fs::path& output,Produce produce,const SeedCancellation& cancel={}){
    cancel.Checkpoint();
    RequireSeed(!fs::exists(output)&&!fs::is_symlink(output),"Destination already exists");
    const auto parent=fs::absolute(output).parent_path();
    fs::path stage;
    const auto nonce=std::chrono::steady_clock::now().time_since_epoch().count();
    for(unsigned i=0;i<100;++i){
        const auto attempt=parent/(".public-seed-"+std::to_string(nonce)+"-"+std::to_string(i));
        if(fs::create_directory(attempt)){stage=attempt;break;}
    }
    RequireSeed(!stage.empty(),"Cannot create private seed stage");
    struct Cleanup{fs::path path;~Cleanup(){std::error_code ec;fs::remove_all(path,ec);}} cleanup{stage};
    if(!produce(stage))return false;
    cancel.Checkpoint();
    RequireSeed(!fs::exists(output)&&!fs::is_symlink(output),"Destination already exists");
    fs::rename(stage,output);
    return true;
}

template<class Produce>
void StageSeedOutput(const fs::path& output,Produce produce){
    StageSeedOutputIfChanged(output,[&](const fs::path& stage){produce(stage);return true;});
}

inline Json ReadCandidateManifest(const fs::path& manifest){
    RequireSeed(RegularSeedFile(manifest,MaxSeedManifestBytes),"Invalid seed manifest size or path");
    std::string body(static_cast<size_t>(fs::file_size(manifest)),'\0');
    std::ifstream in(manifest,std::ios::binary);
    RequireSeed(bool(in.read(body.data(),static_cast<std::streamsize>(body.size())))&&in.peek()==std::char_traits<char>::eof(),
        "Cannot read seed manifest");
    return Untrusted::Parse(body,{MaxSeedManifestBytes,6000000,4096,24});
}

inline void WriteCandidateManifest(const fs::path& stage,Storage::Rev1::PublicDatabaseIdentity owner,Json& manifest,
    const SeedCancellation& cancel={}){
    const auto db=stage/owner.filename;
    RequireSeed(RegularSeedFile(db,MaxSeedDatabaseBytes),"Invalid standalone seed size");
    RequireStandaloneSeedFile(db);
    const auto bytes=fs::file_size(db);
    manifest["sha256"]=DigestFile(db,bytes,MaxSeedDatabaseBytes,cancel);
    manifest["bytes"]=bytes;
    std::ofstream out(stage/"manifest.json",std::ios::binary);
    out<<manifest.dump()<<'\n';out.close();
    RequireSeed(bool(out),"Cannot write manifest");
}

// The source provides typed reconciliation and qualification. This driver
// keeps the immutable baseline and fresh observations staged independently.
template<class VerifyBaseline,class Obtain,class Reconcile>
bool StageSeedRefresh(const fs::path& baseline,const fs::path& output,Storage::Rev1::PublicDatabaseIdentity owner,
    VerifyBaseline verifyBaseline,Obtain obtain,Reconcile reconcile,const SeedCancellation& cancel={}){
    return StageSeedOutputIfChanged(output,[&](const fs::path& stage){
        const auto prior=stage/"baseline",observed=stage/"observations";
        const auto source=baseline/owner.filename,manifest=baseline/"manifest.json";
        cancel.Checkpoint();
        RequireSeed(RegularSeedFile(source,MaxSeedDatabaseBytes)&&RegularSeedFile(manifest,MaxSeedManifestBytes),
            "Missing verified baseline; use an explicit initial generation for a clean reset");
        RequireStandaloneSeedFile(source);
        fs::create_directory(prior);
        fs::copy_file(source,prior/owner.filename);
        fs::copy_file(manifest,prior/"manifest.json");
        RequireStandaloneSeedFile(source);
        verifyBaseline(prior);
        cancel.Checkpoint();
        obtain(observed);
        cancel.Checkpoint();
        if(!reconcile(prior,observed,stage))return false;
        fs::remove_all(prior);
        fs::remove_all(observed);
        return true;
    },cancel);
}
}
