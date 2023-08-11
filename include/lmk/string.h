#ifndef LandmarkSDK_Util_Strings
#define LandmarkSDK_Util_Strings 1

#include <lmk/types.h>

typedef struct __LandmarkString {
	/// @brief  The raw contents of this string.
	char* raw;

	/// @brief The number of bytes currently in this string.
	size_t length;

	/// @brief The maximum size of elements this string can temporarily keep.
	size_t size;

	/// @brief The number of UTF-8 characters inside this string.
	size_t count;

	/// @brief The position we are reading from using the iterator style syntax.
	size_t cursor;

	/// @brief Can this string be modified?
	boolean mutable;

	/// @brief Can the contents of this string be deallocated?
	boolean disposableContents;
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
 * @brief This is used to destroy an instance of a string. Doing it any different way would result in 
 * memory leaks.
 *
 * @param this The string to deallocate.
 */
void lmk_str_dealloc(LmkString* this);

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
size_t lmk_str_firstIndexOf(LmkString* this, char* search);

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
size_t lmk_str_lastIndexOf(LmkString* this, char* search);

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
boolean lmk_str_startsWith(LmkString* this, char* str);

/**
 * @since 0.0.1
 * @brief Tests to see if a string ends with a given sequence of characters.
 *
 * @param this The string to check
 * @param str The sequence of characters to test for.
 *
 * @return true if the string ends with the sequence of characters and false otherwise.
 */
boolean lmk_str_endsWith(LmkString* this, char* str);

/**
 * @since 0.0.1
 * @brief This function is used to check if a string is equal to another.
 * 
 * @param this The Landmark String to compare this against.
 * @param other The string value to compare this against.
 * @return true if the strings are equal and false otherwise.
 */
boolean lmk_str_equals(LmkString*this, char* other);

/**
 * @since 0.0.1
 * @brief Retrieves the sequence of characters of size length starting from start.
 * 
 * @param this The string to search
 * @param start The index to start at
 * @param length The number of characters we are looking to copy.
 * @return null if the length exceeds the bounds of this string and a substring otherwise.
 */
char* lmk_str_substring(LmkString* this, int start, int length);

/**
 * @since 0.0.1
 * @brief 
 * 
 * @param other 
 * @return char* 
 */
char* str_clone(char* other);

/**
 * @since 0.0.1
 * @brief 
 * 
 * @param this 
 * @param c 
 */
void lmk_str_push_char(LmkString* this, char c);

/**
 * @since 0.0.1
 * @brief 
 * 
 * @param one 
 * @param two 
 * @return boolean 
 */
boolean str_equals(char* one, char* two);

/**
 * @since 0.0.1
 * @brief 
 * 
 * @param one 
 * @param any 
 * @param size 
 * @return boolean 
 */
boolean str_equals_any(char* one, char** any, size_t size);
#endif // !LandmarkSDK_Util_Args