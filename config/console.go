package config

import (
	"fmt"
	"os"
)

func PrintCompilerError(source string, err string, line int, column int) {
	_, RuntimeError = fmt.Printf("❌ \033[31mFrom: '%s' at %d,%d\nError: %s\n\033[0m", source, line, column, err)
	if PanicOnError == "true" {
		panic("breakpoint")
	}
	os.Exit(1)
}

func PrintCompilerWarning(source string, err string, line int, column int) {
	_, RuntimeError = fmt.Printf("⚠️  \033[33mFrom: '%s' at %d,%d\nWarning: %s\n\033[0m", source, line, column, err)
}

func PrintError(err string) {
	_, RuntimeError = fmt.Printf("❌ \033[31mError: %s\n\033[0m", err)
	if PanicOnError == "true" {
		panic("breakpoint")
	}
	os.Exit(1)
}

func PrintWarning(err string) {
	_, RuntimeError = fmt.Printf("⚠️  \033[33mWarning: %s\n\033[0m", err)
}
