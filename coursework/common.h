#ifndef COMMON_H
#define COMMON_H
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <poll.h>
#include <signal.h>
#include <errno.h>
#include <ctype.h>
#include <time.h>

#define MAX_PLAYERS 32
#define MAX_ROOMS 16
#define SERVER_FIFO "server.fifo"
#define TEXT 240
#define WORD_LEN 5

typedef struct {
    pid_t pid;
    char command[TEXT];
} Request;

static inline void client_path(char *out, size_t n, pid_t pid) {
    snprintf(out, n, "client_%ld.fifo", (long) pid);
}

static inline int nonblock_reader(const char *path) {
    return open(path, O_RDONLY | O_NONBLOCK);
}

static inline int send_request(int fd, const Request *r) {
    ssize_t n;
    do {
        n = write(fd, r, sizeof *r);
    } while (n < 0 && errno == EINTR);
    return n == (ssize_t) sizeof *r ? 0 : -1;
}

static inline int valid_word(const char *s) {
    if (strlen(s) != WORD_LEN)
        return 0;
    for (size_t i = 0; i < WORD_LEN; i++)
        if (s[i] < 'a' || s[i] > 'z')
            return 0;
    return 1;
}

static inline void score(const char *secret, const char *guess, int *bulls, int *cows) {
    int a[26] = {0};
    int b[26] = {0};
    *bulls = *cows = 0;
    for (int i = 0; i < WORD_LEN; i++)
        if (secret[i] == guess[i])
            ++*bulls;
        else {
            ++a[secret[i] - 'a'];
            ++b[guess[i] - 'a'];
        }
    for (int i = 0; i < 26; i++)
        *cows += a[i] < b[i] ? a[i] : b[i];
}

#endif
