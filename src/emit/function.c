#include <lmc/emit.h>

LmkEmissionPair lmk_emit_function(LmkASTOptimizer* this, LmkAstContext* function) {
	return (LmkEmissionPair) {
		.filename = null,
		.header = null,
		.content = null
	};
}
