#pragma once
#include "../src/SeedChecksum.h"
namespace AlterEgo::WikiSeedHost {
int Run(int argc,char** argv,const PublicSeed::SeedCancellation& cancel={});
}
