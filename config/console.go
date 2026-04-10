package config

import (
	"fmt"
	"os"
)

func PrintCompilerError(source string, err string, line int, column int) {
	colors := "\033[31m"
	unset := "\033[0m"
	flip := "\033[7m"

	formatted := fmt.Sprintf("%s%s ❌ From '%s' at %d,%d %s\n    Error: %s\n", colors, flip, source, line, column, unset, err)
	_, RuntimeError = fmt.Printf(formatted)
	if PanicOnError == "true" {
		panic("breakpoint")
	}
	os.Exit(1)
}

func PrintCompilerWarning(source string, err string, line int, column int) {
	colors := "\033[33m"
	unset := "\033[0m"
	flip := "\033[7m"

	formatted := fmt.Sprintf("%s%s ⚠️ From '%s' at %d,%d %s\n    Warning: %s\n", colors, flip, source, line, column, unset, err)
	_, RuntimeError = fmt.Printf(formatted)
}

func PrintError(err string, args ...any) {
	colors := "\033[31m"
	unset := "\033[0m"
	flip := "\033[7m"

	formatted := fmt.Sprintf("%s%s ❌ Error: %s %s\n", colors, flip, unset, err)
	_, RuntimeError = fmt.Printf(formatted, args...)
	if PanicOnError == "true" {
		panic("breakpoint")
	}
	os.Exit(1)
}

func PrintWarning(err string, args ...any) {
	colors := "\033[33m"
	unset := "\033[0m"
	flip := "\033[7m"

	formatted := fmt.Sprintf("%s%s ⚠️  Warning: %s %s\n", colors, flip, unset, err)
	_, RuntimeError = fmt.Printf(formatted, args...)
}

func PrintDebug(format string, args ...any) {
	colors := "\033[3m\033[95m"
	unset := "\033[0m"
	flip := "\033[7m"

	if PanicOnError == "true" {
		formatted := fmt.Sprintf("%s%s 🪳 Debug: %s %s\n", colors, flip, unset, format)
		fmt.Printf(formatted, args...)
	}
}
