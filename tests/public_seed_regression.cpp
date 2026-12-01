#include "public_seed_regression.h"
#include "../tools/public_seed_cli.h"

int main(int argc,char** argv){
    if(argc!=3){std::cerr<<"usage: ae_public_seed_regression FIXTURE CMAKE\n";return 1;}
    try{AlterEgo::PublicSeed::Regression::Run(std::filesystem::u8path(argv[1]),argv[2],SeedToolMain);return 0;}
    catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
