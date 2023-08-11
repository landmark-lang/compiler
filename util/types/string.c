#include <lmk/string.h>
#include <endian.h>

/**
 * Mask a UTF-8 lead byte, leave only the lower bits that form part of the code point value.
 *
 * This is internal since it is not meant to be called directly by external clients;
 * however it is called by public macros in this file and thus must remain stable.
 * @internal
 */
#define U8_MASK_LEAD_BYTE(leadByte, countTrailBytes) ((leadByte)&=(1<<(6-(countTrailBytes)))-1)

/**
 * Internal bit vector for 3-byte UTF-8 validity check, for use in U8_IS_VALID_LEAD3_AND_T1.
 * Each bit indicates whether one lead byte + first trail byte pair starts a valid sequence.
 * Lead byte E0..EF bits 3..0 are used as byte index,
 * first trail byte bits 7..5 are used as bit index into that byte.
 * @see U8_IS_VALID_LEAD3_AND_T1
 * @internal
 */
#define U8_LEAD3_T1_BITS "\x20\x30\x30\x30\x30\x30\x30\x30\x30\x30\x30\x30\x30\x10\x30\x30"

/**
 * Internal 3-byte UTF-8 validity check.
 * Non-zero if lead byte E0..EF and first trail byte 00..FF start a valid sequence.
 * @internal
 */
#define U8_IS_VALID_LEAD3_AND_T1(lead, t1) (U8_LEAD3_T1_BITS[(lead)&0xf]&(1<<((uint8_t)(t1)>>5)))

/**
 * Internal bit vector for 4-byte UTF-8 validity check, for use in U8_IS_VALID_LEAD4_AND_T1.
 * Each bit indicates whether one lead byte + first trail byte pair starts a valid sequence.
 * First trail byte bits 7..4 are used as byte index,
 * lead byte F0..F4 bits 2..0 are used as bit index into that byte.
 * @see U8_IS_VALID_LEAD4_AND_T1
 * @internal
 */
#define U8_LEAD4_T1_BITS "\x00\x00\x00\x00\x00\x00\x00\x00\x1E\x0F\x0F\x0F\x00\x00\x00\x00"

/**
 * Internal 4-byte UTF-8 validity check.
 * Non-zero if lead byte F0..F4 and first trail byte 00..FF start a valid sequence.
 * @internal
 */
#define U8_IS_VALID_LEAD4_AND_T1(lead, t1) (U8_LEAD4_T1_BITS[(uint8_t)(t1)>>4]&(1<<((lead)&7)))

char* str_clone(char* other) {
	size_t len = strlen(other);
	char* value = malloc((len + 1) * sizeof(char));
	memcpy(value, other, len);
	value[len] = 0;
	return value;
}

boolean str_equals(char* one, char* two) {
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

void lmk_str_push_utf8(LmkString* this, uint32_t item) {
/*

The leader byte for a single-byte sequence is always in the range (0-127). 
The leader byte for a two-byte sequence is in the range (194-223). 
The leader byte for a three-byte sequence is in the range (224-239).
And the leader byte for a four-byte sequence is in the range (240-247).


You can calculate the code point value of a character by looking at the leader byte and the trailing bytes.
For a single-byte sequence, the code point value is equal to the value of the leader byte.

For a two-byte sequence, the code point value is equal to ((leader byte - 194) * 64) + (trailing byte - 128).

For a three-byte sequence, the code point value is equal to
((leader byte - 224) * 4096) + ((trailing byte1 - 128) * 64) + (trailing byte2 - 128).

For a four-byte sequence, the code point value is equal to 
((leader byte - 240) * 262144) + ((trailing byte1 - 128) * 4096) + ((trailing byte2 - 128) * 64) + (trailing byte3 - 128).
*/	

}

void lmk_str_push_char(LmkString* this, char item) {
	if(this->length + 1 >= this->size) {
#ifdef LMK_DEBUG_ENVIRONMENT
		printf("[Lmk::Debug] reallocated the size of a string from %ld bytes to %ld bytes\n", this->size * sizeof(char), (this->size + 32) * sizeof(char));
#endif
		// Create the new array.
		char* new = calloc(this->size + 32, sizeof(char));

		// Copy this much...
		memcpy(new, this->raw, sizeof(char) * this->size);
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

void lmk_str_replace(LmkString* this, char* needle, char* replacement) {
	
}