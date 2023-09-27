#include <lmk/vector.h>
#include <lmk/string.h>
#include <lmk/alloc_tracker.h>

LmkVector* lmk_vec_init(LmkType type) {
	// The vector we are initializing
	LmkVector* this = (LmkVector*)lmk_alloc_alloc(__arena, sizeof(LmkVector));

	// Now to initialize the vector.
	this->length = 0;
	this->size = 4;
	this->type = type;
	this->cursor = 0;

	// They're all pointers inside of it anyways so allocate like this.
	this->single = sizeof(void*);
	this->raw = lmk_alloc_alloc(__arena, 4 * this->single);

	// If this is internally used then the items probably are not disposable
	this->disposableItems = this->type != TypePointer;

	return this;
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

LmkVector* lmk_vec_clone(LmkVector* this) {
	LmkVector* vector = (LmkVector*)lmk_alloc_alloc(__arena, sizeof(LmkVector));
	vector->length = this->length;
	vector->cursor = this->cursor;
	vector->disposableItems = this->disposableItems;
	vector->mutable = this->mutable;
	vector->single = this->single;
	vector->size = this->size;
	vector->type = this->type;

	if(is_not_undefined(this->raw)) {
		vector->raw = lmk_alloc_alloc(__arena, vector->size * vector->single);
		memcpy(vector->raw, this->raw, this->single * this->size);
	}

	return vector;
}

LmkVector *lmk_vec_init_sized(LmkType type, size_t size) {
	LmkVector* this = (LmkVector*)lmk_alloc_alloc(__arena, sizeof(LmkVector));
	
	// Now to initialize the vector.
	this->length = 0;
	this->size = size;
	this->type = type;
	this->cursor = 0;
	this->mutable = false;
	
	// They're all pointers inside of it anyways so allocate like this.
	this->single = sizeof(void*);
	this->raw = lmk_alloc_alloc(__arena, size * this->single);

	// If this is internally used then the items probably are not disposable
	this->disposableItems = this->type != TypePointer;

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
		void** new = lmk_alloc_alloc(__arena, (this->size + 32) * this->single);

		// Copy this much...
		memcpy(new, this->raw, this->single * this->size);

		// Then we remap.
		this->raw = new; // The new raw pointer is the new vector we just initialized.
		this->size += 32; // Increase the number of elements therein by 32
	}

	// Now, if this is far enough
	this->raw[this->length++] = item;
}

void* lmk_vec_next(LmkVector* this) {
	if(is_undefined(this)) {
		return undefined;
	}

	// If this is out of bounds...
	if(this->cursor >= this->length) {
		this->cursor = 0; // Reset the cursor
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