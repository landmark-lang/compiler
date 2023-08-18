#include <lmk/alloc_tracker.h>
#include <stdalign.h>

// Create a brand new memory arena.
LmkAllocationTracker* lmk_alloc_init() {
	LmkAllocationTracker* arena = calloc(1, sizeof(LmkAllocationTracker));
	arena->data = calloc(1024 / sizeof(void*), sizeof(void*));
	arena->size = 1024 / sizeof(void*);
	arena->length = 0;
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
		void** new = calloc(this->size + 32, sizeof(char));

		// Copy this much...
		for(int i = 0; i < this->length; i++) {
			new[i] = this->data[i];
		}

		// Deallocate this since we no longer need it.
		free(this->data);

		// Then we remap.
		this->data = new; // The new raw pointer is the new vector we just initialized.
		this->size += 32; // Increase the number of elements therein by 32
	}

	// Now, we return something interesting.
	void* value = malloc(size);
	memset(value, 0, size);
	this->data[this->length++] = value;
	return value;
}

void lmk_alloc_free(LmkAllocationTracker* this, void* ptr) {
	uintptr_t compare = (uintptr_t)ptr;

	// This is fair enough.
	for(int i = 1; i < this->length; ++i) {
		void* current = this->data[i];
		uintptr_t kinda = (uintptr_t)current;

		if(kinda == compare) {
			free(this->data[i]);
			this->data[i] = undefined;
			ptr = undefined; // This is not undefined too.
		}
	}
}