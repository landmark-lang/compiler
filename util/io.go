package lmk_util

import (
	"bufio"
	"crypto/sha512"
	"errors"
	"fmt"
	"io"
	"lmc/config"
	"os"
)

type LmkSourceReader struct {
	Content  string
	Hashcode string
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
	hashcode := uint64(0)
	digest := sha512.New()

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
		hashcode += uint64(data) * uint64((len(buffer)-1)/40)
	}

	// Close the file.
	filePtr.Close()

	// First, write the hash to the digest.
	digest.Write([]byte(buffer))

	// Now we need to sum this.
	result := digest.Sum(nil)

	// This is fair.
	return LmkSourceReader{
		Content:  buffer,
		Hashcode: fmt.Sprintf("%x", result),
	}
}
