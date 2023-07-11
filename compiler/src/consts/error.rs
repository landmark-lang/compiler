use std::{io, fmt, result};



pub enum CompilerErrorKind {
	/**
	 * The error that is called when the Manifest file could not be found.
	 */
	ManifestNotFound = 0,

	/**
	 * We don't know what kind of Error this is.
	*/
	UnknownError = 90909090
}

impl fmt::Debug for CompilerErrorKind {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Self::ManifestNotFound => write!(f, "ManifestNotFound"),
            Self::UnknownError => write!(f, "UnknownError"),
        }
    }
}

pub type CompilationResult = result::Result<String, CompilerError>;

pub struct CompilerError {
	code: CompilerErrorKind,
	message: String
}

impl CompilerError {
	pub const fn new(code: CompilerErrorKind, message: String) -> Self {
		return Self { code, message };
	}
	
	pub const fn get_code(&self) -> &CompilerErrorKind {
		return &self.code;
	}

	pub const fn get_message(&self) -> &String {
		return &self.message;
	}

	pub fn get_message_str(&self) -> &str {
		return &self.message.as_str();
	} 
}

impl fmt::Debug for CompilerError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        return f.write_fmt(format_args!("\ncode: {:?}\nmessage: {}", &self.code, &self.message));
	}
}

fn get_error_kind(kind: io::ErrorKind) -> CompilerErrorKind{
	match kind {
		io::ErrorKind::NotFound => CompilerErrorKind::ManifestNotFound,

		_ => CompilerErrorKind::UnknownError
	}
}

impl From<io::Error> for CompilerError {
    fn from(value: io::Error) -> Self {
        CompilerError { code: get_error_kind(value.kind()), message: value.to_string() }
    }

}