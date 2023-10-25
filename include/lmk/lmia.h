#pragma once

#ifndef Landmark_Runtime_LMIA
#define Landmark_Runtime_LMIA

#include <lmk/types.h>

typedef enum {
	/**
	 * @brief For references that are inside some LMIA register.
	 */
	LmkRef_Register = ((uint32_t)(1 << 30)),

	/**
	 * @brief For references that exist at the global scale.
	 */
	LmkRef_Global = ((uint32_t)(1 << 31))
}	LmkValueLocation;

#endif // !Landmark_Runtime_LMIA