#include "wiki_seed_cli.h"
#include <csignal>
namespace {
volatile std::sig_atomic_t stopped=0;
void Stop(int){stopped=1;}
bool Cancelled(void*) noexcept{return stopped!=0;}
}
int main(int argc,char** argv){
    std::signal(SIGINT,Stop);
    std::signal(SIGTERM,Stop);
    return AlterEgo::WikiSeedHost::Run(argc,argv,{Cancelled,nullptr});
}
