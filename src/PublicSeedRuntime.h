#pragma once
#include <string>
namespace AlterEgo::WikiEvents {struct Snapshot;}
namespace AlterEgo::PublicSeedRuntime {
struct Preferences {bool automatic=true;bool full=false;};
struct State {bool busy=false;std::string message;bool pending=false;};
Preferences& Preference(); // Host/UI owner only.
State Status();
void Initialize(const std::string& root,bool publicReset);
void InitializeWiki(const std::string& root,const WikiEvents::Snapshot* embedded);
void Download(const std::string& root,bool wiki=false);
void ChooseLocal(const std::string& root,bool wiki=false);
void Cancel();
}
