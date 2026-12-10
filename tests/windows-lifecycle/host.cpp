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
    DWORD baseline=0;
    for(int i=0;i<(mode==L"cooperative"?32:1);++i){
        HMODULE dll=LoadLibraryW(argv[1]);if(!dll)return 4;
        using Run=int(*)(const wchar_t*,const wchar_t*,HANDLE,HANDLE);
        auto run=reinterpret_cast<Run>(GetProcAddress(dll,"Run"));if(!run)return 5;
        const int rc=run(argv[2],argv[3],ready,release);if(rc)return rc;
        if(mode==L"cooperative"||mode==L"recover"||mode==L"failed-init"){if(!FreeLibrary(dll))return 6;}
        if(mode==L"cooperative"){
            DWORD handles=0;if(!GetProcessHandleCount(GetCurrentProcess(),&handles))return 7;
            if(i==0)baseline=handles;
            else if(handles>baseline+4)return 8;
        }
    }
    // Actual loader shutdown, not TerminateProcess which bypasses DLL teardown.
    ExitProcess(0);
}
