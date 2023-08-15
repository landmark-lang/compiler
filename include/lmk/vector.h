#ifndef LandmarkInternal__Vector
#define LandmarkInternal__Vector 1

#include <lmk/types.h>

#define  Vec(t)			LmkVector

/**
 * @since 0.0.1
 *
 * @brief A single vector in the Landmark SDK environment. It is what is used internally to manage the creation,
 * state, and deletion of dynamic linear data structures like sets, lists, vectors, and Landmark arrays in runtime
 * or the virtual machine.
 */
typedef struct _LMK_VECTOR {
	/// @brief The type associated with each element in this vector.
	LmkType type;

	/// @brief elements inside this vector
	void** raw;

	/// @brief How many elements are currently inside of this vector.
	size_t length;

	/// @brief The maximum size of elements this vector can temporarily keep.
	size_t size;

	/// @brief The position we are reading from using the iterator style syntax.
	size_t cursor;

	/// @brief The size of each element inside of vector.
	size_t single;

	/// @brief Can this vector be modified?
	boolean mutable;

	/// @brief  Are the items in this vector disposable? Note that this would just lump all of them together 
	/// and treat them as a whole.
	boolean disposableItems;
}	LmkVector;

/**
 * @since 0.0.1
 * @brief This function is used to create an empty instance of a Landmark vector. This is essentially used
 * primarily when creating lists or vectors in the compiler and arrays in the runtime or interpreter.
 * @param type The type of each element in this this.
 * @return A pointer to a new vector of the specified type.
 * @note The vector this method creates usually has exactly 4 elements. If you want to create a
 * vector with a different size, try using the lmk_vec_init_sized function instead
*/
LmkVector* lmk_vec_init(LmkType type);

/**
 * @since 0.0.1
 * @brief This is used to destroy an instance of a vector.
 *
 * @param this The vector to deallocate.
 * @note This function would destroy all items inside of itself so if you wish to keep some items inside the vector
 * safe from this, you are required to extract those and then pad that section with null.
 */
void lmk_vec_dealloc(LmkVector* this);

/**
 * @since 0.0.1
 * @brief This is used to find the index of an item using its pointer.
 *
 * @param this The vector we wish to look for this item inside of.
 * @param item The item we are looking for inside of the vector.
 *
 * @return The index of the item if it was found and -1 otherwise.
 * @note This function uses raw pointers to compare so you any calls to stack references or copies WOULD typically
 * fail.
 */
size_t lmk_vec_indexOf(LmkVector* this, void* item);

/**
 * @since 0.0.1
 * @brief This retrieves an item at the specified index and returns its pointer.
 *
 * @param this The vector we wish to retrieve the item from.
 * @param index The index of the item we wish to retrieve.
 *
 * @return The item stored at the index or NULL if the index is undefined or the index is our of bounds.
 */
void* lmk_vec_itemAt(LmkVector* this, size_t index);

/**
 * @since 0.0.1
 * @brief This function is used to create an empty instance of a Landmark vector with a specified size.
 * This is essentially used primarily when creating lists or vectors in the compiler and arrays in the runtime
 * or interpreter where a size must be specified. For instance, when reserving space in memory for empty array
 * literals and other stuff you might think of like that.
 * @param type The type of each element in this vector.
 * @return A pointer to a new vector of the specified type.
 * @note The vector this method creates usually has exactly 4 elements. If you want to create a
 * vector with a different size, try using the lmk_vec_init_sized function instead
*/
LmkVector* lmk_vec_init_sized(LmkType type, size_t size);

/**
 * @since 0.0.1
 * @note If this vector is not large enough to accommodate this element, this function would resize the vector
 * just to make the extra space required for this.
 * @brief This is used to push an item into a vector. It would place the item on top of the vector and then increase
 * the length in turn.
 *
 * @param this The vector to push the item onto
 * @param item The item to place in the vector.
 */
void lmk_vec_push(LmkVector* this, void* item);

/**
 * @since 0.0.1
 * @brief This returns the item located at the cursor and then pushes a reference to it. This would move the
 * cursor forward by 1 step.
 *
 * @param this The vector to iterate inside of.
 * @return undefined if this is at the end of itself and the item inside the vector otherwise.
 */
void* lmk_vec_next(LmkVector* this);

/**
 * @since 0.0.1
 * @brief This returns the item located at the cursor and then pushes a reference to it. This would move the
 * cursor backward by 1 step
 *
 * @param this The vector to iterate inside of.
 * @return undefined if this is at the beginning of itself and the item inside the vector otherwise.
 */
void* lmk_vec_previous(LmkVector* this);
#endif