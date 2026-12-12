#include <stddef.h>
#define PROT_NOCACHE 0
void *mmap_device_memory(void *, size_t, int, int, unsigned long long);
int munmap_device_memory(void *, size_t);
