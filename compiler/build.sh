#!/bin/sh
# First, build this lad
cargo build --release

# Now, if the directory does not exist...
mkdir ../bin # Just make it.

# First, copy the landmark compiler to the bin folder so everything is bundled up
# Nicely.
cp ./target/release/landmark_compiler ../bin/lmc
