#include <lmc/build.h>
#include <lmc/lexer.h>
#include <lmk/fs.h>
#include <lmc/parser.h>
#include <lmc/manifest.h>
#include <lmk/alloc_tracker.h>

void lmk_compilePackage() {
	LmkString* manFile = lmk_str_init_sized(__compiler->workingDirectory->raw, true, __compiler->workingDirectory->length);
	LmkPackageManifest* manifest = lmk_manifest_parse(manFile);
}