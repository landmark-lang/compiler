#include <lmk/string.h>
#include <lmk/alloc_tracker.h>

LmkString* str_fromInt(int64_t i, int radix) {
	LmkString* str = lmk_str_init(null, true);
	int current = i;

	// Base... 37?
	char map[] = "0123456789abcdefghijklmnopqrstuvwxyz";

	if(current < 0) {
		lmk_str_push_char(str, '-');
		current = -current; // This is fair enough.	
	}

	// This is fair enough.
	if((current / radix) > 0) {
		LmkString* value = str_fromInt(current / radix, radix);
		lmk_str_pushString(str, value);
		lmk_str_push_char(str, map[current % radix]);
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

	if(two[0] == 0) {
		return false;
	}

	size_t len = 0;

	// Just count this thing.
	while(two[++len]);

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

boolean lmk_str_equals(LmkString* one, LmkString* two) {
	if(is_undefined(one) || is_undefined(two)) {
		return false;
	}

	if(one == two) {
		return true;
	}

	if(two->length != one->length) {
		return false;
	}

	for(int i = 0; i < one->length; i++) {
		if(one->raw[i] != two->raw[i]) {
			return false;
		}
	}

	return true;
}

boolean str_equals_any(LmkString* one, char** others, size_t size) {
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

void lmk_str_push_utf8_2(LmkString* this, uint32_t item) {
	// Get the lower 6 bits of item.
	uint8_t lead = (uint8_t)((item >> 6) | 0xc0);
	uint8_t trail = (uint8_t)((item & 0x3f) | 0x80);

	lmk_str_push_char(this, lead);
	lmk_str_push_char(this, trail);
}

void lmk_str_push_utf8_3(LmkString* this, uint32_t item) {
	uint8_t lead 	= (item >> 12) | 0xe0;
	uint8_t trail1 	= ((item >> 6) & 0x3f) | 0x80;
	uint8_t trail2 	= (item & 0x3f) | 0x80;

	lmk_str_push_char(this, lead);
	lmk_str_push_char(this, trail1);
	lmk_str_push_char(this, trail2);
}

void lmk_str_push_utf8_4(LmkString* this, uint32_t item) {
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
		char* new = lmk_alloc_alloc(__arena, (this->size * 2) * sizeof(char));

		// Copy this much...
		memcpy(new, this->raw, sizeof(char) * this->length);

		// Then we remap.
		this->raw = new; // The new raw pointer is the new vector we just initialized.
		this->size *= 2; // Increase the number of elements therein by 32
	}

	// Now, if this is far enough
	*(this->raw + (this->length++ * sizeof(char))) = item;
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

LmkString* lmk_str_cloneString(LmkString* this) {
	if(is_undefined(this)) {
		return null;
	}

	LmkString* value = lmk_alloc_alloc(__arena, sizeof(LmkString));
	value->length = this->length;
	value->cursor = this->cursor;
	value->size = this->size;
	value->raw = lmk_alloc_alloc(__arena, this->size * sizeof(char));

	// Copy the contents of the old string to this new one.
	memcpy(value->raw, this->raw, value->length);

	// Return this to the user.
	return value;	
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

void lmk_str_pushInt32(LmkString* this, int32_t value) {
	lmk_str_push_char(this, (value >> 24) & 0xFF);
	lmk_str_push_char(this, (value >> 16) & 0xFF);
	lmk_str_push_char(this, (value >> 8) & 0xFFFF);
	lmk_str_push_char(this, value & 0xFFFF);
}

void lmk_str_pushInt64(LmkString* this, int64_t value) {
	char bytes[8];

	// Fair enough.
	for(int i = 7; i >= 0; i--) {
		bytes[i] = (value >> (8 * i)) & 0xFF;
	}

	// Now then...
	for(int i = 0; i < 8; i++) {
		lmk_str_push_char(this, bytes[i]);
	}
}

void lmk_str_pushInt16(LmkString* this, int16_t value) {
	lmk_str_push_char(this, (value >> 8) & 0xFF);
 	lmk_str_push_char(this, value & 0xFF);
}

void lmk_str_pushString(LmkString* this, LmkString* str) {
	if(is_undefined(str) || is_undefined(str->raw)) {
		return;
	}

	// If this vector is filled up...
	for(size_t i = 0; i < str->length; ++i) {
		lmk_str_push_char(this, str->raw[i]);
	}
}

char* lmk_str_toCString(LmkString* this) {
	if(is_undefined(this) || is_undefined(this->raw)) {
		char* value = (char*)lmk_alloc_alloc(__arena, 8 * sizeof(char));
		memcpy(value, "<null>", 7);
		return value;
	}

	char* value = (char*)lmk_alloc_alloc(__arena, (this->length + 1) * sizeof(char));
	
	for(int i = 0; i < this->length; ++i) {
		value[i] = this->raw[i];
	}
	return value;
}

LmkString* lmk_str_substring(LmkString* this, int start, int pos) {
	int length = pos;

	// If this is negative... do some adjustments
	if(pos < 1) {
		length = this->length - start;
	}

	// Looking at this fair enough.
	size_t index = start + length;

	// If this is out of bounds...
	if(index > this->length || index < 0) {
		return undefined;
	}

	// This is fair enough.
	char* value = lmk_alloc_alloc(__arena, sizeof(char) * (length + 1));
	memcpy(value, &(this->raw[start]), length); // Copy this to where it is concerned.
	value[length] = 0;

	// Push this all the way up there.
	LmkString* str = lmk_str_init(value, false);

	// Deallocate this since it is no longer meaningful
	lmk_alloc_free(__arena, value);

	// Return the value
	return str;
}

size_t lmk_str_firstIndexOf(LmkString *this, LmkString *search) {
	if(is_undefined(search) || is_undefined(this)) {
		return -1;
	}

	// Now, we check something.
	if(search->length == 1) {
		for(size_t i = 0; i < this->length; ++i) {
			if(this->raw[i] == search->raw[0]) {
				return i;
			}
		}

		return -1;
	}

	// For each character in this string.
	for(size_t i = 0; i < this->length; ++i) {
		// If these two do not start with the same character...
		if(this->raw[i] != search->raw[0]) {
			continue;
		}

		// Eat the substring...
		LmkString* substring = lmk_str_substring(this, i, search->length);

		// If this is undefined....
		if(is_undefined(substring)) {
			return  -1;
		}

		// Yeah, that is all there is to it.
		if(lmk_str_equals(substring, search)) {
			return i;
		}
	}

	return -1;
}

size_t lmk_str_lastIndexOf(LmkString *this, LmkString *search) {
	if(is_undefined(search) || is_undefined(this)) {
		return -1;
	}

	// Now, we check something.
	size_t end = (this->length - search->length) & search->length;


	if(search->length == 1) {
		for(size_t i = this->length - 1; i >= 0; --i) {
			if(this->raw[i] == search->raw[0]) {
				return i;
			}
		}

		return -1;
	}

	// For each character in this string.
	for(size_t i = this->length - search->length; i >= end; --i) {
		// If these two do not start with the same character...
		if(this->raw[i] != search->raw[0]) {
			continue;
		}

		// Eat the substring...
		LmkString* substring = lmk_str_substring(this, i, search->length);

		// If this is undefined....
		if(is_undefined(substring)) {
			return  -1;
		}

		// Yeah, that is all there is to it.
		if(lmk_str_equals(substring, search)) {
			return i;
		}
	}

	return -1;
}

boolean lmk_str_startsWith(LmkString* this, LmkString* str) {
	return lmk_str_firstIndexOf(this, str) == 0;
}

boolean lmk_str_endsWith(LmkString* this, LmkString* str) {
	return lmk_str_lastIndexOf(this, str) == this->length - str->length;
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
		lmk_alloc_free(__arena, this->raw);
		this->length = 0;
	}
}

boolean lmk_str_contains(LmkString* this, LmkString* other) {
	return lmk_str_firstIndexOf(this, other) != -1;
}

void lmk_str_replace(LmkString* this, LmkString* needle, LmkString* replacement) {
	if(is_undefined(this)) {
		return;
	}
	
	// First, make variables we would use
	char* temp = lmk_str_toCString(this);
	size_t length = this->length;
	size_t skip = needle->length;
	boolean strip = replacement->length == 0;

	// Second, take care of the old things
	this->raw = lmk_alloc_alloc(__arena, 16 * sizeof(char));
	this->length = 0;
	this->size = 16;

	// Now, start the replacement
	for(int i = 0; i < length; ++i) {
		char c = temp[i];

		// If this is the character we wish to replace
		if(c == needle->raw[0]) {
			if(strip) { // If this is a strip request.
				i += skip - 1; // Just jump forward.
			}

			// If this is an average replacement
			else {
				if(skip == 1) {
					lmk_str_pushString(this, replacement);
					continue;
				}

				// Since this is not quite for a single character...
				LmkString* temp2 = lmk_str_init(temp, true);
				LmkString* found = lmk_str_substring(temp2, i, skip);

				// If this is undefined.
				if(is_undefined(found)) {
					// Just append this because I assume this is happening since we are close to the end
					lmk_str_push_char(this, c);
					continue;
				}

				// If the substring we found is in fact identical to the thing we are looking for...
				if(lmk_str_equals(needle, found)) {
					lmk_str_pushString(this, replacement);
					i += skip - 1;
				}

				else {
					lmk_str_push_char(this, c);
				}

			}
		}

		else {
			lmk_str_push_char(this, c);
		}
	}
}
