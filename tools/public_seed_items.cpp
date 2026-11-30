#include "public_seed_cli.h"

// Host executable entry only; the separate regression driver calls the same
// SeedToolMain implementation and links the same portable Data Core.
int main(int argc,char** argv){return SeedToolMain(argc,argv);}
