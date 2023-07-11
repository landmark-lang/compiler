/*!
# The Release Builder
This is the module that handles the creation of production ready packages for Landmark
apps. It performs all the necessary optimizations like tree shaking to the AST before 
it the sends the finalized AST to The Build Packager so that it would write the 
`app.lmia` file. 
*/

use crate::build::{lexer, parser, emit};