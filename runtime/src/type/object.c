#include <lmk/const.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

static int objects = 0;

std_lmk_Object* lmk_obj_init(LmkValueType valueType, int type, LmkFlag flags) {
	std_lmk_Object* obj = calloc(1, sizeof(std_lmk_Object));
	obj->flags = flags;
	obj->valueType = valueType;
	obj->id = ++objects;
	obj->type = type;

	// This is fair enough.
	if(type >= typeTable->length) {
		printf("Found a type code greater than the length of our type table. Maximum expected is '%d' but found '%d'", typeTable->length - 1, type);
		exit(1);
	}

	obj->typename = typeTable->types[type];
	obj->value.asAny = undefined;

	// Return the object because we are done.
	return obj;
}

// This is fair game.
boolean lmk_obj_equals(std_lmk_Object* first, std_lmk_Object* other) {	
	if(is_undefined(first)) {
		return false;
	}

	if(is_undefined(other)) {
		return false;
	}

	// Start from here.
	if(first->type != other->type) {
		return false;
	}

	// If this checks out.
	if(first == other) {
		return true;
	}

	// This is a nice way of knowing.
	switch(first->valueType) {
		case RuntimeValue_Any: {
			return first->value.asAny == other->value.asAny;
		}
		
		default: {
			return false;
		}
	}

	// Then you are good.
	return true;
}