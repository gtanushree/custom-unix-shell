#include "shell.h"
#include <stdarg.h>

/* ── helpers ───────────────────────────────────────────────── */
static Token *tok_append(Token *arr, int *count, TokenType type, const char *val) {
    arr = realloc(arr, sizeof(Token) * (*count + 1));
    if (!arr) { perror("realloc"); exit(1); }
    arr[*count].type  = type;
    arr[*count].value = val ? sh_strdup(val) : NULL;
    (*count)++;
    return arr;
}

/* Read a single- or double-quoted string; caller points at opening quote.
   Returns newly allocated string content (without quotes), advances *p.
   Double quotes: only \\ and \" are escape sequences; \n etc kept verbatim
   so that `echo -e "a\nb"` passes the literal two-char sequence to echo. */
static char *read_quoted(const char **p) {
    char  delim = **p;
    char  buf[MAX_INPUT];
    int   i = 0;
    (*p)++;                        /* skip opening quote */

    while (**p && **p != delim) {
        if (**p == '\\' && delim == '"') {
            char next = *(*p + 1);
            if (next == '\\' || next == '"' || next == '$' || next == '`') {
                (*p)++;            /* consume backslash */
                buf[i++] = *(*p)++;
            } else {
                /* keep backslash literally (e.g. \n \t for echo -e) */
                buf[i++] = *(*p)++;
            }
        } else {
            buf[i++] = *(*p)++;
        }
    }
    if (**p == delim) (*p)++;      /* skip closing quote */
    buf[i] = '\0';
    return sh_strdup(buf);
}

/* Read an unquoted word, handling backslash escapes and stopping at
   metacharacters.  Concatenates adjacent quoted/unquoted segments. */
static char *read_word(const char **p) {
    char buf[MAX_INPUT];
    int  i = 0;

    while (**p) {
        if (**p == '\'' || **p == '"') {
            char *seg = read_quoted(p);
            int   len = strlen(seg);
            memcpy(buf + i, seg, len);
            i  += len;
            free(seg);
        } else if (**p == '\\') {
            (*p)++;
            if (**p) buf[i++] = *(*p)++;
        } else if (strchr("|&;<>() \t\n", **p)) {
            break;
        } else {
            buf[i++] = *(*p)++;
        }
    }
    buf[i] = '\0';
    return sh_strdup(buf);
}

/* ── Public: tokenize ──────────────────────────────────────── */
Token *lexer_tokenize(const char *input, int *out_count) {
    Token      *tokens = NULL;
    int         count  = 0;
    const char *p      = input;

    while (*p) {
        /* skip whitespace */
        if (*p == ' ' || *p == '\t') { p++; continue; }

        /* comment */
        if (*p == '#') break;

        /* newline → treat as semicolon */
        if (*p == '\n') {
            tokens = tok_append(tokens, &count, TOK_SEMICOLON, ";");
            p++; continue;
        }

        /* two-char operators */
        if (p[0] == '&' && p[1] == '&') {
            tokens = tok_append(tokens, &count, TOK_AND, "&&"); p += 2; continue;
        }
        if (p[0] == '|' && p[1] == '|') {
            tokens = tok_append(tokens, &count, TOK_OR,  "||"); p += 2; continue;
        }
        if (p[0] == '>' && p[1] == '>') {
            tokens = tok_append(tokens, &count, TOK_REDIR_APPEND, ">>"); p += 2; continue;
        }
        if (p[0] == '2' && p[1] == '>' && p[2] == '>') {
            tokens = tok_append(tokens, &count, TOK_REDIR_ERR_APP, "2>>"); p += 3; continue;
        }
        if (p[0] == '2' && p[1] == '>') {
            tokens = tok_append(tokens, &count, TOK_REDIR_ERR, "2>"); p += 2; continue;
        }
        if (p[0] == '&' && p[1] == '>') {
            tokens = tok_append(tokens, &count, TOK_REDIR_BOTH, "&>"); p += 2; continue;
        }

        /* single-char operators */
        if (*p == '|') { tokens = tok_append(tokens, &count, TOK_PIPE,      "|"); p++; continue; }
        if (*p == '&') { tokens = tok_append(tokens, &count, TOK_BG,        "&"); p++; continue; }
        if (*p == ';') { tokens = tok_append(tokens, &count, TOK_SEMICOLON, ";"); p++; continue; }
        if (*p == '<') { tokens = tok_append(tokens, &count, TOK_REDIR_IN,  "<"); p++; continue; }
        if (*p == '>') { tokens = tok_append(tokens, &count, TOK_REDIR_OUT, ">"); p++; continue; }
        if (*p == '(') { tokens = tok_append(tokens, &count, TOK_LPAREN,    "("); p++; continue; }
        if (*p == ')') { tokens = tok_append(tokens, &count, TOK_RPAREN,    ")"); p++; continue; }

        /* word (handles quotes internally) */
        char *w = read_word(&p);
        tokens = tok_append(tokens, &count, TOK_WORD, w);
        free(w);
    }

    tokens     = tok_append(tokens, &count, TOK_EOF, NULL);
    *out_count = count;
    return tokens;
}

void lexer_free_tokens(Token *tokens, int count) {
    for (int i = 0; i < count; i++) free(tokens[i].value);
    free(tokens);
}
