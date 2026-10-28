#include "uciclient.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/wait.h>
#include <unistd.h>

#include "util.h"

static bool write_all(int fd, const char *data, size_t n) {
    size_t off = 0;
    while (off < n) {
        ssize_t k = write(fd, data + off, n - off);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return false;
        off += (size_t)k;
    }
    return true;
}

/* A line of any length: a position with hundreds of moves is several kilobytes. */
bool uci_engine_send(UciEngine *e, const char *line) { return write_all(e->to_fd, line, strlen(line)) && write_all(e->to_fd, "\n", 1); }

int uci_engine_read_line(UciEngine *e, char *line, size_t n, long timeout_ms) {
    long deadline = now_ms() + timeout_ms;
    for (;;) {
        char *nl = memchr(e->buf, '\n', e->len);
        if (nl) {
            size_t len = (size_t)(nl - e->buf);
            size_t copy = len < n - 1 ? len : n - 1;
            memcpy(line, e->buf, copy);
            line[copy] = 0;
            if (copy > 0 && line[copy - 1] == '\r') line[copy - 1] = 0;
            memmove(e->buf, nl + 1, e->len - len - 1);
            e->len -= len + 1;
            return 1;
        }
        if (e->len >= sizeof e->buf - 1) e->len = 0; /* an absurdly long line: drop it */
        long left = deadline - now_ms();
        if (left < 0) left = 0;
        struct pollfd pfd = {e->from_fd, POLLIN, 0};
        int r = poll(&pfd, 1, (int)left);
        if (r < 0 && errno == EINTR) continue;
        if (r == 0) return 0;
        if (r < 0) return -1;
        ssize_t k = read(e->from_fd, e->buf + e->len, sizeof e->buf - 1 - e->len);
        if (k <= 0) return -1;
        e->len += (size_t)k;
    }
}

bool uci_engine_start(UciEngine *e, const char *command, char *err, size_t err_len) {
    memset(e, 0, sizeof *e);
    e->pid = -1;
    char copy[512];
    if (strlen(command) >= sizeof copy) {
        snprintf(err, err_len, "engine command too long");
        return false;
    }
    strcpy(copy, command);
    char *argv[32];
    int argc = 0;
    for (char *tok = strtok(copy, " "); tok && argc < 31; tok = strtok(NULL, " ")) argv[argc++] = tok;
    argv[argc] = NULL;
    if (argc == 0) {
        snprintf(err, err_len, "empty engine command");
        return false;
    }
    int in_pipe[2], out_pipe[2];
    if (pipe(in_pipe) != 0 || pipe(out_pipe) != 0) {
        snprintf(err, err_len, "pipe failed: %s", strerror(errno));
        return false;
    }
    signal(SIGPIPE, SIG_IGN);
    pid_t pid = fork();
    if (pid < 0) {
        snprintf(err, err_len, "fork failed: %s", strerror(errno));
        return false;
    }
    if (pid == 0) {
        dup2(in_pipe[0], STDIN_FILENO);
        dup2(out_pipe[1], STDOUT_FILENO);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) dup2(devnull, STDERR_FILENO);
        close(in_pipe[0]);
        close(in_pipe[1]);
        close(out_pipe[0]);
        close(out_pipe[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(in_pipe[0]);
    close(out_pipe[1]);
    e->pid = pid;
    e->to_fd = in_pipe[1];
    e->from_fd = out_pipe[0];
    if (!uci_engine_send(e, "uci")) {
        snprintf(err, err_len, "cannot talk to '%s'", argv[0]);
        uci_engine_stop(e);
        return false;
    }
    char line[512];
    long deadline = now_ms() + 10000;
    for (;;) {
        long left = deadline - now_ms();
        int r = left > 0 ? uci_engine_read_line(e, line, sizeof line, left) : 0;
        if (r <= 0) {
            snprintf(err, err_len, r == 0 ? "'%s' did not answer uci within 10 seconds" : "'%s' exited during the uci handshake", argv[0]);
            uci_engine_stop(e);
            return false;
        }
        if (strncmp(line, "id name ", 8) == 0) snprintf(e->name, sizeof e->name, "%.63s", line + 8);
        if (strcmp(line, "uciok") == 0) break;
    }
    if (!e->name[0]) snprintf(e->name, sizeof e->name, "%.63s", argv[0]);
    return true;
}

bool uci_engine_setoption(UciEngine *e, const char *name, const char *value) {
    char line[300];
    snprintf(line, sizeof line, "setoption name %s value %s", name, value);
    return uci_engine_send(e, line);
}

bool uci_engine_ready(UciEngine *e, long timeout_ms) {
    if (!uci_engine_send(e, "isready")) return false;
    char line[256];
    long deadline = now_ms() + timeout_ms;
    for (;;) {
        long left = deadline - now_ms();
        if (left <= 0) return false;
        int r = uci_engine_read_line(e, line, sizeof line, left);
        if (r <= 0) return false;
        if (strcmp(line, "readyok") == 0) return true;
    }
}

bool uci_engine_new_game(UciEngine *e) { return uci_engine_send(e, "ucinewgame") && uci_engine_ready(e, 10000); }

bool uci_engine_search(UciEngine *e, const char *moves, const UciGo *go, long timeout_ms, char *best, size_t best_len, int *score_cp, char *err, size_t err_len) {
    size_t cmd_len = strlen(moves) + 40;
    char *cmd = malloc(cmd_len);
    if (!cmd) {
        snprintf(err, err_len, "out of memory");
        return false;
    }
    if (moves[0]) snprintf(cmd, cmd_len, "position startpos moves %s", moves);
    else snprintf(cmd, cmd_len, "position startpos");
    bool sent = uci_engine_send(e, cmd);
    free(cmd);
    if (!sent) {
        snprintf(err, err_len, "engine closed its input");
        return false;
    }
    char go_cmd[256];
    int n = snprintf(go_cmd, sizeof go_cmd, "go");
    if (go->wtime > 0 || go->btime > 0) {
        n += snprintf(go_cmd + n, sizeof go_cmd - (size_t)n, " wtime %ld btime %ld winc %ld binc %ld", go->wtime, go->btime, go->winc, go->binc);
    }
    if (go->movetime > 0) n += snprintf(go_cmd + n, sizeof go_cmd - (size_t)n, " movetime %ld", go->movetime);
    if (go->depth > 0) n += snprintf(go_cmd + n, sizeof go_cmd - (size_t)n, " depth %d", go->depth);
    if (go->nodes > 0) n += snprintf(go_cmd + n, sizeof go_cmd - (size_t)n, " nodes %llu", go->nodes);
    (void)n;
    if (!uci_engine_send(e, go_cmd)) {
        snprintf(err, err_len, "engine closed its input");
        return false;
    }
    *score_cp = 0;
    char line[2048];
    long deadline = now_ms() + timeout_ms;
    for (;;) {
        long left = deadline - now_ms();
        if (left <= 0) {
            snprintf(err, err_len, "no bestmove within %ld ms", timeout_ms);
            return false;
        }
        int r = uci_engine_read_line(e, line, sizeof line, left);
        if (r == 0) {
            snprintf(err, err_len, "no bestmove within %ld ms", timeout_ms);
            return false;
        }
        if (r < 0) {
            snprintf(err, err_len, "engine exited");
            return false;
        }
        if (strncmp(line, "info ", 5) == 0) {
            const char *sc = strstr(line, " score ");
            if (sc) {
                int v;
                if (sscanf(sc, " score cp %d", &v) == 1) *score_cp = v;
                else if (sscanf(sc, " score mate %d", &v) == 1) *score_cp = v > 0 ? 30000 : -30000;
            }
        } else if (strncmp(line, "bestmove ", 9) == 0) {
            size_t k = 0;
            const char *m = line + 9;
            while (m[k] && m[k] != ' ' && k + 1 < best_len) {
                best[k] = m[k];
                k++;
            }
            best[k] = 0;
            return true;
        }
    }
}

void uci_engine_stop(UciEngine *e) {
    if (e->pid > 0) {
        uci_engine_send(e, "quit");
        long deadline = now_ms() + 500;
        int status;
        while (waitpid(e->pid, &status, WNOHANG) == 0 && now_ms() < deadline) {
            struct timespec nap = {0, 5000000};
            nanosleep(&nap, NULL);
        }
        if (waitpid(e->pid, &status, WNOHANG) == 0) {
            kill(e->pid, SIGKILL);
            waitpid(e->pid, &status, 0);
        }
    }
    if (e->to_fd > 0) close(e->to_fd);
    if (e->from_fd > 0) close(e->from_fd);
    e->pid = -1;
    e->to_fd = e->from_fd = 0;
}
