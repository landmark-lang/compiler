/* Standalone peer for Process::run. Force enough output before reading
 * stdin to deadlock any implementation that services pipes in sequence. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv) {
  static char data[16384];
  if (argc == 1)
    return 0;
  if (!strcmp(argv[1], "wait")) {
    sleep(30);
    return 1;
  }
  if (!strcmp(argv[1], "limit")) {
    for (int i = 0; i < 513; ++i)
      if (!fwrite(data, sizeof(data), 1, stderr))
        break;
    return 2;
  }
  if (argc != 3 || strcmp(argv[2], ""))
    return 3;
  fputs(argv[1], stderr);
  for (int i = 0; i < 32; ++i) {
    fwrite(data, sizeof(data), 1, stderr);
    fwrite(data, sizeof(data), 1, stdout);
  }
  size_t n;
  while ((n = fread(data, 1, sizeof(data), stdin)))
    fwrite(data, 1, n, stdout);
  return 7;
}
