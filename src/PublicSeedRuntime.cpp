#include "PublicSeedRuntime.h"
#include "PublicSeedStage.h"
#include "WikiSeedStartup.h"
#include "SettingsStore.h"
#include "BackgroundWorkers.h"
#include "HttpSafety.h"
#include <commdlg.h>
#include <mutex>
#include <atomic>

namespace AlterEgo::PublicSeedRuntime {
namespace {
using namespace PublicSeed;
namespace fs=std::filesystem;
Preferences preferences;
std::mutex stateMutex;
State state;
std::atomic<bool> cancelled{false};
bool IsCancelled(void*) noexcept{return cancelled.load()||Background::Workers().Stopping();}
SeedCancellation Cancellation(){return {IsCancelled,nullptr};}
void Publish(bool busy,std::string message,bool pending){
    std::lock_guard<std::mutex> lock(stateMutex);
    state={busy,std::move(message),pending};
}
void Progress(std::string message){
    std::lock_guard<std::mutex> lock(stateMutex);state.message=std::move(message);
}
bool Begin(const std::string& root,const char* message){
    std::lock_guard<std::mutex> lock(stateMutex);
    if(state.busy||Background::Workers().Stopping())return false;
    cancelled=false;
    state={true,message,state.pending};
    (void)root;return true;
}
bool Pending(const fs::path& root){
    return Stage::HasPending(root)||Stage::HasPending(root,Stage::WikiPolicy);
}
std::string DownloadUrl(bool full,bool wiki){
    const std::string prefix="https://github.com/abeachco-git/alter_ego/releases/download/";
    if(wiki)return prefix+"wiki-reference-v2/wiki-reference.zip";
    return prefix+"public-seed-v1/public-seed-"+(full?"full":"standard")+".zip";
}
bool AssetUrl(const std::string& url){
    if(url==DownloadUrl(false,false)||url==DownloadUrl(true,false)||url==DownloadUrl(false,true)||
        url=="https://github.com/abeachco-git/alter_ego/releases/download/wiki-reference-v1/wiki-reference.zip")return true;
    if(url.size()>16384)return false;
    for(unsigned char c:url)if(c<=32||c==127||c=='\\')return false;
    return url.rfind("https://release-assets.githubusercontent.com/",0)==0||
        url.rfind("https://objects.githubusercontent.com/",0)==0;
}
int Code(HINTERNET request){
    DWORD code=0,size=sizeof(code);
    if(!HttpQueryInfoA(request,HTTP_QUERY_STATUS_CODE|HTTP_QUERY_FLAG_NUMBER,&code,&size,nullptr))return 0;
    return static_cast<int>(code);
}
void GetArchive(bool full,bool wiki,const fs::path& path,const SeedCancellation& cancel){
    using namespace HttpSafety;
    const auto deadline=BeginRequest();
    auto ready=[&](){cancel.Checkpoint();RequireSeed(Ready(deadline),"Seed download timed out");};
    std::string url=DownloadUrl(full,wiki);
    Handle session(InternetOpenA("AlterEgo/PublicSeed",INTERNET_OPEN_TYPE_PRECONFIG,nullptr,nullptr,0));
    RequireSeed(bool(session),"Cannot open seed download session");
    Configure(session);
    for(unsigned hop=0;hop<5;++hop){
        ready();RequireSeed(AssetUrl(url),"Unexpected seed download redirect");
        Handle request(InternetOpenUrlA(session,url.c_str(),nullptr,0,
            INTERNET_FLAG_SECURE|INTERNET_FLAG_RELOAD|INTERNET_FLAG_NO_CACHE_WRITE|
            INTERNET_FLAG_NO_AUTO_REDIRECT|INTERNET_FLAG_NO_COOKIES|INTERNET_FLAG_NO_AUTH,0));
        RequireSeed(bool(request),"Cannot connect to seed download");ready();
        const int code=Code(request);
        // Fall back only when the new release does not exist, never after invalid v2 bytes.
        if(wiki&&hop==0&&code==404){
            url="https://github.com/abeachco-git/alter_ego/releases/download/wiki-reference-v1/wiki-reference.zip";
            continue;
        }
        if(code==301||code==302||code==303||code==307||code==308){
            char location[16385]{};DWORD n=sizeof(location);
            RequireSeed(HttpQueryInfoA(request,HTTP_QUERY_LOCATION,location,&n,nullptr)&&n&&n<sizeof(location),
                "Invalid seed download redirect");
            std::string next(location,n);
            RequireSeed(next.find('\0')==std::string::npos&&AssetUrl(next),"Unexpected seed download redirect");
            url=std::move(next);continue;
        }
        RequireSeed(code==200,"GitHub seed download unavailable");
        DWORD advertised=0,sz=sizeof(advertised);
        if(HttpQueryInfoA(request,HTTP_QUERY_CONTENT_LENGTH|HTTP_QUERY_FLAG_NUMBER,&advertised,&sz,nullptr))
            RequireSeed(advertised>0&&advertised<=MaxSeedArchiveBytes,"Seed archive exceeds download limit");
        std::ofstream output(path,std::ios::binary);
        RequireSeed(bool(output),"Cannot create seed download stage");
        size_t total=0;std::array<char,64*1024> bytes{};
        for(;;){
            ready();DWORD n=0;
            RequireSeed(InternetReadFile(request,bytes.data(),static_cast<DWORD>(bytes.size()),&n),"Interrupted seed download");
            ready();if(!n)break;
            RequireSeed(n<=MaxSeedArchiveBytes-total,"Seed archive exceeds download limit");
            RequireSeed(bool(output.write(bytes.data(),n)),"Cannot write seed download stage");total+=n;
        }
        output.close();
        RequireSeed(bool(output)&&total>0&&(!advertised||total==advertised),"Incomplete seed download");
        return;
    }
    throw std::runtime_error("Too many seed download redirects");
}
void Acquire(const fs::path& root,bool full,const SeedCancellation& cancel,bool wiki=false){
    const auto base=Stage::Root(root);
    Stage::PruneOnExit prune{base};
    Stage::Ensure(base);
    Storage::CheckMaintenancePath(base,"public-seed/download.tmp");
    const auto tmp=base/"public-seed"/"download.tmp";
    // Only the exclusive seed operation may own this path; a previous
    // interrupted operation is never a pending candidate.
    if(SeedPathPresent(tmp)){
        RequireSeed(fs::is_regular_file(fs::symlink_status(tmp)),"Unsafe seed download stage");
        fs::remove(tmp);
    }
    struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove(p,ec);}} cleanup{tmp};
    Progress(wiki?"Downloading Wiki seed...":"Downloading public seed...");
    GetArchive(full,wiki,tmp,cancel);
    Progress(wiki?"Validating Wiki seed...":"Validating public seed...");
    if(wiki)WikiSeed::StageFile(root,tmp,true,cancel);
    else Stage::StageFile(root,tmp,true,cancel);
}
void LoadPreferences(const std::string& root){
    preferences={};
    try{
        const auto doc=Settings::Load(root,"settings.json");
        if(!doc)return;
        if(doc->contains("seed_auto_bootstrap")&&doc->at("seed_auto_bootstrap").is_boolean())
            preferences.automatic=doc->at("seed_auto_bootstrap").get<bool>();
        if(doc->contains("seed_profile")&&doc->at("seed_profile").is_string())
            preferences.full=doc->at("seed_profile")=="full";
    }catch(...){}
}
void Finish(const fs::path& root,std::string message){
    Publish(false,std::move(message),Pending(root));
}
void ReportImport(const fs::path& root,InstallResult result,const ImportReport& report){
    if(result==InstallResult::Installed)Finish(root,DescribeImport(report));
    else if(result==InstallResult::Rejected)Finish(root,"Public seed rejected or import failed; normal retrieval available.");
    else Finish(root,"No pending seed.");
}
bool ImportLegacy(const fs::path& root,const SeedCancellation& cancel){
    const auto base=Stage::Root(root);
    const auto relative=fs::path("public-seed")/Storage::Rev1::ArenaNet.filename;
    Storage::CheckMaintenancePath(base,relative);
    const auto source=base/relative;
    if(!SeedPathPresent(source))return false;
    auto checksum=source;checksum+=".sha256";
    ImportReport report;InstallResult result=InstallResult::Rejected;
    try{
        Progress("Importing manually supplied public seed...");
        result=Stage::InstallLegacy(base,cancel,&report);
    }catch(...){}
    if(result==InstallResult::Rejected&&!IsCancelled(nullptr)){
        // Preserve the supplied file after a completed failure, without
        // repeating the same failed import on every startup.
        try{
            if(fs::is_regular_file(fs::symlink_status(source))){
                for(unsigned i=0;i<100;++i){
                    auto rejected=source;rejected+=".rejected-"+std::to_string(i);
                    if(SeedPathPresent(rejected))continue;
                    fs::rename(source,rejected);
                    if(fs::is_regular_file(fs::symlink_status(checksum))){
                        auto rejectedChecksum=rejected;rejectedChecksum+=".sha256";
                        if(!SeedPathPresent(rejectedChecksum))fs::rename(checksum,rejectedChecksum);
                    }
                    break;
                }
            }
        }catch(...){}
    }
    ReportImport(root,result,report);return true;
}
}
Preferences& Preference(){return preferences;}
State Status(){std::lock_guard<std::mutex> lock(stateMutex);return state;}
void Initialize(const std::string& root,bool publicReset){
    LoadPreferences(root);cancelled=false;
    const auto dir=fs::u8path(root);
    Publish(true,"Checking public seed...",Pending(dir));
    const auto cancel=Cancellation();
    try{
        const auto base=Stage::Root(dir);
        Stage::RemoveInterruptedDownload(base);
        const auto cacheRelative=fs::path("cache")/Storage::Rev1::ArenaNet.filename;
        Storage::CheckMaintenancePath(base,cacheRelative);
        const bool newDatabase=!SeedPathPresent(base/cacheRelative);
        if(!Stage::HasPending(dir)){
            Stage::Sweep(base);
            if(ImportLegacy(dir,cancel))return;
            if(preferences.automatic&&(newDatabase||publicReset))
                Acquire(dir,preferences.full,cancel);
        }
        if(Stage::HasPending(dir)){
            Progress("Importing public seed...");
            ImportReport report;const auto result=Stage::Consume(dir,cancel,&report);
            ReportImport(dir,result,report);
        }else Finish(dir,"No pending seed.");
    }catch(const std::exception& e){Finish(dir,std::string("Public seed unavailable: ")+e.what()+". Normal retrieval available.");}
    catch(...){Finish(dir,"Public seed unavailable; normal retrieval available.");}
}
void InitializeWiki(const std::string& root,const WikiEvents::Snapshot* embedded,bool automatic){
    const auto dir=fs::u8path(root);
    Publish(true,"Checking Wiki seed...",Pending(dir));
    const auto cancel=Cancellation();
    try{
        const auto result=WikiSeed::InitializeWithDownload(dir,embedded,automatic,
            [&]{Acquire(dir,false,cancel,true);},cancel);
        if(result==InstallResult::Installed)Finish(dir,"Wiki seed imported.");
        else if(result==InstallResult::Rejected)Finish(dir,"Wiki seed rejected; existing cache and fallbacks retained.");
        else Finish(dir,"No pending Wiki seed.");
    }catch(const std::exception& e){Finish(dir,std::string("Wiki seed unavailable: ")+e.what()+". Existing cache and fallbacks retained.");}
    catch(...){Finish(dir,"Wiki seed unavailable; existing cache and fallbacks retained.");}
}
void Download(const std::string& root,bool wiki){
    if(!Begin(root,wiki?"Downloading Wiki seed...":"Downloading public seed..."))return;
    const auto dir=fs::u8path(root);const bool full=preferences.full;
    Background::Workers().Launch([dir,full,wiki]{
        try{Acquire(dir,full,Cancellation(),wiki);Finish(dir,"Seed ready - pending next startup.");}
        catch(const std::exception& e){Finish(dir,IsCancelled(nullptr)?"Seed download cancelled.":std::string("Seed download failed: ")+e.what());}
        catch(...){Finish(dir,"Seed download failed.");}
    },[dir]{Finish(dir,"Seed download unavailable or cancelled.");});
}
void ChooseLocal(const std::string& root,bool wiki){
    if(Status().busy||Background::Workers().Stopping())return;
    wchar_t file[32768]{};
    OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.lpstrFile=file;
    dialog.nMaxFile=static_cast<DWORD>(sizeof(file)/sizeof(file[0]));
    dialog.lpstrTitle=wiki?L"Select Alter Ego Wiki seed":L"Select Alter Ego public seed";
    dialog.lpstrFilter=L"Public seed files\0*.zip;*.db;*.sqlite;*.sqlite3\0All files\0*.*\0";
    dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    if(GetOpenFileNameW(&dialog)!=TRUE)return;
    const auto source=fs::path(file),dir=fs::u8path(root);
    if(!Begin(root,"Validating public seed..."))return;
    Background::Workers().Launch([dir,source,wiki]{
        try{
            if(wiki)WikiSeed::StageFile(dir,source,false,Cancellation());
            else Stage::StageFile(dir,source,false,Cancellation());
            Finish(dir,"Seed ready - pending next startup.");
        }
        catch(const std::exception& e){Finish(dir,IsCancelled(nullptr)?"Seed import cancelled.":std::string("Seed rejected: ")+e.what());}
        catch(...){Finish(dir,"Seed rejected.");}
    },[dir]{Finish(dir,"Seed staging unavailable or cancelled.");});
}
void Cancel(){cancelled=true;}
}
