/**
 * `murmurhash.h' - murmurhash
 *
 * copyright (c) 2014-2022 joseph werle <joseph.werle@gmail.com>
 */

#ifndef MURMURHASH_H
#define MURMURHASH_H

#include <stdint.h>
#include <lmk/string.h>

#define MURMURHASH_VERSION 	("0.1.0")

/**
 * @brief A fun little helper macro used to abstract any unnecessary information away about the actually 
 * painful implementation of HashTables here in C.
 */
#define HashTable(K, V)		LmkHashTable
#define LMK_HASH_TABLE_SIZE		(2048)
#define LMK_HASH_SECRET			(2048)

#ifdef __cplusplus
extern "C" {
#endif

typedef union {
	int64_t as_int;
	long double as_double;
	void* as_ref;
}	LmkMapValue;

typedef struct __LmkHTEntry {
	/**
	 * @brief The key of this keypair.
	 */
	LmkString* key;

	/**
	 * @brief What type is the value of this key-value pair?
	 */
	byte type;

	/**
	 * @brief The hash code of this specific pair's key. Just kept here for keeping sake.
	 */
	uint32_t hash;

	/**
	 * @brief The position of this element in the symbol table.
	 */
	uint32_t index;

	/**
	 * @brief The reference to the next entry in this hashtable since we use external chaining.
	 */
	struct __LmkHTEntry* next;

	/**
	 * @brief The value of this keypair.
	 */
	LmkMapValue value;
}	LmkKeyPair;

typedef struct {
	/**
	 * @brief The entries in this HashMap.
	 */
	LmkKeyPair** entries;

	/**
	 * @brief The size of this hashtable.
	 */
	uint32_t size;

	/**
	 * @brief The number of items that have been put into this symbol table.
	 */
	uint64_t length;

	/**
	 * @brief What kind of elements are inside this HashTable?
	 */
	byte type;

	/**
	 * @brief This is fair enough.
	 */
	boolean mutable;
}	LmkHashTable;

/**
 * @since 0.0.1
 * @brief This creates a brand new hash table using the information we give to it.
 */
LmkHashTable* lmk_table_init(uint32_t size, byte type);

/**
 * @since 0.0.1
 * @brief This is used to free up memory associated with a given hash table.
 */
void lmk_table_deallocate(LmkHashTable* table);

/**
 * @since 0.0.1
 * @brief This is used to print out the contents of a hash table. This is only useful for debugging code.
 */
void lmk_table_print(LmkHashTable* table);

/**
 * @since 0.0.1
 * @brief This places a given element inside the hashtable after calculating and using its hash.
 * This returns true if the insert was successful in the first place and false otherwise.
 */
boolean lmk_table_insert(LmkHashTable* table, LmkString* name, byte type, LmkMapValue value);

/**
 * @since 0.0.1
 * @brief This is used to look for the value of a given key in the hash table IF it exists. If not, it returns
 * an undefined literal.
 */
LmkKeyPair* lmk_table_lookup(LmkHashTable* table, LmkString* name);

/**
 * @since 0.0.1
 * @brief This is used to remove a given key-value pair from the hash table using its key as the identifier.
 */
LmkKeyPair* lmk_table_delete(LmkHashTable* table, LmkString* name);

/**
 * Returns a murmur hash of `key' based on `seed'
 * using the MurmurHash3 algorithm
 */
uint32_t murmurhash (const char *, uint32_t, uint32_t);

#ifdef __cplusplus
}
#endif

#endif
