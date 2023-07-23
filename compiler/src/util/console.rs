use std::fmt::Debug;
use colored::Colorize;

pub fn lmk_print_warning<T: Debug>(err: & str, fault: T, line: usize, column: usize) {
	println!("{}", format!("⚠️  Warning: {} '{:?}' on line #{} and column #{}", err, fault, line, column).as_str().bright_yellow());
}