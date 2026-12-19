#include "common.h"

static volatile sig_atomic_t running = 1;
static void stop(int s) {
    (void) s;
    running = 0;
}

int main(void) {
    signal(SIGINT, stop);
    signal(SIGTERM, stop);
    signal(SIGPIPE, SIG_IGN);
    Request req = {0};
    req.pid = getpid();
    char path[64];
    client_path(path, sizeof path, req.pid);
    if (mkfifo(path, 0600) < 0) {
        perror("mkfifo client");
        return 1;
    }
    int in = nonblock_reader(path);
    int hold = open(path, O_WRONLY | O_NONBLOCK);
    int out = open(SERVER_FIFO, O_WRONLY | O_NONBLOCK);
    if (in < 0 || hold < 0 || out < 0) {
        perror("open (start server first)");
        goto fail;
    }
    strcpy(req.command, "hello");
    if (send_request(out, &req) < 0)
        goto fail;
    struct pollfd first = {
        in, POLLIN, 0
    };
    if (poll(&first, 1, 3000) <= 0) {
        fprintf(stderr, "No server response.\n");
        goto fail;
    }
    close(hold);
    hold = -1;
    printf("Enter commands (help: create NAME N / join NAME / list / guess WORD / leave / quit)\n");
    fflush(stdout);
    char line[TEXT];
    size_t len = 0;
    int overflow = 0, quitting = 0;
    while (running) {
        struct pollfd p[2] = {
            {
                in, POLLIN, 0
            }, {
                STDIN_FILENO, quitting ? 0 : POLLIN, 0
            }
        };
        int rc = poll(p, 2, quitting ? 1000 : -1);
        if (rc < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        if (!rc && quitting)
            break;
        if (p[0].revents & (POLLIN | POLLHUP | POLLERR)) {
            char b[512];
            ssize_t k = read(in, b, sizeof b);
            if (k > 0) {
                fwrite(b, 1, (size_t) k, stdout);
                fflush(stdout);
            } else if (k == 0 || (errno != EAGAIN && errno != EINTR)) {
                break;
            }
        }
        if (!quitting && (p[1].revents & (POLLIN | POLLHUP))) {
            char ch;
            ssize_t k = read(STDIN_FILENO, &ch, 1);
            if (k <= 0) {
                if (k < 0 && errno == EINTR)
                    continue;
                break;
            }
            if (ch == '\n') {
                if (overflow)
                    fprintf(stderr, "Command too long.\n");
                else {
                    line[len] = 0;
                    memset(req.command, 0, sizeof req.command);
                    strcpy(req.command, line);
                    if (send_request(out, &req) < 0) {
                        perror("send");
                        break;
                    }
                    if (!strcmp(line, "quit"))
                        quitting = 1;
                }
                len = 0;
                overflow = 0;
            } else if (len < sizeof line - 1) {
                line[len++] = ch;
            }
            else {
                overflow = 1;
            }
        }
    }
    if (!quitting) {
        strcpy(req.command, "quit");
        send_request(out, &req);
    }
    close(out);
    close(in);
    unlink(path);
    return 0;
fail:
    if (in >= 0)
        close(in);
    if (hold >= 0)
        close(hold);
    if (out >= 0)
        close(out);
    unlink(path);
    return 1;
}

