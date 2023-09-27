#include <lmc/emit.h>
#include <lmk/lmia.h>
#include <lmk/alloc_tracker.h>

LmkEmitter* lmk_emitter_init() {
	LmkEmitter* emitter = lmk_alloc_alloc(__arena, sizeof(LmkEmitter));
	emitter->correction = 0;
	emitter->corrections = null;
	emitter->current = null;
	emitter->emitted = lmk_table_init(1024 * 1024, TypePointer);
	return emitter;
}