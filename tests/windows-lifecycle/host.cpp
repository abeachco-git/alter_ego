#include <windows.h>
#include <string>
#include <iostream>
int wmain(int argc,wchar_t** argv){
    if(argc!=5)return 2;
    const auto mode=std::wstring(argv[2]);
    const std::wstring prefix=argv[4];
    HANDLE ready=OpenEventW(EVENT_MODIFY_STATE|SYNCHRONIZE,FALSE,(prefix+L"-ready").c_str());
    HANDLE release=OpenEventW(SYNCHRONIZE,FALSE,(prefix+L"-release").c_str());
    if(!ready||!release)return 3;
    const bool repeated=mode.rfind(L"cooperative",0)==0;
    DWORD baseline=0,peak=0,last=0;
    HMODULE resident=nullptr;
    for(int i=0;i<(repeated?32:1);++i){
        HMODULE dll=resident?resident:LoadLibraryW(argv[1]);if(!dll)return 4;
        if(mode==L"cooperative-resident")resident=dll;
        using Run=int(*)(const wchar_t*,const wchar_t*,HANDLE,HANDLE);
        auto run=reinterpret_cast<Run>(GetProcAddress(dll,"Run"));if(!run)return 5;
        if(mode==L"cooperative-module-only")SetEvent(ready);
        else {const int rc=run(argv[2],argv[3],ready,release);if(rc)return rc;}
        if((repeated&&!resident)||mode==L"recover"||mode==L"failed-init"){if(!FreeLibrary(dll))return 6;}
        if(repeated){
            DWORD handles=0;if(!GetProcessHandleCount(GetCurrentProcess(),&handles))return 7;
            if(i==0)baseline=handles;
            if(handles>peak)peak=handles;last=handles;
            std::wcout<<mode<<L" cycle="<<i+1<<L" handles="<<handles<<std::endl;
        }
    }
    if(resident&&!FreeLibrary(resident))return 6;
    if(repeated){
        std::wcout<<mode<<L" baseline="<<baseline<<L" peak="<<peak<<L" last="<<last<<std::endl;
        if(peak>baseline+4)return 8;
    }
    // Actual loader shutdown, not TerminateProcess which bypasses DLL teardown.
    ExitProcess(0);
}
