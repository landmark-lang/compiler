# define the C compiler to use
CC = zig cc

# define any compile-time flags
CFLAGS = -Wall -g

# define any directories containing header files other than /usr/include
INCLUDES = -I/usr/local/include  -I./include -I../src/include

# define library paths in addition to /usr/lib
#   if I wanted to include libraries not in /usr/lib I'd specify
#   their path using -Lpath, something like:
LFLAGS = -L/usr/lib  -L./lib

# define any libraries to link into executable:
#   if I want to link in libraries (libx.so or libx.a) I use the -llibname 
#   option, something like (this will link in libmylib.so and libm.so:
LIBS = -lwregex.linux_x86_64 -lcjson.linux_x86_64

# define the C source files
SRCS = $(shell find src/ -maxdepth 4 -type f -regex ".*\.c")
SRCS += $(shell find ../src/util/ -maxdepth 4 -type f -regex ".*\.c")

# define the C object files 
#
# This uses Suffix Replacement within a macro:
#   $(name:string1=string2)
#         For each word in 'name' replace 'string1' with 'string2'
# Below we are replacing the suffix .c of all words in the macro SRCS
# with the .o suffix
#
OBJS = $(SRCS:.c=.o)

# define the executable file 
MAIN = ../bin/lmc

#
# The following part of the makefile is generic; it can be used to 
# build any executable just by changing the definitions above and by
# deleting dependencies appended to the file from 'make depend'
ifeq ($(BUILD),debug)
# Debug
CFLAGS += -O0 -g
LDFLAGS +=
else
# Release mode
CFLAGS += -O2 -DNDEBUG
LDFLAGS += -s
endif

.PHONY: depend clean

all:    $(MAIN)
	@echo  Landmark compiler has been built

$(MAIN): $(OBJS) 
	$(CC) $(CFLAGS) $(INCLUDES) -o $(MAIN) $(OBJS) $(LFLAGS) $(LIBS) -target x86_64-linux-musl

# this is a suffix replacement rule for building .o's from .c's
# it uses automatic variables $<: the name of the prerequisite of
# the rule(a .c file) and $@: the name of the target of the rule (a .o file) 
# (see the gnu make manual section about automatic variables)
.c.o:
	$(CC) $(CFLAGS) $(INCLUDES) -c $<  -o $@ -target x86_64-linux-musl

clean:
	$(RM) $(OBJS) **~ vgcore.* perf.data*

depend: $(SRCS)
	makedepend $(INCLUDES) $^

clear:
	clear

# DO NOT DELETE THIS LINE -- make depend needs it
