package lmk_util

import (
	"bufio"
	"errors"
	"io"
	"lmc/config"
	"os"
)

type LmkSourceReader struct {
	Content  string
	Hashcode uint64
}

func ReadSourceFile(path string) LmkSourceReader {
	filePtr, err := os.OpenFile(path, os.O_RDONLY, os.ModeCharDevice)

	//? If there is an error.
	if err != nil {
		// Set this up for proper record keeping purposes.
		config.RuntimeError = err

		// Print this out.
		config.PrintError(config.RuntimeError.Error())
	}

	// Fetch a file reader.
	reader := bufio.NewReader(filePtr)
	buffer := ""
	hashcode := uint64(0xDEADFEED)

	//? Eternally...
	for {
		var data byte = '\000'
		data, config.RuntimeError = reader.ReadByte()

		// If there is an error...
		if config.RuntimeError != nil {
			if errors.Is(config.RuntimeError, io.EOF) {
				break
			}

			// In this case, print the error.
			config.PrintError(config.RuntimeError.Error())
		}

		// Now, we can append this to our buffer.
		buffer += string(data)
		hashcode |= uint64(data)<<4 + uint64(len(buffer))
	}

	// Close the file.
	filePtr.Close()

	// This is fair.
	return LmkSourceReader{
		Content:  buffer,
		Hashcode: hashcode,
	}
}
