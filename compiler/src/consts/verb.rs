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

/**
 * This verb is used to manage the versions of the Landmark SDK that exist on this machine.
 * You know, it can also be used to shift between versions which essentially means it allows
 * upgrades and downgrades.
 */
pub const VERSION: &str = "version";

/**
 * This verb is used to install a Landmark library. This first stores the library in the global
 * library cache and then anytime any user wants to use the library in any project, it is pulled
 * from the cache immediately.
 * 
 * The contents of the cache are usually invalidated after some specific time period so we usually
 * keep track of the moment they were stored using some timestamp in the cache. Whenever the LM-EOS
 * is run, it would check the cache at startup and then begin to clean the cache.
 * 
 * The user can also use the ```sh lmc remove --cache``` command to empty the package cache. YKW, probably we might not just end up
 * cleaning out the package cache for the user.
 */
pub const INSTALL: &str = "install";

/**
 * This verb is used to uninstall a Landmark library or clear out the library cache. 
 */
pub const REMOVE: &str = "remove";

/**
 * This verb is used to publish a Landmark library to the internet. Well... something like
 * that really is all we ever have to do as standard library maintainers. When we are done
 * rolling out a standard library, true affliction must begin because we would need to create
 * useful dynamic and/or static libraries.
 */
pub const PUBLISH: &str = "publish";

/**
 * This verb is used to bind a user instance to this running compiler and packager instance.
 * This is used so we know what user account to publish this package to every time we the
 * publish verb is called.
 */
pub const LOGIN: &str = "auth";