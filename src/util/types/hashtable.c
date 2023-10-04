/**
 * `murmurhash.h' - murmurhash
 *
 * copyright (c) 2014-2022 joseph werle <joseph.werle@gmail.com>
 */
#include <stdio.h>
#include <stdint.h>
#include <lmk/alloc_tracker.h>
#include <lmk/hashtable.h>


static inline
uint32_t lmk_table_getHash(LmkString* key) {
	return murmurhash(key->raw, key->length, LMK_HASH_SECRET);
}

/**
 * @since 0.0.1
 * @brief Initializes a key-value pair using the information given here.
 */
static inline 
LmkKeyPair* lmk_keyPair_init(LmkString* key, LmkMapValue value, byte type) {
	LmkKeyPair* pair = lmk_alloc_alloc(__arena, sizeof(LmkKeyPair));
	pair->hash = lmk_table_getHash(key);
	pair->next = null;
	pair->value = value;
	pair->key = key;
	pair->type = type;
	return pair;
}

uint32_t
murmurhash (const char *key, uint32_t len, uint32_t seed) {
	uint32_t c1 = 0xcc9e2d51;
	uint32_t c2 = 0x1b873593;
	uint32_t r1 = 15;
	uint32_t r2 = 13;
	uint32_t m = 5;
	uint32_t n = 0xe6546b64;
	uint32_t h = 0;
	uint32_t k = 0;
	uint8_t *d = (uint8_t *) key; // 32 bit extract from `key'
	const uint32_t *chunks = null;
	const uint8_t *tail = null; // tail - last 8 bytes
	int i = 0;
	int l = len / 4; // chunk length

	h = seed;

	chunks = (const uint32_t *) (d + l * 4); // body
	tail = (const uint8_t *) (d + l * 4); // last 8 byte chunk of `key'

	// for each 4 byte chunk of `key'
	for (i = -l; i != 0; ++i) {
		// next 4 byte chunk of `key'
		k = chunks[i];

		// encode next 4 byte chunk of `key'
		k *= c1;
		k = (k << r1) | (k >> (32 - r1));
		k *= c2;

		// append to hash
		h ^= k;
		h = (h << r2) | (h >> (32 - r2));
		h = h * m + n;
	}

	k = 0;

	// remainder
	switch (len & 3) { // `len % 4'
		case 3: k ^= (tail[2] << 16);
		case 2: k ^= (tail[1] << 8);

		case 1:
			k ^= tail[0];
			k *= c1;
			k = (k << r1) | (k >> (32 - r1));
			k *= c2;
			h ^= k;
	}

	h ^= len;

	h ^= (h >> 16);
	h *= 0x85ebca6b;
	h ^= (h >> 13);
	h *= 0xc2b2ae35;
	h ^= (h >> 16);

	return h;
}

LmkHashTable* lmk_table_init(uint32_t size, byte type) {
	LmkHashTable* table = lmk_alloc_alloc(__arena, sizeof(LmkHashTable));
	table->entries = lmk_alloc_alloc(__arena, sizeof(void*) * size);
	table->size = size; 
	table->type = type;
	table->length = 0;
	table->mutable = true;
	return table;
}

void lmk_table_deallocate(LmkHashTable* table) {
	// This is interesting.
	for(int i = 0; i < table->size; i++) {
		LmkKeyPair* child = table->entries[i];

		// If this does contain a value....
		while(is_not_undefined(child)) {
			// If this is specifically a pointer...
			if(child->type == TypePointer) {
				lmk_alloc_free(__arena, child); // Deallocate this reference.
			}

			// Advance.
			child = child->next;
		}
	}

	// Free this guy from the table.
	lmk_alloc_free(__arena, table);
}

void lmk_table_print(LmkHashTable* table) {
	printf("\n<!-- Table Start:\n");
	for(int i = 0; i < table->size; i++) {
		// The current child in focus.
		LmkKeyPair* child = table->entries[i];

		// If this child is not undefined.
		if(is_not_undefined(child)) {
			printf("  %i\t", i);

			// Move child to this one.
			while(is_not_undefined(child)) {
				if(child->type == TypeString) {
					printf("\"%s\"(%p) -> ", child->key->raw, is_not_undefined(child->value.as_ref) ? ((LmkString*)child->value.as_ref)->raw : "<?>");
				}

				else if(child->type == TypeInt) {
					printf("\"%s\"(%lu) -> ", child->key->raw, child->value.as_int);
				}

				else if(child->type == TypeFloat) {
					printf("\"%s\"(%Lf) -> ", child->key->raw, child->value.as_double);
				}

				else {
					printf("\"%s\"(%p) -> ", child->key->raw, child->value.as_ref);
				}

				// Move forward.
				child = child->next;
			}

			printf("<undefined>\n");
		}
	}
	printf("\n:Table End -->\n");
}

boolean lmk_table_insert(LmkHashTable* table, LmkString* name, byte type, LmkMapValue value) {
	// Just straight up fail if any of this shit happens.
	if(is_undefined(table) || is_undefined(name) || (table->type == TypePointer && is_undefined(value.as_ref))) {
		return false;
	}

	// Next, let us create the keypair here.
	LmkKeyPair* pair = lmk_keyPair_init(name, value, type);
	uint32_t index = pair->hash % table->size; // The current size of the hash table.

	// If this already exists...
	if(is_not_undefined(lmk_table_lookup(table, name))) {
		return false; // Return false and just quit here.
	}

	// Make the previous head of the linked list what comes after us.
	pair->next = table->entries[index];

	// The index of this pair when we look at it logically is the current length of the symbol table.
	pair->index = table->length++;

	// Make the new key-value pair the head of the linked list in that position.
	table->entries[index] = pair;

	// This is fair enough.
	return true;
}

LmkKeyPair* lmk_table_lookup(LmkHashTable* table, LmkString* name) {
	// Just straight up fail if any of this shit happens.
	if(is_undefined(table) || is_undefined(name)) {
		return null;
	}

	// Find the hash that corresponds to this name.
	uint32_t index = lmk_table_getHash(name) % table->size;
	LmkKeyPair* child = table->entries[index];

	// While not at end... please return child.
	while(is_not_undefined(child) && !lmk_str_equals(child->key, name)) {
		child = child->next;
	}

	// This is fair.
	return child;
}

LmkKeyPair* lmk_table_delete(LmkHashTable* table, LmkString* name) {
	// Just straight up fail if any of this shit happens.
	if(is_undefined(table) || is_undefined(name)) {
		return null;
	}

	// Find the hash that corresponds to this name.
	uint32_t index = lmk_table_getHash(name) % table->size;
	LmkKeyPair* child = table->entries[index], *previous = null;

	// While not at end... please return child.
	while(is_not_undefined(child) && !lmk_str_equals(child->key, name)) {
		previous = child;
		child = child->next;
	}

	// If we are deleting the head of the list...
	if(is_undefined(previous)) {
		table->entries[index] = child->next; // Move the head forward by one element.
	}

	// Oh-kay, we are deleting from the middle of the list.
	else {
		// Remove child from the middle of the previous element and the one after that be joining the element
		// after the previous element to the one after the child element.
		previous->next = child->next;
	}

	// This is fair.
	return child;
}