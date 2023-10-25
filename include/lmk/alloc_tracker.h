#ifndef LandmarkArena
#define LandmarkArena

#include <lmk/types.h>

// Use miscellaneous memory functions.
#define __USE_MISC 1

typedef struct {
	void* value;
	size_t size;
}	LmkAllocMeta;

typedef struct __LMK_ARENA {
	LmkAllocMeta** data;
	size_t size;
	size_t length; 
	size_t total;
}	LmkAllocationTracker;


/**
 * @since 0.0.1
 * @brief This is the collective memory management abstraction for the Landmark compiler or virtual machine as is
 * applicable. This is used to keep track of all objects allocated in a specific context and then deallocate them
 * later on and is required. Basically. It is kind of like a "dynamic arena";
 */
extern LmkAllocationTracker* __arena;

/**
 * @since 0.0.1
 * @brief Initialize a new memory allocation tracker that we can use to keep track of the memory used during the 
 * runtime of a given Landmark context. Be it at compile time or at runtime. This assists with adding the concept
 * of lifetimes to C programming since all the variables that are kept inside that allocation tracker would be
 * deallocated in one fell swoop.
 */
LmkAllocationTracker* lmk_alloc_init();

/**
 * @since 0.0.1
 * @brief This is used to deallocate an allocation tracker instance. This deallocates all variables associated with
 * it so caution is advised to be exercised when working with this.
 */
void lmk_alloc_dealloc(LmkAllocationTracker* this);

/**
 * @since 0.0.1
 * @brief This is used to allocate memory from the program heap and add the pointer of the memory location to the 
 * variables we are watching. Like malloc, this allocates a region of memory with a fixed size.
 */
void* lmk_alloc_alloc(LmkAllocationTracker* this, size_t size);

/**
 * @since 0.0.1
 * @brief This is used ot deallocate any object from the allocation tracker without deallocating the others. It is
 * an especially rarely used operation which should generally be avoided to isolate memory management bugs that can
 * arise from its misuse.
 */
void lmk_alloc_free(LmkAllocationTracker* this, void* ptr);
#endif