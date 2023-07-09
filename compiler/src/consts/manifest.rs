//! # The Manifest Handler
//! This module contains all functions and code necessary for reading the values of from a
//! project's manifest 'config.json' file and parsing them into memory. 
//! 
//! 

use std::{fs::File, io::{BufReader, BufRead}};

/**
  Abstract structure representing the hierarchy and layout of a Landmark Manifest file.
  Taking, all possible values into account.
 */
pub struct LmkManifest {

}

pub fn read_manifest(manifest: File) -> String {
	let reader = BufReader::new(manifest);
	let mut ret = String::new();

	for line in reader.lines() {
		ret.push_str(line.unwrap().as_str());
	}

	return ret;
}