#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <thread>
#include <filesystem>
#include <iostream>
#include <string>
namespace fs=std::filesystem;
// Local deterministic HTTP source: send one part of a larger response and
// keep the socket open until the child exits. No external service or secrets.
class SlowServer {
    SOCKET listener_=INVALID_SOCKET;
    HANDLE done_=nullptr;
    std::thread thread_;
    bool started_=false;
public:
    ~SlowServer(){
        if(done_)SetEvent(done_);
        if(thread_.joinable())thread_.join();
        if(listener_!=INVALID_SOCKET)closesocket(listener_);
        if(done_)CloseHandle(done_);
        if(started_)WSACleanup();
    }
    bool Start(){
        WSADATA data{};if(WSAStartup(MAKEWORD(2,2),&data))return false;
        started_=true;
        listener_=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
        if(listener_==INVALID_SOCKET)return false;
        sockaddr_in address{};address.sin_family=AF_INET;address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
        if(bind(listener_,reinterpret_cast<sockaddr*>(&address),sizeof(address))||
           listen(listener_,1))return false;
        int size=sizeof(address);
        if(getsockname(listener_,reinterpret_cast<sockaddr*>(&address),&size))return false;
        if(!SetEnvironmentVariableW(L"AE_LIFECYCLE_HTTP_PORT",std::to_wstring(ntohs(address.sin_port)).c_str()))return false;
        done_=CreateEventW(nullptr,TRUE,FALSE,nullptr);if(!done_)return false;
        thread_=std::thread([this]{
            fd_set read;FD_ZERO(&read);FD_SET(listener_,&read);timeval limit{15,0};
            if(select(0,&read,nullptr,nullptr,&limit)<=0)return;
            SOCKET client=accept(listener_,nullptr,nullptr);if(client==INVALID_SOCKET)return;
            DWORD timeout=5000;setsockopt(client,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<const char*>(&timeout),sizeof(timeout));
            setsockopt(client,SOL_SOCKET,SO_SNDTIMEO,reinterpret_cast<const char*>(&timeout),sizeof(timeout));
            char input[4096];if(recv(client,input,sizeof(input),0)>0){
                const std::string bytes="HTTP/1.1 200 OK\r\nContent-Length: 65536\r\nConnection: close\r\n\r\n"+std::string(16384,'x');
                size_t offset=0;while(offset<bytes.size()){
                    const int sent=send(client,bytes.data()+offset,static_cast<int>(bytes.size()-offset),0);
                    if(sent<=0)break;offset+=static_cast<size_t>(sent);
                }
                WaitForSingleObject(done_,25000);
            }
            closesocket(client);
        });return true;
    }
};
int wmain(int argc,wchar_t** argv){
    if(argc!=3)return 2;
    const auto dir=fs::temp_directory_path()/(L"ae-lifecycle-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    fs::create_directories(dir);
    const auto file=(dir/L"proof.db").wstring();
    const std::wstring prefix=L"Local\\ae-lifecycle-"+std::to_wstring(GetCurrentProcessId());
    bool allPassed=true;
    for(const auto* raw:{L"cooperative-module-only",L"cooperative-thread",L"cooperative-sync",L"cooperative-repository",L"cooperative-background",L"cooperative-metadata",L"cooperative-resident",L"unsafe",L"cooperative",L"exit",L"partial",L"active",L"queued",L"import",L"recover",L"background",L"failed-init",L"waits",L"migration",L"migration-recover",L"download",L"download-recover"}){
        std::wstring mode(raw);
        // Keep interrupted import DB for the next independent recovery process.
        if(mode!=L"recover"&&mode!=L"migration-recover"&&mode!=L"download-recover"){
            for(const auto* suffix:{L"",L"-wal",L"-shm",L"-journal"})fs::remove(file+suffix);
        }
        HANDLE ready=CreateEventW(nullptr,TRUE,FALSE,(prefix+L"-ready").c_str());
        HANDLE release=CreateEventW(nullptr,TRUE,FALSE,(prefix+L"-release").c_str());
        if(!ready||!release)return 3;
        SlowServer server;
        if(mode==L"download"&&!server.Start())return 6;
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
        if(!ok)allPassed=false;
    }
    fs::remove_all(dir);
    return allPassed?0:5;
}
