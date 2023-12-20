#include <stdio.h>
#include <lmc/version.h>

void lmk_printHelp() {
	printf("Landmark Compiler version %s (%d)\n", LMC_VERSION, LMC_VERSION_CODE);
	printf("Usage\n");
}
