#include "shell.h"

void history_add(const char *line) {
    if (!line || !*line) return;

    /* avoid consecutive duplicates */
    if (shell.hist_count > 0) {
        const char *prev = shell.history[shell.hist_count - 1].line;
        if (prev && strcmp(prev, line) == 0) return;
    }

    if (shell.hist_count >= MAX_HISTORY) {
        /* evict oldest entry */
        free(shell.history[0].line);
        memmove(&shell.history[0], &shell.history[1],
                sizeof(HistEntry) * (MAX_HISTORY - 1));
        shell.hist_count--;
    }

    HistEntry *e = &shell.history[shell.hist_count++];
    e->line  = sh_strdup(line);
    e->index = ++shell.hist_index;
}

void history_print(void) {
    for (int i = 0; i < shell.hist_count; i++)
        printf("%5d  %s\n", shell.history[i].index, shell.history[i].line);
}

/* Returns line at position n (1-based absolute index), or NULL */
char *history_get(int n) {
    for (int i = 0; i < shell.hist_count; i++)
        if (shell.history[i].index == n) return shell.history[i].line;
    return NULL;
}
