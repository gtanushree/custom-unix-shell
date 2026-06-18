#include "shell.h"

/* ── Internal parser state ─────────────────────────────────── */
typedef struct {
    Token *tokens;
    int    count;
    int    pos;
} Parser;

static Token *peek(Parser *p) {
    return &p->tokens[p->pos];
}
static Token *advance(Parser *p) {
    Token *t = &p->tokens[p->pos];
    if (t->type != TOK_EOF) p->pos++;
    return t;
}

/* ── Allocators ────────────────────────────────────────────── */
static Command *new_command(void) {
    Command *c = calloc(1, sizeof(Command));
    c->argv    = calloc(MAX_ARGS, sizeof(char *));
    return c;
}

static void free_command(Command *c) {
    if (!c) return;
    for (int i = 0; i < c->argc; i++) free(c->argv[i]);
    free(c->argv);
    Redirection *r = c->redirs;
    while (r) {
        Redirection *next = r->next;
        free(r->target);
        free(r);
        r = next;
    }
    free_command(c->next);
    free(c);
}

void parser_free_pipeline(Pipeline *p) {
    while (p) {
        Pipeline *next = p->next;
        free_command(p->cmds);
        free(p);
        p = next;
    }
}

/* ── Is this token a pipeline terminator? ──────────────────── */
static int is_terminator(TokenType t) __attribute__((unused));
static int is_terminator(TokenType t) {
    return t == TOK_SEMICOLON || t == TOK_AND || t == TOK_OR
        || t == TOK_BG       || t == TOK_EOF;
}

/* ── Parse one redirection ─────────────────────────────────── */
static Redirection *parse_redirection(Parser *p, TokenType rtype) {
    Token *target = peek(p);
    if (target->type != TOK_WORD) {
        sh_error("parse: expected filename after redirection");
        return NULL;
    }
    advance(p);

    Redirection *r = calloc(1, sizeof(Redirection));
    r->type   = rtype;
    r->target = sh_strdup(target->value);
    return r;
}

/* ── Parse one pipeline (cmd | cmd | …) ────────────────────── */
static Pipeline *parse_pipeline(Parser *p) {
    Pipeline *pl   = calloc(1, sizeof(Pipeline));
    Command  *head = NULL, *tail = NULL;

    while (1) {
        /* skip leading semicolons */
        while (peek(p)->type == TOK_SEMICOLON) advance(p);
        if (peek(p)->type == TOK_EOF) break;

        Command *cmd = new_command();

        /* collect words and redirections for this stage */
        while (1) {
            Token *t = peek(p);

            if (t->type == TOK_WORD) {
                advance(p);
                cmd->argv[cmd->argc++] = sh_strdup(t->value);
            } else if (t->type == TOK_REDIR_IN  || t->type == TOK_REDIR_OUT  ||
                       t->type == TOK_REDIR_APPEND || t->type == TOK_REDIR_ERR ||
                       t->type == TOK_REDIR_ERR_APP || t->type == TOK_REDIR_BOTH) {
                TokenType rt = t->type;
                advance(p);
                Redirection *r = parse_redirection(p, rt);
                if (r) {
                    /* append to redirection list */
                    r->next    = cmd->redirs;
                    cmd->redirs = r;
                }
            } else {
                break;  /* pipe, bg, &&, ||, ;, EOF */
            }
        }

        /* attach command to pipeline */
        if (!head) head = tail = cmd;
        else       { tail->next = cmd; tail = cmd; }

        /* continue pipeline? */
        if (peek(p)->type == TOK_PIPE) {
            advance(p);  /* consume | */
        } else {
            break;
        }
    }

    pl->cmds = head;

    /* consume pipeline terminator */
    Token *term = peek(p);
    if (term->type == TOK_BG) {
        pl->background = 1;
        pl->connector  = 0;
        advance(p);
    } else if (term->type == TOK_AND || term->type == TOK_OR ||
               term->type == TOK_SEMICOLON) {
        pl->connector = term->type;
        advance(p);
    }

    return pl;
}

/* ── Public: parse full input into Pipeline list ───────────── */
Pipeline *parser_parse(Token *tokens, int count) {
    Parser    p   = { tokens, count, 0 };
    Pipeline *head = NULL, *tail = NULL;

    while (peek(&p)->type != TOK_EOF) {
        /* skip bare semicolons at top level */
        if (peek(&p)->type == TOK_SEMICOLON) { advance(&p); continue; }

        Pipeline *pl = parse_pipeline(&p);
        if (!pl->cmds) { free(pl); break; }

        if (!head) head = tail = pl;
        else       { tail->next = pl; tail = pl; }
    }

    return head;
}
