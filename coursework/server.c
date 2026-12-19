#include "common.h"
#include <stdarg.h>

typedef struct
{
    pid_t pid;
    int fd, room;
} Player;

typedef struct
{
    char name[32], word[WORD_LEN + 1];
    int capacity, started;
} Room;

static Player players[MAX_PLAYERS];
static Room rooms[MAX_ROOMS];
static volatile sig_atomic_t running = 1;
static const char *words[] = {
    "apple", "grape", "lemon", "peach", "mango",
    "chair", "table", "stone", "plant", "water",
    "bread", "cloud", "flame", "green", "sheep",
    "river", "ocean", "tiger", "zebra", "house"};
static void stop(int s)
{
    (void)s;
    running = 0;
}

static int count(int r)
{
    int n = 0;
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (players[i].pid && players[i].room == r)
            n++;
    return n;
}

static int tell(int i, const char *fmt, ...)
{
    char buf[TEXT];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    size_t n = strlen(buf);
    if (n >= sizeof buf - 1)
        n = sizeof buf - 2;
    buf[n++] = '\n';
    ssize_t w;
    do
    {
        w = write(players[i].fd, buf, n);
    } while (w < 0 && errno == EINTR);
    return w == (ssize_t)n ? 0 : -1;
}

static void broadcast(int r, const char *msg)
{
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (players[i].pid && players[i].room == r)
            tell(i, "%s", msg);
}

static void leave(int i)
{
    int r = players[i].room;
    players[i].room = -1;
    if (r < 0)
        return;
    if (!count(r))
    {
        memset(&rooms[r], 0, sizeof rooms[r]);
        return;
    }
    char msg[TEXT];
    snprintf(msg, sizeof msg, "Player %ld left. %d remain. %s", (long)players[i].pid,
             count(r), rooms[r].started ? "Game continues." : "Waiting for players.");
    broadcast(r, msg);
}

static void disconnect(int i)
{
    leave(i);
    close(players[i].fd);
    players[i].pid = 0;
}

static int find_player(pid_t p)
{
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (players[i].pid == p)
            return i;
    return -1;
}

static int find_room(const char *s)
{
    for (int i = 0; i < MAX_ROOMS; i++)
        if (rooms[i].name[0] && !strcmp(s, rooms[i].name))
            return i;
    return -1;
}

static void join(int i, int r)
{
    players[i].room = r;
    char msg[TEXT];
    snprintf(msg, sizeof msg, "Room %s: %d/%d players", rooms[r].name, count(r),
             rooms[r].capacity);
    broadcast(r, msg);
    if (count(r) == rooms[r].capacity)
    {
        rooms[r].started = 1;
        strcpy(rooms[r].word, words[rand() % (sizeof words / sizeof words[0])]);
        broadcast(r, "START! Guess a five-letter English word using guess WORD.");
    }
}

static void handle(Request *req)
{
    req->command[TEXT - 1] = 0;
    if (req->pid <= 0)
        return;
    int i = find_player(req->pid);
    if (!strcmp(req->command, "hello"))
    {
        if (i >= 0)
            return;
        char path[64];
        client_path(path, sizeof path, req->pid);
        int fd = open(path, O_WRONLY | O_NONBLOCK);
        if (fd < 0)
            return;
        for (i = 0; i < MAX_PLAYERS && players[i].pid; i++)
        {
        }
        if (i == MAX_PLAYERS)
        {
            const char msg[] = "Server full.\n";
            write(fd, msg, sizeof msg - 1);
            close(fd);
            return;
        }
        players[i] = (Player){
            req->pid, fd, -1};
        tell(i, "Connected. Commands: create NAME N, join NAME, list, guess WORD, leave, quit");
        return;
    }
    if (i < 0)
        return;
    char cmd[32] = {0};
    char arg[64] = {0};
    char extra[64] = {0};
    char tail[2] = {0};
    int n = sscanf(req->command, "%31s %63s %63s %1s", cmd, arg, extra, tail);
    int r = players[i].room;
    if (!strcmp(cmd, "quit") && n == 1)
    {
        tell(i, "Bye!");
        disconnect(i);
    }
    else if (!strcmp(cmd, "leave") && n == 1)
    {
        if (r < 0)
            tell(i, "Not in a room.");
        else
        {
            leave(i);
            tell(i, "You left the room.");
        }
    }
    else if (!strcmp(cmd, "list") && n == 1)
    {
        int any = 0;
        for (int j = 0; j < MAX_ROOMS; j++)
            if (rooms[j].name[0])
            {
                tell(i, "%s: %d/%d (%s)", rooms[j].name, count(j), rooms[j].capacity,
                     rooms[j].started ? "playing" : "waiting");
                any = 1;
            }
        if (!any)
            tell(i, "No rooms.");
    }
    else if (!strcmp(cmd, "create") && n == 3)
    {
        char *end;
        long cap = strtol(extra, &end, 10);
        if (r >= 0)
        {
            tell(i, "Leave your current room first.");
            return;
        }
        if (*end || cap < 2 || cap > MAX_PLAYERS || strlen(arg) >= sizeof rooms[0].name)
        {
            tell(i, "Use create NAME N (2..32 players, name up to 31 characters).");
            return;
        }
        if (find_room(arg) >= 0)
        {
            tell(i, "Room already exists.");
            return;
        }
        int j;
        for (j = 0; j < MAX_ROOMS && rooms[j].name[0]; j++)
        {
        }
        if (j == MAX_ROOMS)
        {
            tell(i, "Room limit reached.");
            return;
        }
        strcpy(rooms[j].name, arg);
        rooms[j].capacity = (int)cap;
        join(i, j);
    }
    else if (!strcmp(cmd, "join") && n == 2)
    {
        int j = find_room(arg);
        if (r >= 0)
            tell(i, "Leave your current room first.");
        else if (j < 0)
            tell(i, "Room not found.");
        else if (rooms[j].started)
            tell(i, "Game already started.");
        else
            join(i, j);
    }
    else if (!strcmp(cmd, "guess") && n == 2)
    {
        if (r < 0 || !rooms[r].started)
        {
            tell(i, "Game has not started.");
            return;
        }
        for (size_t k = 0; arg[k]; k++)
            arg[k] = (char)tolower((unsigned char)arg[k]);
        if (!valid_word(arg))
        {
            tell(i, "Enter exactly five English letters.");
            return;
        }
        int bulls, cows;
        score(rooms[r].word, arg, &bulls, &cows);
        char msg[TEXT];
        snprintf(msg, sizeof msg, "Player %ld: %s -> %d bulls, %d cows", (long)req->pid, arg,
                 bulls, cows);
        broadcast(r, msg);
        if (bulls == WORD_LEN)
        {
            snprintf(msg, sizeof msg, "Player %ld wins! Secret: %s. Room closed.",
                     (long)req->pid, rooms[r].word);
            broadcast(r, msg);
            for (int j = 0; j < MAX_PLAYERS; j++)
                if (players[j].pid && players[j].room == r)
                    players[j].room = -1;
            memset(&rooms[r], 0, sizeof rooms[r]);
        }
    }
    else
    {
        tell(i, "Invalid command.");
    }
}

int main(void)
{
    signal(SIGINT, stop);
    signal(SIGTERM, stop);
    signal(SIGPIPE, SIG_IGN);
    srand((unsigned)time(NULL));
    if (mkfifo(SERVER_FIFO, 0600) < 0)
    {
        perror("mkfifo server (remove stale FIFO only if no server is running)");
        return 1;
    }
    int fd = nonblock_reader(SERVER_FIFO);
    int keep = open(SERVER_FIFO, O_WRONLY | O_NONBLOCK);
    if (fd < 0 || keep < 0)
    {
        perror("open");
        unlink(SERVER_FIFO);
        return 1;
    }
    printf("Server started.\n");
    fflush(stdout);
    unsigned char buf[sizeof(Request)];
    size_t used = 0;
    while (running)
    {
        struct pollfd p = {
            fd, POLLIN, 0};
        int rc = poll(&p, 1, 200);
        if (rc < 0 && errno != EINTR)
            break;
        if (rc > 0 && (p.revents & POLLIN))
        {
            ssize_t k = read(fd, buf + used, sizeof buf - used);
            if (k > 0)
            {
                used += (size_t)k;
                if (used == sizeof buf)
                {
                    Request req;
                    memcpy(&req, buf, sizeof req);
                    used = 0;
                    handle(&req);
                }
            }
        }
        for (int i = 0; i < MAX_PLAYERS; i++)
            if (players[i].pid)
            {
                struct pollfd q = {
                    players[i].fd, POLLOUT, 0};
                if ((kill(players[i].pid, 0) < 0 && errno == ESRCH) || (poll(&q, 1, 0) > 0 &&
                                                                        (q.revents & (POLLERR | POLLHUP | POLLNVAL))))
                    disconnect(i);
            }
    }
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (players[i].pid)
        {
            tell(i, "Server stopped.");
            close(players[i].fd);
        }
    close(keep);
    close(fd);
    unlink(SERVER_FIFO);
    return 0;
}
