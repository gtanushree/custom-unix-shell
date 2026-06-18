# myshell — A Custom POSIX Unix Shell

A fully functional Unix shell built from scratch using POSIX system calls.
~1500 lines of C11 across 9 modular source files.

## Features

| Feature | Details |
|---|---|
| Pipelines | `cmd1 \| cmd2 \| cmd3` — arbitrary depth |
| I/O Redirection | `<`, `>`, `>>`, `2>`, `2>>`, `&>` |
| Background jobs | `cmd &` |
| Job control | `jobs`, `fg %N`, `bg %N`, Ctrl-Z support |
| Logic operators | `&&`, `\|\|`, `;` |
| Built-ins | `cd`, `pwd`, `exit`, `echo`, `type`, `history`, `export`, `unset` |
| Variable expansion | `$VAR`, `${VAR}`, `$?`, `$$` |
| Tilde expansion | `~`, `~user` |
| Quoting | Single `'`, double `"`, backslash escapes |
| History | 500-entry in-session history with dedup |
| Line continuation | Trailing `\` joins lines |
| Script execution | `./myshell script.sh` |
| Startup file | `~/.myshellrc` sourced on startup |
| Signal handling | SIGINT, SIGTSTP, SIGCHLD, SIGHUP |

## Build

```bash
make          # debug build with ASan + UBSan
make release  # optimised release build
make clean    # remove build artifacts
make valgrind # run under valgrind
```

## Usage

```bash
./myshell                  # interactive REPL
./myshell script.sh        # execute a script
```

## Architecture

```
src/
├── shell.h      — shared types, structs (Token, Command, Pipeline, Job, Shell)
├── main.c       — REPL, variable expansion, prompt, startup
├── lexer.c      — tokeniser (handles quotes, escapes, all operators)
├── parser.c     — recursive-descent parser → Pipeline/Command AST
├── executor.c   — fork/exec, pipelines, I/O redirection, job launching
├── builtins.c   — cd, pwd, exit, echo, type, history, jobs, fg, bg, export, unset
├── jobs.c       — job table: add/remove/update, fg/bg, waitpid loop
├── signals.c    — signal setup for shell process and child restoration
├── history.c    — history ring buffer (add, get, print)
└── utils.c      — sh_error, sh_strdup, tilde expansion, PATH search, cloexec
```

### Data flow

```
raw input string
      │
      ▼
  lexer.c  →  Token[]
      │
      ▼
  parser.c →  Pipeline → Pipeline → ...
                │
                └── Command → Command → ...  (pipeline stages)
                      └── Redirection list
      │
      ▼
  executor.c
      ├── builtin?  → builtins.c (in-process, fd save/restore/flush)
      └── external? → fork() → signals_child() → apply_redirections()
                                               → execvp()
      │
      ▼
  jobs.c   (background tracking, fg/bg, waitpid reaping)
```

## Extension points

- **Tab completion**: intercept in `read_line()`, walk PATH + local files
- **Command substitution** `$(...)`: detect in lexer, fork+pipe+capture
- **Heredoc** `<<EOF`: extend lexer's multi-line state machine  
- **Aliases**: add a hash table in `Shell` struct, resolve in parser
- **Readline integration**: replace `read_line()` with `readline()`
