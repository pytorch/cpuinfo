#include <stdio.h>
#include <stdlib.h>

#include <dlfcn.h>
#include <elf.h>
#include <errno.h>

/* Some C libraries (for example old uClibc-ng) do not have sys/auxv.h */
#ifndef AT_HWCAP
#define AT_HWCAP 16
#endif
#ifndef AT_HWCAP2
#define AT_HWCAP2 26
#endif

#include <cpuinfo.h>

typedef unsigned long (*getauxval_function_t)(unsigned long);

int main(int argc, char** argv) {
	void* libc = dlopen("libc.so", RTLD_NOW);
	if (libc == NULL) {
		fprintf(stderr, "Error: failed to load libc.so: %s\n", dlerror());
		exit(EXIT_FAILURE);
	}

	getauxval_function_t getauxval = (getauxval_function_t)dlsym(libc, "getauxval");
	if (getauxval == NULL) {
		fprintf(stderr, "Error: failed to locate getauxval in libc.so: %s", dlerror());
		exit(EXIT_FAILURE);
	}

	printf("AT_HWCAP = 0x%08lX\n", getauxval(AT_HWCAP));
#if CPUINFO_ARCH_ARM
	printf("AT_HWCAP2 = 0x%08lX\n", getauxval(AT_HWCAP2));
#endif

	return 0;
}
