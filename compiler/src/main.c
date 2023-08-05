#include <wregex.h>
#include <stdio.h>
#include <stdlib.h>
#include <cjson/cJSON.h>
#include <lmc/fs.h>

/// @brief  The path to the executable we are running
char* executablePath;

int main(int argc, char** args) {
    executablePath = args[0];
    printf("✅ Built package successfully. %s\n", executablePath);
    printf("Manifest File: %s\n", readTextFile("../test/config.json"));
    return 0;
}

