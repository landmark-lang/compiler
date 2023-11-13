#include <lmc/emit.h>

LmkEmissionPair lmk_emit_base(LmkASTOptimizer* this, LmkAstContext* base) {
	return (LmkEmissionPair) {
		.filename = null,
		.header = null,
		.content = null
	};
}

