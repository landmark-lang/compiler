/**
  This verb is what is used to tell the compiler to build the entire Landmark project
  using its config.json file. You see, the config.json file has to be the single most
  familiar thing about Landmark.

  It works pretty much like the manifest files of any other programming language. Namely, 
  a package.yaml for Dart, Cargo.toml for Rust, and package.json for JavaScript. I chose
  JSON because it already exists and is quite popularly readable.
 */
pub const BUILD: &str = "build";

/**
  This verb is what is used to tell the compiler to create a new Landmark project in 
  the current working directory. The parameter immediately after this verb is the name
  of the app and working directory to create.
 */
pub const CREATE: &str = "new";

/**
  This verb is what is used to get all relevant assisting information about the Landmark
  compiler or a certain command verb.
 */
pub const HELP: &str = "help";

/**
  This command is used to delete all files generated because of a compilation from the
  current working directory.
 */
pub const CLEAN: &str = "clean";