#ifndef LandmarkSDK_Util_Strings
#define LandmarkSDK_Util_Strings 1

#include <lmk/types.h>
#define str_clone(x) 		lmk_str_init(x, false)

typedef struct __LandmarkString {
	/// @brief  The raw contents of this string.
	char* raw;

	/// @brief The number of bytes currently in this string.
	int64_t length;

	/// @brief The maximum size of elements this string can temporarily keep.
	size_t size;

	/// @brief The position we are reading from using the iterator style syntax.
	size_t cursor;
}	LmkString;

/**
 * @since 0.0.1
 * @brief This function is used to create a new UTF-8 encoded string using the literal that was passed. This is
 * useful for converting a C-style null terminated string to something... useful and usable.
 *
 * @param str The string to use to initialize this content of this Landmark String.
 * @param mutable Is this string mutable or not?
 *
 * @return A new Landmark String that is supposed to feel more like the string that modern languages give you
 * to use.
 */
LmkString* lmk_str_init(char* str, boolean mutable);

/**
 * @since 0.0.1
 * @brief This is used to find the first position of a given character sequence in a string. It is used in cases
 * where you typically would expect multiple occurrences of some string in a bigger string but you are most
 * concerned with the first one.
 *
 * @param this The string we wish to look for the search item inside of.
 * @param search The string we are looking for.
 *
 * @return The first index of the searched string if it was found and -1 otherwise.
 */
size_t lmk_str_firstIndexOf(LmkString* this, LmkString* search);

/**
 * @since 0.0.1
 * @brief This is used to find the position of a given character sequence in a string starting from the tail end of the
 * string. It is used in cases where you typically would expect multiple occurrences of some string in a bigger string
 * but you are most concerned with the first one.
 *
 * @param this The string we wish to look for the search item inside of.
 * @param search The string we are looking for.
 *
 * @return The last index of the searched string if it was found and -1 otherwise.
 */
size_t lmk_str_lastIndexOf(LmkString* this, LmkString* search);

/**
 * @since 0.0.1
 * @brief This looks up the byte at the codepoint and then returns the best formed UTF-8 codepoint that was
 * possibly obtained.
 *
 * @param this The Landmark String we wish to retrieve the item from.
 * @param index The index of the item we wish to retrieve.
 *
 * @return The item stored at the index or NULL if the index is undefined or the index is our of bounds.
 */
uint32_t lmk_str_codepointAt(LmkString* this, size_t index);

/**
 * @since 0.0.1
 * @brief This function is used to create a new UTF-8 encoded string using the literal that was passed. This is
 * useful for converting a C-style null terminated string to something... useful and usable. This function would
 * create a string with the exact size you specified.
 *
 * @param str The string to use to initialize this content of this Landmark String.
 * @param mutable Is this string mutable?
 * @param size The size of this string to create.
 *
 * @return A new Landmark String that is supposed to feel more like the string that modern languages give you
 * to use of the specified size.
*/
LmkString* lmk_str_init_sized(char* str, boolean mutable, size_t size);

/**
 * @since 0.0.1
 *
 * @brief This is used to push a string into another one. It would place the item on top of the Landmark String and then
 * increase the length in turn. 
 *
 * @param this The Landmark String to push str onto
 * @param str The item to place in the Landmark String.
 */
void lmk_str_push(LmkString* this, char* str);


/**
 * @since 0.0.1
 * @brief This pushes one Landmark string onto another.
 */
void lmk_str_pushString(LmkString* this, LmkString* other);

/**
 * @since 0.0.1
 * @brief This returns the item located at the cursor and then pushes a reference to it. This would move the
 * cursor forward by 1 step.
 *
 * @param this The Landmark String to iterate inside of.
 * @return undefined if this is at the end of itself and the item inside the Landmark String otherwise.
 */
uint32_t lmk_str_next(LmkString* this);

/**
 * @since 0.0.1
 * @brief This returns the item located at the cursor and then pushes a reference to it. This would move the
 * cursor backward by 1 step
 *
 * @param this The Landmark String to iterate inside of.
 * @return undefined if this is at the beginning of itself and the item inside the Landmark String otherwise.
 */
uint32_t lmk_str_previous(LmkString* this);

/**
 * @since 0.0.1
 * @brief Tests to see if a string starts with a given sequence of characters.
 *
 * @param this The string to check
 * @param str The sequence of characters to test for.
 *
 * @return true if the string starts with the sequence of characters and false otherwise.
 */
boolean lmk_str_startsWith(LmkString* this, LmkString* str);

/**
 * @since 0.0.1
 * @brief Tests to see if a string ends with a given sequence of characters.
 *
 * @param this The string to check
 * @param str The sequence of characters to test for.
 *
 * @return true if the string ends with the sequence of characters and false otherwise.
 */
boolean lmk_str_endsWith(LmkString* this, LmkString* str);

/**
 * @since 0.0.1
 * @brief This function is used to check if a string is equal to another.
 * 
 * @param this The Landmark String to compare this against.
 * @param other The string value to compare this against.
 * @return true if the strings are equal and false otherwise.
 */
boolean lmk_str_equals(LmkString*this, LmkString* other);

/**
 * @since 0.0.1
 * @brief Retrieves the sequence of characters of size length starting from start.
 * 
 * @param this The string to search
 * @param start The index to start at
 * @param length The number of characters we are looking to copy.
 * @return null if the length exceeds the bounds of this string and a substring otherwise.
 */
LmkString* lmk_str_substring(LmkString* this, int start, int length);

/**
 * @since 0.0.1
 * @brief This is used to push a character to the top of a string literal's value. It is kind of micro appending
 * the string literal with new values.
 *
 * @param this The string literal we want to push to
 * @param c The character to push there
 */
void lmk_str_push_char(LmkString* this, char c);

/**
 * @since 0.0.1
 * @brief This is used to push a UTF-8 character to the top of a string literal.
 * 
 * @param this This string to append the UTF-8 character code to
 * @param item The UTF-8 character code we want to push to the string literal. Usually, this is something that does
 * not have to be properly formed and if it isn't we'd tweak it to be.
 */
void lmk_str_push_utf8(LmkString* this, uint32_t item);

/**
 * @since 0.0.1
 * @brief Checks if the two strings passed to it are equal in value.
 * 
 * @param one The first string
 * @param two The second string.
 * @return True if the two strings are equal and false otherwise.
 */
boolean str_equals(LmkString* one, char* two);

/**
 * @since 0.0.1
 * @brief Checks if the string in question is equal to any of the strings in the 'any' parameter.
 *
 * @param one The string to compare
 * @param any The list of all its possible expected values. Also called the sample.
 * @param size The size of the sample or list of strings that it could be.
 *
 * @return True if the string matches anything in the sample and false otherwise.
 *
 * @note It is worth noting that it would only check up to the index size-1 so you can either use the parameter
 * to overstep or under utilize your sample size. Plainly, make sure the size is the right number so nobody writes
 * broken code.
 */
boolean str_equals_any(LmkString* one, char** any, size_t size);

/**
 * @since 0.0.1
 * @brief This is a function used to replace all occurrences of a given string inside the calling object to something
 * else entirely. This does not work like the more common replace functions that exist in the standard libraries of
 * most languages. This is something different. It would replace the value in the string that called it instead of
 * creating a fresh string that would contain all instances of the pattern replaces.
 *
 * @param this The string that calls this function.
 * @param needle The sequence of characters we are planning to replace
 * @param replacement The replacement for our intended sequence of characters
 */
void lmk_str_replace(LmkString* this, LmkString* needle, LmkString* replacement);

/**
 * @since 0.0.1
 * @brief Eliminates all contents from a string making it empty.
 */
void lmk_str_clear(LmkString* this);

/**
 * @since 0.0.1
 * @brief Convert a given number i from a number to a string in base radix.
 */
LmkString* str_fromInt(int64_t i, int radix);

/**
 * @since 0.0.1
 * @brief Returns the C-style version of a string.
 */
char* lmk_str_toCString(LmkString* this);

/**
 * @since 0.0.1
 * @brief This checks to see if a given string contains some other string.
 */
boolean lmk_str_contains(LmkString* this, LmkString* other);

/**
 * @since 0.0.1
 * @brief This returns a deep copy of a givens string.
 */
LmkString* lmk_str_cloneString(LmkString* this);

/**
 * @since 0.0.1
 * @brief This is used to push a 32-bit number to the top of a string. Well... this does not convert it to a
 * string before pushing but just pushes it as bytes.
 */
void lmk_str_pushInt32(LmkString* this, int32_t value);

/**
 * @since 0.0.1
 * @brief This is used to push a 64-bit number ot the top of a string. 
 */
void lmk_str_pushInt64(LmkString* this, int64_t value);

/**
 * @since 0.0.1
 * @brief This is used to push a 16-bit number to the top of a string. This does not convert the number to a 
 * string before pushing.
 */
void lmk_str_pushInt16(LmkString* this, int16_t value);
#endif // !LandmarkSDK_Util_Args