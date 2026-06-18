#ifndef SHELL_H
#define SHELL_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <signal.h>
#include <errno.h>
#include <termios.h>
#include <limits.h>
#include <ctype.h>

/* ── Limits ────────────────────────────────────────────────── */
#ifdef MAX_INPUT
#  undef MAX_INPUT
#endif
#define MAX_INPUT       4096      /* shell input buffer size */
#define MAX_ARGS        256
#define MAX_PIPES       64
#define MAX_JOBS        256
#define MAX_HISTORY     500
#define PROMPT_MAX      256

/* ── Token types ───────────────────────────────────────────── */
typedef enum {
    TOK_WORD,
    TOK_PIPE,           /* |  */
    TOK_REDIR_IN,       /* <  */
    TOK_REDIR_OUT,      /* >  */
    TOK_REDIR_APPEND,   /* >> */
    TOK_REDIR_ERR,      /* 2> */
    TOK_REDIR_ERR_APP,  /* 2>> */
    TOK_REDIR_BOTH,     /* &> */
    TOK_BG,             /* &  */
    TOK_SEMICOLON,      /* ;  */
    TOK_AND,            /* && */
    TOK_OR,             /* || */
    TOK_LPAREN,         /* (  */
    TOK_RPAREN,         /* )  */
    TOK_EOF
} TokenType;

/* ── I/O Redirection ───────────────────────────────────────── */
typedef struct Redirection {
    TokenType        type;
    char            *target;       /* filename or &N */
    struct Redirection *next;
} Redirection;

/* ── Single command in a pipeline ─────────────────────────── */
typedef struct Command {
    char        **argv;            /* NULL-terminated argument vector */
    int           argc;
    Redirection  *redirs;          /* linked list of redirections    */
    struct Command *next;          /* next stage in pipeline         */
} Command;

/* ── A full pipeline / command list node ──────────────────── */
typedef struct Pipeline {
    Command      *cmds;            /* stages                         */
    int           background;      /* run in background?             */
    int           connector;       /* TOK_SEMICOLON / AND / OR / 0  */
    struct Pipeline *next;
} Pipeline;

/* ── Job states ────────────────────────────────────────────── */
typedef enum {
    JOB_RUNNING,
    JOB_STOPPED,
    JOB_DONE
} JobState;

/* ── Job control entry ────────────────────────────────────── */
typedef struct Job {
    int       id;                  /* shell job number               */
    pid_t     pgid;                /* process group id               */
    char      cmdline[MAX_INPUT];  /* original command string        */
    JobState  state;
    int       notified;            /* has "Done" been printed?       */
} Job;

/* ── History entry ────────────────────────────────────────── */
typedef struct {
    char *line;
    int   index;
} HistEntry;

/* ── Shell global state ───────────────────────────────────── */
typedef struct {
    pid_t    shell_pgid;
    int      interactive;
    int      last_status;          /* $? equivalent                  */

    Job      jobs[MAX_JOBS];
    int      job_count;
    int      next_job_id;

    HistEntry history[MAX_HISTORY];
    int       hist_count;
    int       hist_index;

    char     *prompt;
    char      cwd[PATH_MAX];
} Shell;

extern Shell shell;

/* ── Module interfaces ────────────────────────────────────── */

/* lexer.c */
typedef struct { TokenType type; char *value; } Token;
Token  *lexer_tokenize(const char *input, int *count);
void    lexer_free_tokens(Token *tokens, int count);

/* parser.c */
Pipeline *parser_parse(Token *tokens, int count);
void      parser_free_pipeline(Pipeline *p);

/* executor.c */
int  executor_run(Pipeline *p);
int  executor_run_command(Command *cmd, int in_fd, int out_fd, int bg, pid_t pgid);

/* builtins.c */
int  builtin_dispatch(Command *cmd);
int  builtin_is(const char *name);

/* jobs.c */
void  jobs_init(void);
Job  *job_add(pid_t pgid, const char *cmdline, JobState state);
void  job_remove(int id);
Job  *job_find_by_id(int id);
Job  *job_find_by_pgid(pid_t pgid);
void  jobs_update(void);
void  jobs_print_all(void);
void  job_put_foreground(Job *j, int cont);
void  job_put_background(Job *j, int cont);

/* signals.c */
void signals_init(void);
void signals_child(void);

/* history.c */
void  history_add(const char *line);
void  history_print(void);
char *history_get(int n);

/* utils.c */
void  sh_error(const char *fmt, ...);
char *sh_strdup(const char *s);
char *sh_expand_tilde(const char *path);
char *sh_which(const char *name);
int   sh_set_cloexec(int fd);

#endif /* SHELL_H */
