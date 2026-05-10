use sha2::{Digest, Sha512};
use std::path::Path;

/// The result of reading a source file.  Includes the raw text content and a
/// SHA-512 hex digest of that content (mirrors `LmkSourceReader` in
/// `util/io.go`).
#[derive(Debug, Clone)]
pub struct SourceReader {
    pub content: String,
    pub hashcode: String,
}

/// Read a source file from the given path, returning both the UTF-8 content
/// and its SHA-512 hex digest.  Returns an error string on failure so the
/// caller can emit a structured diagnostic.
pub fn read_source_file(path: impl AsRef<Path>) -> Result<SourceReader, String> {
    let path = path.as_ref();
    let bytes = std::fs::read(path)
        .map_err(|e| format!("Cannot read source file '{}': {}", path.display(), e))?;

    let content = String::from_utf8(bytes.clone())
        .map_err(|e| format!("Source file '{}' is not valid UTF-8: {}", path.display(), e))?;

    let mut hasher = Sha512::new();
    hasher.update(&bytes);
    let hash = hasher.finalize();
    let hashcode = hex_encode(&hash);

    Ok(SourceReader { content, hashcode })
}

fn hex_encode(bytes: &[u8]) -> String {
    const HEX: &[u8] = b"0123456789abcdef";
    let mut out = String::with_capacity(bytes.len() * 2);
    for &b in bytes {
        out.push(HEX[(b >> 4) as usize] as char);
        out.push(HEX[(b & 0xf) as usize] as char);
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::io::Write;

    #[test]
    fn hashcode_is_hex_sha512() {
        let tmp = std::env::temp_dir().join(format!("lmk_io_test_{}.lmk", std::process::id()));
        let mut f = std::fs::File::create(&tmp).expect("create temp file");
        f.write_all(b"hello world").expect("write");

        let reader = read_source_file(&tmp).expect("read");
        assert_eq!(reader.content, "hello world");
        // SHA-512 of "hello world" starts with 309ecc48...
        assert!(reader.hashcode.starts_with("309ecc48"));
        assert_eq!(reader.hashcode.len(), 128);

        let _ = std::fs::remove_file(tmp);
    }
}
