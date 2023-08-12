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
typedef int8_t		boolean;

typedef enum __LandmarkType {
	/// @brief This is essentially a NULL literal.
	Null 		= 0,

	/// @brief This is a Landmark String.
	String 		= 1,

	/// @brief This is an 8-bit number
	Byte 		= 2,

	/// @brief This is a 64-bit number.
	Int 		= 3,

	/// @brief  This is a 128-bit number.
	Long 		= 4,

	/// @brief This is a 64-bit floating point number.
	Float 		= 5,

	/// @brief This is a... 128-bit... floating point number.
	VeryPrecise = 6,

	/// @brief This is an object that is the instance of a class that is not a native type.
	Object 		= 7,

	/// @brief This is a function.
	Function	= 8,

	/// @brief This is a runnable.
	Runnable	= 9,

	/// @brief This is a method.
	Method		= 10,

	/// @brief This is a pointer.
	Pointer		= 99,
}	LmkType;

#endif