#include <lmc/emit.h>

LmkEmissionPair lmk_emit_class(LmkASTOptimizer* this, LmkAstContext* class) {
	return (LmkEmissionPair) {
		.filename = null,
		.header = null,
		.content = null
	};
}
