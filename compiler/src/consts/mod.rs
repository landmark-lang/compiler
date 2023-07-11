pub mod verb;
pub mod error;

pub const VERSION_CODE: u64 = 1;
pub const VERSION_NAME: &str = "0.0.1-beta";

pub enum OpCodes {
	OpClassStart	= 1,
	OpClassEnd = 2,
}