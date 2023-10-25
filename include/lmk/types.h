#ifndef LandmarkInternal__Types
#define LandmarkInternal__Types 1

#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <ctype.h>

/**
 * @brief A Landmark-style forever loop.
 */
#define forever		while(true)

/**
 * @brief The Landmark null literal
 */
#define null 		NULL

/**
 * @brief The Landmark undefined literal.
 */
#define undefined	((void*)1)

/**
 * @brief The positive boolean literal.
 */
#define true		(1)

/**
 * @brief The negative boolean literal.
 */
#define false		(0)

/**
 * @brief The boolean literal for when something just goes very wrong.
 */
#define failed	(-1)

/**
 * @brief Check if a given pointer can cause undefined behaviour.
 */
#define is_undefined(x)			(x == undefined || x == null)

/**
 * @brief Checks if a given pointer cannot cause undefined behaviour.
 */
#define is_not_undefined(x)		(x != undefined && x != null)

/**
 * @brief A boolean object in Landmark.
 */
typedef uint8_t		boolean;

/**
 * @brief A single byte of information.
 */
typedef int8_t 		byte;

/**
 * @brief A 128 bit integer in Landmark.
 */
typedef __int128_t  LmkLong;

typedef enum __LandmarkType {
	/// @brief This is essentially a NULL literal.
	TypeNull 		= 0,

	/// @brief This is a Landmark String.
	TypeString 		= 1,

	/// @brief This is an 8-bit number
	TypeByte 		= 2,

	/// @brief This is a 64-bit number.
	TypeInt 		= 3,

	/// @brief  This is a 128-bit number.
	TypeLong 		= 4,

	/// @brief This is a 64-bit floating point number.
	TypeFloat 		= 5,

	/// @brief This is a... 128-bit... floating point number.
	TypeVeryPrecise = 6,

	/// @brief This is an object that is the instance of a class that is not a native type.
	TypeObject 		= 7,

	/// @brief This is a function.
	TypeFunction	= 8,

	/// @brief This is a key-value pair.
	TypeKeyPair		= 9,

	/// @brief This is a pointer.
	TypePointer		= 10,

	/// @brief This is an object lifecycle.
	TypeObjectLifecycle = 11,

	/// @brief This is a class.
	TypeObjectClass = 12,

	/// @brief This is an object with no schema.
	TypeAny = 13,

	/// @brief This is an object that represents a list.
	TypeList = 14,

	/// @brief This is an object that represents a key value pair.
	TypeMap = 15,

	/// @brief This is an object that represents a stream
	TypeStream = 16,

	/// @brief This is an object that represents a runnable.
	TypeRunnable = 17,

	/// @brief This is an object that represents a nullable type.
	TypeNullable = 18,
}	LmkType;

#endif