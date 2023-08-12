#include <lmk/string.h>
#include <endian.h>

char* str_clone(char* other) {
	size_t len = strlen(other);
	char* value = malloc((len + 1) * sizeof(char));
	memcpy(value, other, len);
	value[len] = 0;
	return value;
}

char* str_fromInt(int i, int radix) {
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
		free(value); // Deallocate this right afterwards.
	}

	else {
		// Push this single character to the top of the pack
		lmk_str_push_char(str, map[current % radix]);
	}

	// Clone this and return it.
	char* yeah = str_clone(str->raw);
	lmk_str_dealloc(str);
	return yeah;
}

boolean str_equals(char* one, char* two) {
	if(is_undefined(one) || is_undefined(two)) {
		return false;
	}

	return strcmp(one, two) == 0;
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
		char* new = calloc(this->size + 32, sizeof(char));

		// Copy this much...
		memcpy(new, this->raw, sizeof(char) * this->length);
		free(this->raw); // Clean out the old one.

		// Then we remap.
		this->raw = new; // The new raw pointer is the new vector we just initialized.
		this->size += 32; // Increase the number of elements therein by 32
	}

	// Now, if this is far enough
	this->raw[this->length++] = item;
}

LmkString *lmk_str_init(char *str, boolean mutable) {
	LmkString* string = malloc(sizeof(LmkString));
	string->count = 0;
	string->cursor = 0;
	string->disposableContents = true;
	string->length = 0;

	// Now... for the dynamic content...
	string->mutable = mutable;

	if(is_undefined(str)) {
		string->raw = calloc(16, sizeof(char));
		string->size = 16;
		return string;
	}

	// Get the length first
	const size_t len = strlen(str);
	size_t created = len - 1;

	if(mutable) {
		created += 16; // Add 16 more empty spaces just for extra padding not to lose guard.
	}

	// Assign the right size first!
	string->size = created;
	string->length = len;
	string->raw = calloc(created, sizeof(char)); // Allocate as much space as we would create

	// Now... copy the contents into here one by one.
	_lmk_str_copy(str, string->raw, len);
	return string;
}

LmkString* lmk_str_init_sized(char* str, boolean mutable, size_t size) {
	LmkString* string = malloc(sizeof(LmkString));
	string->count = 0;
	string->cursor = 0;
	string->disposableContents = true;
	string->length = 0;

	// Now... for the dynamic content...
	string->mutable = mutable;

	if(is_undefined(str)) {
		string->raw = calloc(size, sizeof(char));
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
	string->raw = calloc(created, sizeof(char)); // Allocate as much space as we would create

	// Now... copy the contents into here one by one.
	_lmk_str_copy(str, string->raw, size);
	return string;
}

void lmk_str_dealloc(LmkString* this) {
	if(this->disposableContents) { // If the contents of this string are disposable...
		free(this->raw);
		this->raw = undefined; // Set this to undefined so the runtime knows how to handle it.
	}

	// Free this up.
	free(this); // Deallocate the string.
	this = undefined;
}

void lmk_str_push(LmkString* this, char* str) {
	if(!this->mutable || is_undefined(str)) {
		return;
	}

	// Get the size of this string...
	size_t len = strlen(str);

	// If this vector is filled up...
	for(size_t i = 0; i < len; ++i) {
		lmk_str_push_char(this, str[i]);
	}
}

char* lmk_str_substring(LmkString* this, int start, int length) {
	if(length < 1) {
		return undefined;
	}

	// Looking at this fair enough.
	size_t index = start + length;

	// If this is out of bounds...
	if(index > this->length || index < 0) {
		return undefined;
	}

	// Allocate a new region of memory for this.
	char* value = malloc(sizeof(char) * length + 1);
	memcpy(value, &(this->raw[start]), length); // Copy this to where it is concerned.
	value[length] = 0;

	// Return the value
	return value;
}

size_t lmk_str_firstIndexOf(LmkString *this, char *search) {
	if(is_undefined(search)) {
		return -1;
	}

	// Now, we check something.
	size_t len = strlen(search);

	if(len == 1) {
		for(size_t i = 0; i < this->length; ++i) {
			if(this->raw[i] == search[0]) {
				return i;
			}
		}

		return -1;
	}

	// For each character in this string.
	for(size_t i = 0; i < this->length; ++i) {
		// If these two do not start with the same character...
		if(this->raw[i] != search[0]) {
			continue;
		}

		// Eat the substring...
		char* substring = lmk_str_substring(this, i, len);

		// If this is undefined....
		if(is_undefined(substring)) {
			return  -1;
		}

		// Yeah, that is all there is to it.
		if(strcmp(substring, search) == 0) {
			free(substring);
			return i;
		}

		// Deallocate this anyway.
		free(substring);
	}

	return -1;
}

size_t lmk_str_lastIndexOf(LmkString *this, char *search) {
	if(is_undefined(search)) {
		return -1;
	}

	// Now, we check something.
	size_t len = strlen(search);
	size_t end = (this->length - len) & len;



	if(len == 1) {
		for(size_t i = this->length - 1; i >= 0; --i) {
			if(this->raw[i] == search[0]) {
				return i;
			}
		}

		return -1;
	}

	// For each character in this string.
	for(size_t i = this->length - len; i >= end; --i) {
		// If these two do not start with the same character...
		if(this->raw[i] != search[0]) {
			continue;
		}

		// Eat the substring...
		char* substring = lmk_str_substring(this, i, len);

		// If this is undefined....
		if(is_undefined(substring)) {
			return  -1;
		}

		// Yeah, that is all there is to it.
		if(strcmp(substring, search) == 0) {
			free(substring);
			return i;
		}

		// Deallocate this anyway.
		free(substring);
	}

	return -1;
}

boolean lmk_str_startsWith(LmkString* this, char* str) {
	return lmk_str_firstIndexOf(this, str) == 0;
}

boolean lmk_str_endsWith(LmkString* this, char* str) {
	size_t len = strlen(str);
	return lmk_str_lastIndexOf(this, str) == this->length - len;
}

boolean lmk_str_equals(LmkString*this, char* other) {
	if(this->raw == other) {
		return true;
	}

	// Check if these are equals...
	return strcmp(this->raw, other) == 0;
}

inline uint32_t lmk_str_codepointAt(LmkString* this, size_t index) {
	if(index >= this->length) {
		return 0;
	}

	// If this is just bad enough...
	uint32_t value = this->raw[index];


	// Return this directly then
	return value;
}

uint32_t lmk_str_next(LmkString* this) {
	// If this is out of bounds...
	if(this->cursor >= this->length) {
		return 0;
	}

	return this->raw[this->cursor++];
}

uint32_t lmk_str_previous(LmkString* this) {
	if(this->cursor <= 0) {
		return 0;
	}

	return this->raw[--(this->cursor)];
}

void lmk_str_clear(LmkString* this) {
	if(is_not_undefined(this->raw)) {
		free(this->raw);
		this->length = 0;
	}
}

void lmk_str_replace(LmkString* this, char* needle, char* replacement) {
	// First, make variables we would use
	char* temp = str_clone(this->raw);
	size_t length = this->length;
	size_t skip = strlen(needle);
	boolean strip = strlen(replacement) == 0;

	// Second, take care of the old things
	free(this->raw);
	this->raw = calloc(16, sizeof(char));
	this->length = 0;
	this->mutable = true;
	this->size = 16;
	this->count = 0;

	// Now, start the replacement
	for(int i = 0; i < length; ++i) {
		char c = temp[i];

		// If this is the character we wish to replace
		if(c == needle[0]) {
			if(strip) { // If this is a strip request.
				i += skip - 1; // Just jump forward.
			}

			// If this is an average replacement
			else {
				if(skip == 1) {
					lmk_str_push(this, replacement);
					i += skip - 1;
					continue;
				}

				// Since this is not quite for a single character...
				LmkString* temp2 = lmk_str_init(temp, true);
				char* found = lmk_str_substring(temp2, i, skip);
				lmk_str_dealloc(temp2);

				// If this is undefined.
				if(is_undefined(found)) {
					// Just append this because I assume this is happening since we are close to the end
					lmk_str_push_char(this, c);
					continue;
				}

				// If the substring we found is in fact identical to the thing we are looking for...
				if(str_equals(needle, found)) {
					lmk_str_push(this, replacement);
					i += skip - 1;
				}

				else {
					i += skip - 1;
					lmk_str_push_char(this, c);
				}

				free(found);
			}
		}

		else {
			lmk_str_push_char(this, c);
		}
	}

	// Finally, do cleanup.
	free(temp);
}