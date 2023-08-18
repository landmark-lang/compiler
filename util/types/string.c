#include <lmk/string.h>
#include <endian.h>
#include <lmk/alloc_tracker.h>

LmkString* str_fromInt(int i, int radix) {
	LmkString* str = lmk_str_init(null, true);
	int current = i;

	// Base... 37?
	char map[] = "0123456789abcdefghijklmnopqrstuvwxyz";

	if(current < 0) {
		lmk_str_push_char(str, '-');
		current = -current; // This is fair enough.	
	}

	if((current / radix) > 0) {
		char* value = str_fromInt(current / radix, radix);
		lmk_str_push(str, value);
	}

	else {
		// Push this single character to the top of the pack
		lmk_str_push_char(str, map[current % radix]);
	}

	return str;
}

boolean str_equals(LmkString* one, char* two) {
	if(is_undefined(one) || is_undefined(two)) {
		return false;
	}

	size_t len = 0;

	// Just count this thing.
	while(two[len++]);

	if(len != one->length) {
		return false;
	}


	for(int i = 0; i < len; i++) {
		if(one->raw[i] != two[i]) {
			return false;
		}
	}

	return true;
}

boolean str_equals_any(char* one, char** others, size_t size) {
	for(int i = 0; i < size; ++i) {
		if(str_equals(one, others[i])) {
			return true;
		}
	}
	
	return false;
} 

void _lmk_str_copy(char* src, char* dest, size_t size) {
	memcpy(dest, src, size);
}

inline void lmk_str_push_utf8_2(LmkString* this, uint32_t item) {
	// Get the lower 6 bits of item.
	uint8_t lead = (uint8_t)((item >> 6) | 0xc0);
	uint8_t trail = (uint8_t)((item & 0x3f) | 0x80);

	lmk_str_push_char(this, lead);
	lmk_str_push_char(this, trail);
}

inline void lmk_str_push_utf8_3(LmkString* this, uint32_t item) {
	uint8_t lead 	= (item >> 12) | 0xe0;
	uint8_t trail1 	= ((item >> 6) & 0x3f) | 0x80;
	uint8_t trail2 	= (item & 0x3f) | 0x80;

	lmk_str_push_char(this, lead);
	lmk_str_push_char(this, trail1);
	lmk_str_push_char(this, trail2);
}

inline void lmk_str_push_utf8_4(LmkString* this, uint32_t item) {
	uint8_t lead 	= (item  >> 18) | 0xf0;
	uint8_t trail1 	= ((item >> 12) & 0x3f) | 0x80;
	uint8_t trail2 	= ((item >> 6) & 0x3f) | 0x80;
	uint8_t trail3 	= (item & 0x3f) | 0x80;

	lmk_str_push_char(this, lead);
	lmk_str_push_char(this, trail1);
	lmk_str_push_char(this, trail2);
	lmk_str_push_char(this, trail3);
}

void lmk_str_push_utf8(LmkString* this, uint32_t item) {
	// If this is a 4 byte case.
	if(item > 65535 && item < 1114112) {
		lmk_str_push_utf8_4(this, item);
	}

	else if(item > 2047 && item < 65536) {
		lmk_str_push_utf8_3(this, item);
	}

	else if(item > 127) {
		lmk_str_push_utf8_2(this, item);
	}

	// Just push this as a normal character
	else {
		lmk_str_push_char(this, (char)item);
	}
}

void lmk_str_push_char(LmkString* this, char item) {
	if(this->length + 1 >= this->size) {
#ifdef LMK_DEBUG_ENVIRONMENT
		printf("[Lmk::Debug] reallocated the size of a string from %ld bytes to %ld bytes\n", this->size * sizeof(char), (this->size + 32) * sizeof(char));
#endif
		// Create the new array.
		char* new = lmk_alloc_alloc(__arena, (this->size + 32) * sizeof(char));

		// Copy this much...
		memcpy(new, this->raw, sizeof(char) * this->length);
		free(this->raw);

		// Then we remap.
		this->raw = new; // The new raw pointer is the new vector we just initialized.
		this->size += 32; // Increase the number of elements therein by 32
	}

	// Now, if this is far enough
	this->raw[this->length++] = item;
}

LmkString *lmk_str_init(char *str, boolean mutable) {
	LmkString* string = lmk_alloc_alloc(__arena, sizeof(LmkString));
	string->cursor = 0;
	string->length = 0;

	// Now... for the dynamic content...
	if(is_undefined(str)) {
		string->raw = lmk_alloc_alloc(__arena, 16 * sizeof(char));
		string->size = 16;
		return string;
	}

	// Get the length first
	const size_t len = strlen(str);
	size_t created = len;

	if(mutable) {
		created += 16; // Add 16 more empty spaces just for extra padding not to lose guard.
	}

	// Assign the right size first!
	string->size = created;
	string->length = len;
	string->raw = lmk_alloc_alloc(__arena, created * sizeof(char)); // Allocate as much space as we would create

	// Now... copy the contents into here one by one.
	_lmk_str_copy(str, string->raw, len);
	return string;
}

LmkString* lmk_str_init_sized(char* str, boolean mutable, size_t size) {
	LmkString* string = lmk_alloc_alloc(__arena, sizeof(LmkString));
	string->cursor = 0;
	string->length = 0;

	// Now... for the dynamic content...
	if(is_undefined(str)) {
		string->raw = lmk_alloc_alloc(__arena, size * sizeof(char));
		string->size = size;
		return string;
	}

	size_t created = size;

	if(mutable) {
		created += 16; // Add 16 more empty spaces just for extra padding not to lose guard.
	}

	// Assign the right size first!
	string->size = created;
	string->length = size;
	string->raw = lmk_alloc_alloc(__arena, created * sizeof(char)); // Allocate as much space as we would create

	// Now... copy the contents into here one by one.
	_lmk_str_copy(str, string->raw, size);
	return string;
}

void lmk_str_push(LmkString* this, char* str) {
	if(is_undefined(str)) {
		return;
	}

	// Get the size of this string...
	size_t len = strlen(str);

	// If this vector is filled up...
	for(size_t i = 0; i < len; ++i) {
		lmk_str_push_char(this, str[i]);
	}
}

void lmk_str_pushString(LmkString* this, LmkString* str) {
	if(is_undefined(str)) {
		return;
	}

	// If this vector is filled up...
	for(size_t i = 0; i < str->length; ++i) {
		lmk_str_push_char(this, str->raw[i]);
	}

}