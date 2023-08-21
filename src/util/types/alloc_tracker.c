#include <lmk/alloc_tracker.h>

// Create a brand new memory arena.
LmkAllocationTracker* lmk_alloc_init() {
	LmkAllocationTracker* arena = calloc(1, sizeof(LmkAllocationTracker));
	arena->data = calloc(1024, sizeof(void*));
	arena->size = 1024;
	arena->length = 0;
	arena->total = 0;
	return arena;
}

void lmk_alloc_dealloc(LmkAllocationTracker* this) {
	for(int i = 0; i < this->length; ++i) {
		if(is_not_undefined(this->data[i])) {
			free(this->data[i]);
			this->data[i] = undefined;
		}
	}

	// Yeah, this is no longer defined too.
	free(this->data);
	free(this);
}

/**
 * @brief This
 * 
 * @param this 
 * @param size 
 * @return void* 
 */
void* lmk_alloc_alloc(LmkAllocationTracker* this, size_t size) {
	if(this->length + 1 >= this->size) {
		// Create the new array.
		void** new = calloc(this->size + 32, sizeof(void*));

		// Copy this much...
		for(int i = 0; i < this->length; ++i) {
			new[i] = this->data[i];
		}

		// Deallocate this since it is no longer needed.
		free(this->data);

		// Then we remap.
		this->data = new; // The new raw pointer is the new vector we just initialized.
		this->size += 32; // Increase the number of elements therein by 32
	}

	// Now, we return something interesting.
	void* value = malloc(size);
	memset(value, 0, size);
	this->total += size; // Yeah, keep track of how much more memory is being used.
	this->data[this->length++] = value;
	return value;
}

void lmk_alloc_free(LmkAllocationTracker* this, void* ptr) {
	// This is fair enough.
	for(int i = 1; i < this->length; ++i) {
		void* current = this->data[i];

		if(ptr == current) {
			free(this->data[i]);
			this->data[i] = undefined;
			ptr = undefined; // This is not undefined too.
		}
	}
}