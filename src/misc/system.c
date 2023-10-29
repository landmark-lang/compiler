#include <unistd.h>
#include <stdlib.h>
#include <time.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <lmc/version.h>
#include <lmc/build.h>
#include <lmc/lexer.h>
#include <lmc/manifest.h>
#include <lmk/fs.h>
#include <lmk/alloc_tracker.h>

uint64_t lmk_getCurrentTimestamp() {
    struct timeval te; 
    gettimeofday(&te, NULL); // get current time
    uint64_t milliseconds = te.tv_sec*1000LL + te.tv_usec/1000; // calculate milliseconds
    return milliseconds;
}

uint64_t lmk_sleep(long msec) {
    struct timespec ts;
    int res;

    if (msec < 0) {
        errno = EINVAL;
        return -1;
    }

    ts.tv_sec = msec / 1000;
    ts.tv_nsec = (msec % 1000) * 1000000;

    do {
        #ifdef WIN32
        res = sleep(msec/1000);
        #else
        res = nanosleep(&ts, &ts);
        #endif
    } while (res && errno == EINTR);

    return res;
}
