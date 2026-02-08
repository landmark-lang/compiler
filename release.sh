#!/usr/bin/sh
# First, build the app.
go build -ldflags="-X lmc/config.BuildTime=$(date -u +%Y-%m-%dT%H:%M:%SZ) -X lmc/config.BuildVersion=$(git rev-parse --short HEAD) -X lmc/config.PanicOnError=false" -o lmc .

# Second, move this app to the necessary place.
mv lmc ../bin/lmc