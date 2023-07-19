/*!
# The Debug Builder
This is the module that handles the creation of the debug builds of Landmark projects.
Debug builds generally tend to have more symbolic information that would help when
debugging but Landmark takes it over the top and to the next level by generating a file  
called the `bookmark`. This `bookmark` file is a file that maps the instruction pointers
of each instruction in the [app.lmia](https://lmk.nemesysng.com/docs/app_lmia) file to
its equivalent line number, start, and end inside the source code. This bookmark file
however starts with a checksum of all the source files. If any file is changed and its
checksum altered, the debugger would recompile that entire file and then inject it to
the region it occupies in the `app.lmia` file. Bothersome, right?
*/
use crate::build::{emit, lexer, parser};

