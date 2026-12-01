#include "NativeAccountCredentials.h"
#include <windows.h>
#include <wincred.h>
#include <stdexcept>

namespace AlterEgo::NativeAccounts::CredentialStore {
namespace {
std::string Target(const std::string& id){return "AlterEgo/GW2/"+id;}
}
std::string ReadKey(const std::string& id){
    PCREDENTIALA cred=nullptr;
    if(!CredReadA(Target(id).c_str(),CRED_TYPE_GENERIC,0,&cred)){
        if(GetLastError()==ERROR_NOT_FOUND)return {};
        throw std::runtime_error("Credential Manager read failed");
    }
    const auto release=[&]{if(cred->CredentialBlob&&cred->CredentialBlobSize)SecureZeroMemory(cred->CredentialBlob,cred->CredentialBlobSize);CredFree(cred);};
    try{
        if(!cred->CredentialBlob||!cred->CredentialBlobSize)throw std::runtime_error("Invalid stored credential");
        std::string result(reinterpret_cast<const char*>(cred->CredentialBlob),cred->CredentialBlobSize);
        release();return result;
    }catch(...){release();throw;}
}
std::string Key(const std::string& id){
    try{return ReadKey(id);}catch(...){return {};}
}
bool DeleteKey(const std::string& id){
    return CredDeleteA(Target(id).c_str(),CRED_TYPE_GENERIC,0)!=FALSE||GetLastError()==ERROR_NOT_FOUND;
}
bool SaveKey(const std::string& id,const std::string& key){
    std::string target=Target(id);CREDENTIALA cred{};cred.Type=CRED_TYPE_GENERIC;cred.TargetName=&target[0];
    cred.CredentialBlobSize=static_cast<DWORD>(key.size());cred.CredentialBlob=reinterpret_cast<LPBYTE>(const_cast<char*>(key.data()));
    cred.Persist=CRED_PERSIST_LOCAL_MACHINE;return CredWriteA(&cred,0)!=FALSE;
}
}
