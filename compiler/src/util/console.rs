use std::fmt::Debug;
use colored::Colorize;

pub fn lmk_print_warning<T: Debug>(file: &str, err: & str, fault: T, line: usize, column: usize) {
	println!("{}", format!("⚠️  From: '{}'\nWarning: {} {:?} on line #{} and column #{}", file, err, fault, line, column).as_str().bright_yellow());
}

pub fn lmk_print_error(file: &str, err: & str, line: usize, column: usize) {
	println!("{}", format!("❌  From: {}\nError: {} on line #{} and column #{}\n", file, err, line, column).as_str().bright_red());
	std::process::exit(1);
}

pub fn lmk_print_internal_error(traceback: &str, source: &str) -> String {
	format!("[internal error. Trace back to {} in {}]", traceback, source)
}