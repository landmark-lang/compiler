#ifndef LandmarkArena
#define LandmarkArena

#include <lmk/types.h>

typedef struct __LMK_ARENA {
	void** data;
	size_t size;
	size_t length; 
}	LmkAllocationTracker;



extern LmkAllocationTracker* __arena;

LmkAllocationTracker* lmk_alloc_init();

void lmk_alloc_dealloc(LmkAllocationTracker* this);

void* lmk_alloc_alloc(LmkAllocationTracker* this, size_t size);

void lmk_alloc_free(LmkAllocationTracker* this, void* ptr);
#endif