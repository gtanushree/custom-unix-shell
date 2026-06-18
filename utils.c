#include "shell.h"
#include <stdarg.h>
#include <pwd.h>

/* ── Error reporting ───────────────────────────────────────── */
void sh_error(const char *fmt, ...) {
    va_list ap;
    fprintf(stderr, "myshell: ");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fprintf(stderr, "\n");
    shell.last_status = 1;
}

/* ── Safe strdup ───────────────────────────────────────────── */
char *sh_strdup(const char *s) {
    char *d = strdup(s);
    if (!d) { perror("strdup"); exit(1); }
    return d;
}

/* ── Tilde expansion ───────────────────────────────────────── */
char *sh_expand_tilde(const char *path) {
    if (!path || path[0] != '~') return sh_strdup(path);

    const char *rest;
    char       *home;

    if (path[1] == '/' || path[1] == '\0') {
        home = getenv("HOME");
        if (!home) {
            struct passwd *pw = getpwuid(getuid());
            home = pw ? pw->pw_dir : "";
        }
        rest = path + 1;
    } else {
        /* ~username/... */
        char user[256];
        rest = strchr(path + 1, '/');
        size_t ulen = rest ? (size_t)(rest - path - 1) : strlen(path + 1);
        if (ulen >= sizeof(user)) ulen = sizeof(user) - 1;
        memcpy(user, path + 1, ulen);
        user[ulen] = '\0';
        struct passwd *pw = getpwnam(user);
        home = pw ? pw->pw_dir : "";
        if (!rest) rest = "";
    }

    size_t len = strlen(home) + strlen(rest) + 1;
    char  *buf = malloc(len);
    if (!buf) { perror("malloc"); exit(1); }
    snprintf(buf, len, "%s%s", home, rest);
    return buf;
}

/* ── Search PATH for an executable ─────────────────────────── */
char *sh_which(const char *name) {
    if (!name || !*name) return NULL;

    /* absolute or relative path */
    if (strchr(name, '/')) {
        if (access(name, X_OK) == 0) return sh_strdup(name);
        return NULL;
    }

    const char *path_env = getenv("PATH");
    if (!path_env) return NULL;

    char *path_copy = sh_strdup(path_env);
    char *dir       = strtok(path_copy, ":");
    char  buf[PATH_MAX];

    while (dir) {
        snprintf(buf, sizeof(buf), "%s/%s", dir, name);
        if (access(buf, X_OK) == 0) {
            free(path_copy);
            return sh_strdup(buf);
        }
        dir = strtok(NULL, ":");
    }

    free(path_copy);
    return NULL;
}

/* ── Set FD_CLOEXEC on a file descriptor ───────────────────── */
int sh_set_cloexec(int fd) {
    int flags = fcntl(fd, F_GETFD);
    if (flags < 0) return -1;
    return fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
}
