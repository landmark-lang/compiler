#include <lmk/alloc_tracker.h>
#include <unistd.h>
#include <errno.h>

static inline boolean alloc_isMapped(LmkAllocMeta* alloc) {
	if(is_undefined(alloc)) {
		return false;
	}

	// Return true;
	return true;
}

static inline 
void alloc_free(LmkAllocationTracker* this, LmkAllocMeta* alloc) {
	free(alloc->value);

	// Remove the memory it used second!
	this->total -= alloc->size;
	free(alloc); // Deallocate the current pointer.

	// Make this a tombstone third!
	alloc = null; // Now, make it null.
}

// Create a brand new memory arena.
LmkAllocationTracker* lmk_alloc_init() {
	LmkAllocationTracker* arena = calloc(1, sizeof(LmkAllocationTracker));
	arena->data = calloc(1024, sizeof(LmkAllocMeta*));
	arena->size = 1024;
	arena->length = 0;
	arena->total = 0;
	return arena;
}

void lmk_alloc_dealloc(LmkAllocationTracker* this) {
	for(int i = 0; i < this->length; ++i) {
		if(alloc_isMapped(this->data[i])) {
			// We freed this.
			alloc_free(this, this->data[i]);
		}
	}

	// Yeah, this is no longer defined too.
	free(this->data);
	free(this);

	// Something like this.
	this = null;
}

void* lmk_alloc_alloc(LmkAllocationTracker* this, size_t size) {
	if(this->length + 1 >= this->size) {
		// Create the new array.
		LmkAllocMeta** new = calloc(this->size + 32, sizeof(LmkAllocMeta*));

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
	void* value = calloc(1, size);
	this->total += size; // Yeah, keep track of how much more memory is being used.

	// Now.. to build this particular allocation.
	this->data[this->length] = calloc(1, sizeof(LmkAllocMeta));
	this->data[this->length]->size = size;
	this->data[this->length++]->value = value; // This fine.

	// Return the pointer at the end.
	return value;
}

void lmk_alloc_free(LmkAllocationTracker* this, void* ptr) {
	if(is_undefined(ptr)) {
		return;
	}

	// This is fair enough.
	for(int i = 1; i < this->length; ++i) {
		if(is_not_undefined(this->data[i]) && ptr == this->data[i]->value) {
			// Deallocate the memory it references first!
			alloc_free(this, this->data[i]);
			this->data[i] = null;
			ptr = null;
		}
	}
}