# define the C compiler to use
CC = zig cc

# The Windows target
TARGET_WINDOWS=x86_64-windows

# The Linux target
TARGET_LINUX=x86_64-linux-musl

# define any compile-time flags
CFLAGS = -Wall -g

# define any directories containing header files other than /usr/include
INCLUDES = -I/usr/local/include -I./include

# define library paths in addition to /usr/lib
#   if I wanted to include libraries not in /usr/lib I'd specify
#   their path using -Lpath, something like:
LFLAGS = -L/usr/lib  -L./lib

# define any libraries to link into executable:
#   if I want to link in libraries (libx.so or libx.a) I use the -llibname 
#   option, something like (this will link in libmylib.so and libm.so:
LIBS = -lwregex.$(TARGET) -lcjson.$(TARGET)

# define the C source files
SRCS = $(shell find src/ -maxdepth 4 -type f -regex ".*\.c")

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
ifeq ($(TARGET), x86_64-windows)
MAIN = ../bin/lmc.exe
else
MAIN = ../bin/lmc
endif
#
# The following part of the makefile is generic; it can be used to 
# build any executable just by changing the definitions above and by
# deleting dependencies appended to the file from 'make depend'
ifeq ($(BUILD),debug)
# Debug
CFLAGS += -DNDEBUG -D_GLIBCXX_DEBUG
LDFLAGS += -s
else
# Release mode
CFLAGS += -O3
LDFLAGS +=
endif

.PHONY: depend clean clear win_amd64_d linux_amd64_d win_amd64 linux_amd64

all:    $(MAIN)
	@echo  Landmark compiler has been built

$(MAIN): $(OBJS) 
	$(CC) $(CFLAGS) $(INCLUDES) -o $(MAIN) $(OBJS) $(LFLAGS) $(LIBS) --target=$(TARGET)

.c.o:
	$(CC) $(CFLAGS) $(INCLUDES) -c $<  -o $@ --target=$(TARGET)

clean:
	$(RM) $(OBJS) **~ vgcore.* perf.data* ../**/main.lib ../**/*.pdb

clear:
	clear

win_amd64_d:
	make TARGET=x86_64-windows BUILD=debug

linux_amd64_d:
	make TARGET=x86_64-linux-musl BUILD=debug

win_amd64:
	make TARGET=x86_64-windows BUILD=release

linux_amd64:
	make TARGET=x86_64-linux-musl BUILD=release

# DO NOT DELETE THIS LINE -- make depend needs it
