#include <windows.h>
#include <filesystem>
#include <iostream>
#include <string>
namespace fs=std::filesystem;
int wmain(int argc,wchar_t** argv){
    if(argc!=3)return 2;
    const auto dir=fs::temp_directory_path()/(L"ae-lifecycle-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    fs::create_directories(dir);
    const auto file=(dir/L"proof.db").wstring();
    const std::wstring prefix=L"Local\\ae-lifecycle-"+std::to_wstring(GetCurrentProcessId());
    for(const auto* raw:{L"unsafe",L"cooperative",L"exit",L"partial",L"active",L"queued",L"import",L"recover",L"background",L"failed-init"}){
        std::wstring mode(raw);
        // Keep interrupted import DB for the next independent recovery process.
        if(mode!=L"recover"){
            for(const auto* suffix:{L"",L"-wal",L"-shm",L"-journal"})fs::remove(file+suffix);
        }
        HANDLE ready=CreateEventW(nullptr,TRUE,FALSE,(prefix+L"-ready").c_str());
        HANDLE release=CreateEventW(nullptr,TRUE,FALSE,(prefix+L"-release").c_str());
        if(!ready||!release)return 3;
        STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
        std::wstring cmd=L"\""+std::wstring(argv[1])+L"\" \""+argv[2]+L"\" "+mode+L" \""+file+L"\" \""+prefix+L"\"";
        if(!CreateProcessW(argv[1],cmd.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi))return 4;
        CloseHandle(pi.hThread);
        const HANDLE handles[]={ready,pi.hProcess};
        const DWORD first=WaitForMultipleObjects(2,handles,FALSE,20000);
        const DWORD result=WaitForSingleObject(pi.hProcess,mode==L"unsafe"?3000:15000);
        DWORD code=0;GetExitCodeProcess(pi.hProcess,&code);
        bool ok=false;
        if(mode==L"unsafe")ok=first==WAIT_OBJECT_0&&result==WAIT_TIMEOUT;
        else if(mode==L"recover")ok=result==WAIT_OBJECT_0&&code==0;
        else ok=first==WAIT_OBJECT_0&&result==WAIT_OBJECT_0&&code==0;
        // Watchdog kills only the intentionally hung or failed test child.
        if(result==WAIT_TIMEOUT){TerminateProcess(pi.hProcess,90);WaitForSingleObject(pi.hProcess,5000);}
        CloseHandle(pi.hProcess);CloseHandle(ready);CloseHandle(release);
        std::wcout<<mode<<L": ready="<<first<<L" exit="<<result<<L" code="<<code<<L" "<<(ok?L"PASS":L"FAIL")<<std::endl;
        if(!ok)return 5;
    }
    fs::remove_all(dir);
    return 0;
}
