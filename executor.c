#include "shell.h"

/* ── Expand $VAR, $?, $$, ~ in a single word ────────────────── */
static char *expand_word(const char *s) {
    static char buf[MAX_INPUT * 4];
    int o = 0;
    const char *p = s;

    while (*p && o < (int)sizeof(buf) - 2) {
        if (*p == '~' && (p == s || *(p-1) == '\0')) {
            const char *home = getenv("HOME");
            if (!home) home = "";
            int hl = strlen(home);
            memcpy(buf + o, home, hl); o += hl; p++;
        } else if (*p == '$') {
            p++;
            if (*p == '?') {
                o += snprintf(buf+o, sizeof(buf)-o, "%d", shell.last_status); p++;
            } else if (*p == '$') {
                o += snprintf(buf+o, sizeof(buf)-o, "%d", (int)getpid()); p++;
            } else if (*p == '{') {
                p++;
                char name[256]; int ni = 0;
                while (*p && *p != '}') name[ni++] = *p++;
                name[ni] = '\0';
                if (*p == '}') p++;
                const char *val = getenv(name);
                if (val) { int vl = strlen(val); memcpy(buf+o,val,vl); o+=vl; }
            } else if (isalpha((unsigned char)*p) || *p == '_') {
                char name[256]; int ni = 0;
                while (isalnum((unsigned char)*p) || *p == '_') name[ni++] = *p++;
                name[ni] = '\0';
                const char *val = getenv(name);
                if (val) { int vl = strlen(val); memcpy(buf+o,val,vl); o+=vl; }
            } else {
                buf[o++] = '$';
            }
        } else {
            buf[o++] = *p++;
        }
    }
    buf[o] = '\0';
    return buf;
}

/* ── Expand all argv in a Command in-place ───────────────────── */
static void expand_argv(Command *cmd) {
    for (int i = 0; i < cmd->argc; i++) {
        char *expanded = sh_strdup(expand_word(cmd->argv[i]));
        free(cmd->argv[i]);
        cmd->argv[i] = expanded;
    }
    /* also expand redirection targets */
    for (Redirection *r = cmd->redirs; r; r = r->next) {
        char *expanded = sh_strdup(expand_word(r->target));
        free(r->target);
        r->target = expanded;
    }
}


static int apply_redirections(Redirection *r) {
    while (r) {
        int fd   = -1;
        int flags = 0;

        switch (r->type) {
            case TOK_REDIR_IN:
                fd = open(r->target, O_RDONLY);
                if (fd < 0) { sh_error("%s: %s", r->target, strerror(errno)); return -1; }
                dup2(fd, STDIN_FILENO);
                close(fd);
                break;

            case TOK_REDIR_OUT:
                flags = O_WRONLY | O_CREAT | O_TRUNC;
                fd = open(r->target, flags, 0644);
                if (fd < 0) { sh_error("%s: %s", r->target, strerror(errno)); return -1; }
                dup2(fd, STDOUT_FILENO);
                close(fd);
                break;

            case TOK_REDIR_APPEND:
                flags = O_WRONLY | O_CREAT | O_APPEND;
                fd = open(r->target, flags, 0644);
                if (fd < 0) { sh_error("%s: %s", r->target, strerror(errno)); return -1; }
                dup2(fd, STDOUT_FILENO);
                close(fd);
                break;

            case TOK_REDIR_ERR:
                flags = O_WRONLY | O_CREAT | O_TRUNC;
                fd = open(r->target, flags, 0644);
                if (fd < 0) { sh_error("%s: %s", r->target, strerror(errno)); return -1; }
                dup2(fd, STDERR_FILENO);
                close(fd);
                break;

            case TOK_REDIR_ERR_APP:
                flags = O_WRONLY | O_CREAT | O_APPEND;
                fd = open(r->target, flags, 0644);
                if (fd < 0) { sh_error("%s: %s", r->target, strerror(errno)); return -1; }
                dup2(fd, STDERR_FILENO);
                close(fd);
                break;

            case TOK_REDIR_BOTH:
                flags = O_WRONLY | O_CREAT | O_TRUNC;
                fd = open(r->target, flags, 0644);
                if (fd < 0) { sh_error("%s: %s", r->target, strerror(errno)); return -1; }
                dup2(fd, STDOUT_FILENO);
                dup2(fd, STDERR_FILENO);
                close(fd);
                break;

            default: break;
        }
        r = r->next;
    }
    return 0;
}

/* ── Execute one command (child side) ─────────────────────── */
int executor_run_command(Command *cmd, int in_fd, int out_fd, int bg, pid_t pgid) {
    if (!cmd->argc) return 0;

    expand_argv(cmd);   /* expand $VAR, ~, $? in all arguments */

    /* VAR=value with no command: set in current environment */
    if (strchr(cmd->argv[0], '=') && cmd->argc == 1) {
        char *eq  = strchr(cmd->argv[0], '=');
        *eq = '\0';
        setenv(cmd->argv[0], eq + 1, 1);
        *eq = '=';
        return 0;
    }

    /* built-in in simple (non-piped) context — run in shell process,
       but we must still apply/restore any file redirections               */
    if (in_fd == STDIN_FILENO && out_fd == STDOUT_FILENO && builtin_is(cmd->argv[0])) {
        /* save original fds */
        int saved_in  = dup(STDIN_FILENO);
        int saved_out = dup(STDOUT_FILENO);
        int saved_err = dup(STDERR_FILENO);

        int rc = 0;
        if (cmd->redirs) rc = apply_redirections(cmd->redirs);
        if (rc == 0)     rc = builtin_dispatch(cmd);

        /* flush stdio buffers BEFORE restoring fds, so buffered output
           (putchar, printf) lands in the redirected file, not the terminal */
        fflush(stdout);
        fflush(stderr);

        /* restore */
        dup2(saved_in,  STDIN_FILENO);
        dup2(saved_out, STDOUT_FILENO);
        dup2(saved_err, STDERR_FILENO);
        close(saved_in); close(saved_out); close(saved_err);
        return rc;
    }

    pid_t pid = fork();
    if (pid < 0) { sh_error("fork: %s", strerror(errno)); return -1; }

    if (pid == 0) {
        /* ── child ── */
        signals_child();

        /* assign process group */
        pid_t my_pgid = (pgid == 0) ? getpid() : pgid;
        setpgid(0, my_pgid);
        if (!bg && pgid == 0) tcsetpgrp(STDIN_FILENO, my_pgid);

        /* wire up pipe fds */
        if (in_fd != STDIN_FILENO) {
            dup2(in_fd, STDIN_FILENO);
            close(in_fd);
        }
        if (out_fd != STDOUT_FILENO) {
            dup2(out_fd, STDOUT_FILENO);
            close(out_fd);
        }

        /* apply file redirections */
        if (apply_redirections(cmd->redirs) < 0) exit(1);

        /* expand ~ in argv[0] */
        char *path = sh_expand_tilde(cmd->argv[0]);
        execvp(path, cmd->argv);
        sh_error("%s: %s", cmd->argv[0], strerror(errno));
        free(path);
        exit(127);
    }

    /* ── parent ── */
    /* put child in its process group immediately (avoid race) */
    if (pgid == 0) setpgid(pid, pid);
    else           setpgid(pid, pgid);

    return pid;
}

/* ── Run a complete pipeline ───────────────────────────────── */
static int run_pipeline(Pipeline *pl) {
    Command *cmd  = pl->cmds;
    int      bg   = pl->background;
    int      last_pid __attribute__((unused)) = -1;
    pid_t    pgid = 0;            /* process group for this pipeline */

    /* count stages */
    int nstages = 0;
    for (Command *c = cmd; c; c = c->next) nstages++;

    /* single built-in with no pipes: run in shell process */
    if (nstages == 1 && builtin_is(cmd->argv[0])) {
        return executor_run_command(cmd, STDIN_FILENO, STDOUT_FILENO, 0, 0);
    }

    int in_fd = STDIN_FILENO;
    int stage = 0;

    for (Command *c = cmd; c; c = c->next, stage++) {
        int pipefd[2] = { -1, -1 };
        int out_fd    = STDOUT_FILENO;

        if (c->next) {                 /* not last stage → create pipe */
            if (pipe(pipefd) < 0) { sh_error("pipe: %s", strerror(errno)); return -1; }
            out_fd = pipefd[1];
        }

        int pid = executor_run_command(c, in_fd, out_fd, bg, pgid);

        if (pid > 0) {
            if (pgid == 0) pgid = pid;  /* first child sets the pgid */
            last_pid = pid;
        }

        /* close used ends */
        if (in_fd != STDIN_FILENO) close(in_fd);
        if (out_fd != STDOUT_FILENO) close(out_fd);

        in_fd = pipefd[0];             /* read end for next stage   */
    }

    /* Build cmdline string for job table */
    char cmdline[MAX_INPUT] = {0};
    for (Command *c = pl->cmds; c; c = c->next) {
        for (int i = 0; i < c->argc; i++) {
            if (strlen(cmdline) + strlen(c->argv[i]) + 2 < MAX_INPUT) {
                if (cmdline[0]) strcat(cmdline, " ");
                strcat(cmdline, c->argv[i]);
            }
        }
        if (c->next && strlen(cmdline) + 4 < MAX_INPUT) strcat(cmdline, " | ");
    }

    if (bg) {
        Job *j = job_add(pgid, cmdline, JOB_RUNNING);
        printf("[%d] %d\n", j->id, pgid);
        shell.last_status = 0;
        return 0;
    }

    /* foreground: give terminal to the process group */
    if (shell.interactive) tcsetpgrp(STDIN_FILENO, pgid);

    /* wait for all children in the pipeline */
    int status = 0;
    pid_t wpid;
    while ((wpid = waitpid(-pgid, &status, WUNTRACED)) > 0) {
        if (WIFSTOPPED(status)) {
            Job *j = job_add(pgid, cmdline, JOB_STOPPED);
            printf("\n[%d]+ Stopped\t%s\n", j->id, cmdline);
            break;
        }
    }

    /* reclaim terminal */
    if (shell.interactive) tcsetpgrp(STDIN_FILENO, shell.shell_pgid);

    if (WIFEXITED(status))   shell.last_status = WEXITSTATUS(status);
    else if (WIFSIGNALED(status)) shell.last_status = 128 + WTERMSIG(status);

    return shell.last_status;
}

/* ── Public: run a full pipeline list with &&/||/; logic ───── */
int executor_run(Pipeline *pl) {
    int status = 0;

    while (pl) {
        jobs_update();

        status = run_pipeline(pl);
        shell.last_status = status;

        /* pl->connector is the operator BETWEEN pl and pl->next.
         *
         *   false  &&  echo yes   ;   echo done
         *   [pl1] AND  [pl2]      ;   [pl3]
         *
         * If AND and status!=0: skip pl2, continue from pl3.
         * If OR  and status==0: skip pl2, continue from pl3.
         * Otherwise: advance normally.
         */
        int conn = pl->connector;
        int skip = (conn == TOK_AND && status != 0) ||
                   (conn == TOK_OR  && status == 0);

        pl = pl->next;   /* move to potential next (the one to maybe skip) */
        if (skip && pl) pl = pl->next;  /* skip it */
    }

    return status;
}
