#include <lmk/vector.h>
#include <lmk/string.h>

LmkVector* lmk_vec_init(LmkType type) {
	// The vector we are initializing
	LmkVector* this = (LmkVector*)malloc(sizeof(LmkVector));

	// Now to initialize the vector.
	this->length = 0;
	this->size = 4;
	this->type = type;
	this->cursor = 0;
	this->mutable = false;
	
	// They're all pointers inside of it anyways so allocate like this.
	this->single = sizeof(void*);
	this->raw = calloc(4, this->single);

	// If this is internally used then the items probably are not disposable
	this->disposableItems = this->type != Pointer;

	return this;
}

void lmk_vec_dealloc(LmkVector *this) {
	if(this->disposableItems) {
		// First, clear out the entries.
		for(int i = 0; i < this->size; ++i) {
			void* current = this->raw[i];

			// If this is not null, and it is not undefined.
			if(current != null && current != undefined) {
				// First, deallocate this pointer.
#ifdef LMK_DEBUG_ENVIRONMENT
				printf("%.16p\n", current);
#endif
				if(this->type == String) {
					lmk_str_dealloc((LmkString*)current);
				}

				else {
					free(current);
				}

				// After deallocating the reference, assign it the value undefined so the runtime would know that this
				// is something that was deliberately deallocated. Most likely by a call to delete
				this->raw[i] = undefined;
			} 
		}
	}

	// Finally, free up this vector.
	if(is_not_undefined(this->raw)) {
		free(this->raw); // Eliminate the contents of here.
		this->raw = undefined;
	}

	free(this); // Delete this variable
	this = undefined; // Assign it to undefined so you know that this is deleted.
}

size_t lmk_vec_indexOf(LmkVector *this, void *item) {
	for(size_t i = 0; i < this->size; i++) {
		if(this->raw[i] == item) {
			return i;
		}
	}

	return -1;
}

void *lmk_vec_itemAt(LmkVector *this, size_t index) {
	// If this is our of bounds..
	if(index >= this->size) {
		return undefined;
	}

	// Return the item in the vector at that index.
	return this->raw[index];
}

LmkVector *lmk_vec_init_sized(LmkType type, size_t size) {
	LmkVector* this = (LmkVector*)malloc(sizeof(LmkVector));
	
	// Now to initialize the vector.
	this->length = 0;
	this->size = size;
	this->type = type;
	this->cursor = 0;
	this->mutable = false;
	
	// They're all pointers inside of it anyways so allocate like this.
	this->single = sizeof(void*);
	this->raw = calloc(size, this->single);

	// If this is internally used then the items probably are not disposable
	this->disposableItems = this->type != Pointer;

	return this;
}

inline void lmk_vec_push(LmkVector *this, void *item) {
	if(!this->mutable) {
		return;
	}

	// If this vector is filled up...
	if(this->length + 1 >= this->size) {
#ifdef LMK_DEBUG_ENVIRONMENT
		printf("[Lmk::Debug] Reallocated the size of vector from %ld bytes to %ld bytes\n", this->size * this->single, (this->size + 32) * this->single);
#endif
		// Create the new array.
		void** new = calloc(this->size + 32, this->single);

		// Copy this much...
		memcpy(new, this->raw, this->single * this->size);
		free(this->raw); // Clean out the old one.

		// Then we remap.
		this->raw = new; // The new raw pointer is the new vector we just initialized.
		this->size += 32; // Increase the number of elements therein by 32
	}

	// Now, if this is far enough
	this->raw[this->length++] = item;
}

void* lmk_vec_next(LmkVector* this) {
	// If this is out of bounds...
	if(this->cursor >= this->length) {
		return undefined;
	}

	return this->raw[this->cursor++];
}

void* lmk_vec_previous(LmkVector* this) {
	if(this->cursor <= 0) {
		return undefined;
	}

	return this->raw[--(this->cursor)];
}