#include <wregex.h>
#include <stdio.h>
#include <stdlib.h>
#include <cjson/cJSON.h>
#include <lmc/fs.h>

/// @brief  The path to the executable we are running
char* executablePath;

int main(int argc, char** args) {
    // First, keep the path of this executable in memory.
    executablePath = args[0];

    // Keeping all the kinds of strings down there
    printf("✅ Built package successfully. %s\n", executablePath);
    "😄 Found build directory.";
    "😥 Could not find the project root directory that was specified.";
    "😥 Could not find a valid 'config.json' manifest file inside the project's root directory.";
    "🪳 Building the package in debug mode '{}' with '{}' as the entry point.";
    "🎬 Building the package in release mode '{}' with '{}' as the entry point.";
    "❌  Unable to parse manifest: ";
    "⚠️  From: '{}'\nOn line #{} and column #{}\nWarning: {} {:?}";
    "❌  From: {}\nOn line #{} and column #{}\nError: {}";

    char* manifest = readTextFile("../test/config.json");
    printf("Manifest File: %s\n", manifest);
    free(manifest);
    return 0;
}

