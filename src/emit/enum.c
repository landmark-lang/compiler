#include <lmc/emit.h>

LmkEmissionPair lmk_emit_enum(LmkASTOptimizer* this, LmkAstContext* ast) {
	return (LmkEmissionPair) {
		.filename = null,
		.header = null,
		.content = null
	};
}
