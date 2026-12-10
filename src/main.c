#include <stdio.h>

#include "tpin_malloc.h"



void print_pointer_value(int *xs, size_t sz)
{
	for (int *ptr = xs; ptr < xs + sz; ptr++) {
		printf("Value: %d \t Address: %p\n", *ptr, (void *)ptr);
	}
}

int main()
{
	int *xs = (int *) tpin_malloc(sizeof(int) * 10);
	int *ys = (int *) tpin_malloc(sizeof(int) * 10);
	if (!xs || !ys) {
		printf("Memory not Allocated\n");
		return 0;
	}
	for (int i = 0; i < 10; i++) {
		xs[i] = i;
		ys[i] = i*2;
	}
	print_pointer_value(xs, 10);
	printf("-----------\n");
	print_pointer_value(ys, 10);
	printf("-----------\n");

	printf("freeing second allocated chunk...\n");
	tpin_free(ys);
	printf("attempting to allocate a new chunk...\n");
	int *zs = (int *) tpin_malloc(sizeof(int) * 10);
	if (!zs) {
		printf("Memory not Allocated\n");
		return 0;
	}
	for (int i = 0; i < 10; i++) {
		zs[i] = i*3;
	}
	print_pointer_value(zs, 10);

	printf("Attempting to free a NULL pointer...\n");
	tpin_free(NULL);

	
	return 0;
}
