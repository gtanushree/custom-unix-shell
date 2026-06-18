#include "shell.h"

void jobs_init(void) {
    memset(shell.jobs, 0, sizeof(shell.jobs));
    shell.job_count  = 0;
    shell.next_job_id = 1;
}

/* ── Add a new job ─────────────────────────────────────────── */
Job *job_add(pid_t pgid, const char *cmdline, JobState state) {
    if (shell.job_count >= MAX_JOBS) {
        sh_error("jobs: table full");
        return NULL;
    }
    Job *j = &shell.jobs[shell.job_count++];
    j->id       = shell.next_job_id++;
    j->pgid     = pgid;
    j->state    = state;
    j->notified = 0;
    strncpy(j->cmdline, cmdline, MAX_INPUT - 1);
    return j;
}

/* ── Remove job by id (compact the array) ──────────────────── */
void job_remove(int id) {
    for (int i = 0; i < shell.job_count; i++) {
        if (shell.jobs[i].id == id) {
            memmove(&shell.jobs[i], &shell.jobs[i+1],
                    sizeof(Job) * (shell.job_count - i - 1));
            shell.job_count--;
            return;
        }
    }
}

Job *job_find_by_id(int id) {
    for (int i = 0; i < shell.job_count; i++)
        if (shell.jobs[i].id == id) return &shell.jobs[i];
    return NULL;
}

Job *job_find_by_pgid(pid_t pgid) {
    for (int i = 0; i < shell.job_count; i++)
        if (shell.jobs[i].pgid == pgid) return &shell.jobs[i];
    return NULL;
}

/* ── Non-blocking reap of all background jobs ──────────────── */
void jobs_update(void) {
    int status;
    pid_t pid;

    while ((pid = waitpid(-1, &status, WNOHANG | WUNTRACED | WCONTINUED)) > 0) {
        /* find which job this pid belongs to */
        Job *j = NULL;
        for (int i = 0; i < shell.job_count; i++) {
            /* try: the pid itself is the pgid (single-process job) */
            if (shell.jobs[i].pgid == pid || shell.jobs[i].pgid == getpgid(pid)) {
                j = &shell.jobs[i];
                break;
            }
        }
        if (!j) continue;

        if (WIFEXITED(status) || WIFSIGNALED(status)) {
            j->state    = JOB_DONE;
            j->notified = 0;
        } else if (WIFSTOPPED(status)) {
            j->state    = JOB_STOPPED;
            j->notified = 0;
        } else if (WIFCONTINUED(status)) {
            j->state    = JOB_RUNNING;
        }
    }

    /* print and remove completed jobs */
    for (int i = 0; i < shell.job_count; ) {
        if (shell.jobs[i].state == JOB_DONE && !shell.jobs[i].notified) {
            printf("[%d]+ Done\t\t%s\n", shell.jobs[i].id, shell.jobs[i].cmdline);
            job_remove(shell.jobs[i].id);
            /* don't increment i — array shifted */
        } else {
            i++;
        }
    }
}

/* ── Print all active jobs ─────────────────────────────────── */
void jobs_print_all(void) {
    for (int i = 0; i < shell.job_count; i++) {
        Job *j = &shell.jobs[i];
        const char *state_str = (j->state == JOB_RUNNING)  ? "Running"  :
                                (j->state == JOB_STOPPED)   ? "Stopped"  : "Done";
        char mark = (i == shell.job_count - 1) ? '+' : '-';
        printf("[%d]%c %s\t\t%s%s\n",
               j->id, mark, state_str, j->cmdline,
               j->state == JOB_RUNNING ? " &" : "");
    }
}

/* ── Bring job to foreground ───────────────────────────────── */
void job_put_foreground(Job *j, int cont) {
    /* give terminal to job's process group */
    if (shell.interactive) tcsetpgrp(STDIN_FILENO, j->pgid);

    if (cont) kill(-j->pgid, SIGCONT);

    int status;
    pid_t pid;
    j->state = JOB_RUNNING;

    while ((pid = waitpid(-j->pgid, &status, WUNTRACED)) > 0) {
        if (WIFSTOPPED(status)) {
            j->state = JOB_STOPPED;
            printf("\n[%d]+ Stopped\t%s\n", j->id, j->cmdline);
            break;
        }
        if (WIFEXITED(status) || WIFSIGNALED(status)) {
            j->state = JOB_DONE;
            break;
        }
    }

    if (j->state == JOB_DONE) job_remove(j->id);

    /* reclaim terminal */
    if (shell.interactive) tcsetpgrp(STDIN_FILENO, shell.shell_pgid);

    if (WIFEXITED(status))        shell.last_status = WEXITSTATUS(status);
    else if (WIFSIGNALED(status)) shell.last_status = 128 + WTERMSIG(status);
}

/* ── Resume job in background ──────────────────────────────── */
void job_put_background(Job *j, int cont) {
    if (cont) kill(-j->pgid, SIGCONT);
    j->state = JOB_RUNNING;
}
