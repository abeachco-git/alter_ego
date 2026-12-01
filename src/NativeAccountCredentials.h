#pragma once
#include <string>
namespace AlterEgo::NativeAccounts::CredentialStore {
std::string ReadKey(const std::string& id);
std::string Key(const std::string& id);
bool DeleteKey(const std::string& id);
bool SaveKey(const std::string& id,const std::string& key);
}
