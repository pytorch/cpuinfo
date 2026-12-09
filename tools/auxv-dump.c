#include <stdio.h>
#include <stdlib.h>

#if defined(__ANDROID__)
#include <dlfcn.h>
#endif
#include <errno.h>
#include <sys/auxv.h>

#include <cpuinfo.h>

#if defined(__ANDROID__)
typedef unsigned long (*getauxval_function_t)(unsigned long);
#endif

int main(int argc, char** argv) {
#if defined(__ANDROID__)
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
#endif

	printf("AT_HWCAP = 0x%08lX\n", getauxval(AT_HWCAP));
#if CPUINFO_ARCH_ARM
	printf("AT_HWCAP2 = 0x%08lX\n", getauxval(AT_HWCAP2));
#endif

	return 0;
}
