/* Backer: the window with the sets, and the work while it goes on.
 * Copyright (c) 2026 Francis C Bullen. SPDX-License-Identifier: MIT (see LICENSE) */
#include "BACKER.H"
#include <strex.h>

int working, percent;
char last_notes[1000];
static volatile int stop;
static int notes, quitting;
static void *held;                              /* a script that waits for the end */
static struct { SET *s; LIST *l; int full, how, due; char to[PATHLEN + 1]; } job;

static void say(const char *s)
{
    ctl_set_text(&main_line, s);
}

/* ---- the lists ---- */

static void show_done(void)
{
    SET *s = set_now();
    char b[120];
    int i;
    table_clear(&main_done);
    for (i = s ? s->ndone - 1 : -1; i >= 0; i--)
    {
        const DONE *d = &s->done[i];
        sprintf(b, "%d\t%04ld-%02ld-%02ld %02d:%02d\t%s\t%ld\t%ld K\t%d\t%d", d->number, d->date / 10000, d->date / 100 % 100, d->date % 100, d->time / 100, d->time % 100,
                d->full ? "Full" : "Changes", d->files, (d->size + 1023) >> 10, d->volumes, d->bad);
        table_add(&main_done, b, d->bad ? RED : BLACK, d->number);
    }
    if (s && s->ndone)
    {
        ctl_set(&main_done, 0);
    }
    ctl_redraw(&main_done);
}

static void buttons(void)
{
    SET *s = set_now();
    int free_ = !working;
    toolbar_enable(&main_bar, 0, s && free_);
    toolbar_enable(&main_bar, 1, s && s->ndone && free_);
    toolbar_enable(&main_bar, 2, s && s->ndone && free_);
    toolbar_enable(&main_bar, 3, working);
    toolbar_enable(&main_bar, 5, free_);
    toolbar_enable(&main_bar, 6, s && free_);
    toolbar_enable(&main_bar, 7, s && free_);
    menu_enable(&menu_m_backup, s && free_);
    menu_enable(&menu_m_full, s && free_);
    menu_enable(&menu_m_due, nsets && free_);
    menu_enable(&menu_m_check, s && s->ndone && free_);
    menu_enable(&menu_m_restore, s && s->ndone && free_);
    menu_enable(&menu_m_stop, working);
    menu_enable(&menu_m_new, free_);
    menu_enable(&menu_m_change, s && free_);
    menu_enable(&menu_m_delete, s && free_);
    menu_enable(&menu_m_adopt, free_);
    menu_enable(&menu_m_notes, *last_notes);
}

SET *set_now(void)
{
    long row = ctl_value(&main_sets);
    return row < 0 || row >= table_rows(&main_sets) ? NULL : sets[table_tag(&main_sets, (int)row)];
}

void show_sets(void)
{
    SET *was = set_now();
    char b[260], when[24], due[24];
    int i, row = 0;
    table_clear(&main_sets);
    for (i = 0; i < nsets; i++)
    {
        SET *s = sets[i];
        long left = set_due(s);
        const DONE *d = s->ndone ? &s->done[s->ndone - 1] : NULL;
        strcpy(when, "never");
        if (d)
        {
            sprintf(when, "%04ld-%02ld-%02ld %02d:%02d", d->date / 10000, d->date / 100 % 100, d->date % 100, d->time / 100, d->time % 100);
        }
        sprintf(due, left == 10000 ? "-" : left <= 0 ? "now" : left == 1 ? "tomorrow" : "in %ld days", left);
        sprintf(b, "%s\t%s\t%s\t%s", s->name, when, due, s->to);
        table_add(&main_sets, b, left <= 0 ? RED : BLACK, i);
        row = s == was ? i : row;
    }
    ctl_set(&main_sets, nsets ? row : -1);
    ctl_redraw(&main_sets);
    show_done();
    buttons();
    if (!nsets)
    {
        say("Set > New... tells Backer which folders to back up, and where to.");
    }
}

/* ---- the work, called back from BACKUP.C ---- */

/* It is done by a thread where there are any (see work.h): so nothing here may use the window but show_step, finished and the question */
static WORK task;
static char line[120];                          /* what is worked on, for show_step */
static thr_mutex line_lock;
static struct { char text[260]; int ok; long n; } result;

static int step(const char *what, long done, long all)
{
    static const char *const words[] = { "", "Backing up", "Checking", "Bringing back" };
    int p = all ? (int)((double)done * 100 / all) : 0, n = strlen(what), much = n > 44;
    thr_lock(&line_lock);
    sprintf(line, "%s: %s%s", all ? words[working] : "Looking", much ? "..." : "", much ? what + n - 44 : what);
    thr_unlock(&line_lock);
    return work_report(&task, p > 100 ? 100 : p) && !stop;
}

static void show_step(WORK *w)
{
    char b[120];
    if (percent != w->percent)
    {
        percent = w->percent;
        ctl_set(&main_how, percent);
        ctl_redraw(&main_how);
    }
    thr_lock(&line_lock);
    strcpy(b, line);
    thr_unlock(&line_lock);
    say(b);
}

static long next_volume(void *question)
{
    return app_yes(question);
}

static int volume(const char *name, int number, int wrong)
{
    char b[200];
    sprintf(b, "%sPut in disk %d of the backup, for %s, and choose Yes. No stops.", wrong ? "That is not the right one, or it is full. " : "", number, name);
    return (int)work_call(&task, next_volume, b);
}

static long tell_others(void *folder)
{
    share_changed(folder);
    return 0;
}

static void new_in(const char *folder)
{
    work_call(&task, tell_others, (void *)folder);
}

static void note(const char *what, const char *path)
{
    int n = strlen(last_notes);
    notes++;
    if (n < (int)sizeof last_notes - 200)
    {
        sprintf(last_notes + n, "%s%s: %.140s", n ? "\n" : "", what, path);
    }
}

static int running;

static long all_of_it(WORK *w)
{
    char *b = result.text;
    int ok = 0;
    long n = 0;
    (void)w;
    if (working == 1)
    {
        SET *s = job.s;
        for (;;)
        {
            ok = backup_run(s, job.full);
            if (ok == 1)
            {
                const DONE *d = &s->done[s->ndone - 1];
                sprintf(b, "%s: %ld files, %ld K.", s->name, d->files, (d->size + 1023) >> 10);
                n = d->files;
                if (!sets_save())
                {
                    ok = 0;
                }
            }
            else
            {
                sprintf(b, "%.24s: %.200s", s->name, why);
            }
            if (!job.due || !ok || stop)
            {
                break;
            }
            for (s = NULL, n = 0; n < nsets; n++)
            {
                if (set_due(sets[n]) <= 0 && sets[n] != job.s)
                {
                    s = sets[n];
                }
            }
            if (!s || s == job.s)
            {
                break;
            }
            job.s = s;
        }
    }
    else if (working == 2)
    {
        n = backup_check(job.s, job.how);
        ok = n >= 0;
        if (ok)
        {
            sprintf(b, notes ? "%s: %ld files are fine, but others are not." : "%s: all %ld files are fine.", job.s->name, n);
        }
        else
        {
            sprintf(b, "%.24s: %.200s", job.s->name, why);
        }
    }
    else
    {
        n = backup_restore(job.s, job.l, job.to, job.how);
        ok = n >= 0;
        sprintf(b, n == 1 ? "One file was brought back." : "%ld files were brought back.", n);
        if (!ok)
        {
            strcpy(b, why);
        }
    }
    result.ok = ok;
    result.n = n;
    return ok;
}

static void finished(WORK *w)
{
    char *b = result.text;
    int ok = result.ok, was = working;
    long n = result.n;
    quitting |= w->stop;                        /* nobody but the end of the program stops it that way */
    working = 0;
    running = 0;
    if (was == 3)
    {
        restore_close();
    }
    percent = ok ? 100 : 0;
    ctl_set(&main_how, percent);
    show_sets();
    if (notes)
    {
        sprintf(b + strlen(b), notes == 1 ? " One problem: File > What went wrong." : " %d problems: File > What went wrong.", notes);
    }
    say(b);
    ctl_redraw(&main_how);
    if (held)
    {
        void *h = held;
        char w[16];
        held = NULL;
        sprintf(w, "%ld", ok == 2 ? 0L : n);
        if (!ok)
        {
            strex_fail(why);
        }
        strex_answer(h, ok ? STREX_OK : STREX_FAILED, w);
    }
    else if (!ok && !quitting)
    {
        app_say(why);
    }
    if (quitting)
    {
        app_quit();
    }
}

static void run(FORM *f, CONTROL *c)
{
    (void)f;
    (void)c;
    if (running)
    {
        return;
    }
    app_every(0, NULL);
    running = 1;
    stop = notes = 0;
    *last_notes = 0;
    *line = 0;
    work_start(&task, all_of_it, show_step, finished, NULL);
}

/* the routine that asked for it ends first */
static void begin(int what)
{
    working = what;
    percent = 0;
    buttons();
    app_every(20, run);
}

void begin_backup(SET *s, int full)
{
    job.s = s;
    job.full = full;
    job.due = 0;
    begin(1);
}

void begin_check_number(SET *s, int number)
{
    job.s = s;
    job.how = number;
    begin(2);
}

void begin_check(SET *s)
{
    long row = ctl_value(&main_done);
    begin_check_number(s, row >= 0 ? (int)table_tag(&main_done, (int)row) : s->done[s->ndone - 1].number);
}

void begin_restore(SET *s, LIST *l, const char *to, int how)
{
    job.s = s;
    job.l = l;
    job.how = how;
    sprintf(job.to, "%.200s", to);
    if (*job.to && job.to[strlen(job.to) - 1] != '\\')
    {
        strcat(job.to, "\\");
    }
    begin(3);
}

void later_answer(void *h)
{
    held = h;
}

/* ---- buttons and menus ---- */

void on_sets(FORM *f, CONTROL *c)
{
    (void)f;
    (void)c;
    show_done();
    buttons();
}

void on_sets_open(FORM *f, CONTROL *c)
{
    m_change(f, c);
}

void on_done_open(FORM *f, CONTROL *c)
{
    m_restore(f, c);
}

void on_bar(FORM *f, CONTROL *c)
{
    static const HANDLER does[] = { m_backup, m_restore, m_check, m_stop, NULL, m_new, m_change, m_delete };
    int i = (int)ctl_value(c);
    if (i >= 0 && i < 8 && does[i])
    {
        does[i](f, c);
    }
}

void m_backup(FORM *f, CONTROL *c)
{
    SET *s = set_now();
    (void)f;
    (void)c;
    if (s && !working)
    {
        begin_backup(s, 0);
    }
}

void m_full(FORM *f, CONTROL *c)
{
    SET *s = set_now();
    (void)f;
    (void)c;
    if (s && !working)
    {
        begin_backup(s, 1);
    }
}

void m_due(FORM *f, CONTROL *c)
{
    int i;
    (void)f;
    (void)c;
    for (i = 0; i < nsets && !working; i++)
    {
        if (set_due(sets[i]) <= 0)
        {
            begin_backup(sets[i], 0);
            job.due = 1;
            return;
        }
    }
    say("No backup is due.");
}

void m_check(FORM *f, CONTROL *c)
{
    SET *s = set_now();
    (void)f;
    (void)c;
    if (s && s->ndone && !working)
    {
        begin_check(s);
    }
}

void m_restore(FORM *f, CONTROL *c)
{
    SET *s = set_now();
    long row = ctl_value(&main_done);
    (void)f;
    (void)c;
    if (s && s->ndone && !working)
    {
        restore_show(s, row >= 0 ? (int)table_tag(&main_done, (int)row) : s->done[s->ndone - 1].number);
    }
}

void m_stop(FORM *f, CONTROL *c)
{
    (void)f;
    (void)c;
    stop = 1;
}

void m_new(FORM *f, CONTROL *c)
{
    (void)f;
    (void)c;
    set_edit(NULL);
}

void m_change(FORM *f, CONTROL *c)
{
    (void)f;
    (void)c;
    if (set_now() && !working)
    {
        set_edit(set_now());
    }
}

void m_delete(FORM *f, CONTROL *c)
{
    SET *s = set_now();
    char b[200];
    (void)f;
    (void)c;
    if (!s || working)
    {
        return;
    }
    sprintf(b, "Forget the set %s? Its backups in %.60s stay, and File > Look into a backup finds them again.", s->name, s->to);
    if (app_yes(b))
    {
        restore_close();
        ctl_set(&main_sets, -1);
        set_free(s);
        if (!sets_save())
        {
            app_say(why);
        }
        show_sets();
    }
}

void m_notes(FORM *f, CONTROL *c)
{
    char b[300];
    (void)f;
    (void)c;
    sprintf(b, "%.240s", last_notes);           /* an alert has no more room; the port gives all */
    app_say(b);
}

static void adopt(const char *path)
{
    if (!set_adopt(path))
    {
        app_say(why);
        return;
    }
    sets_save();
    show_sets();
}

void m_adopt(FORM *f, CONTROL *c)
{
    static char p[140];
    (void)f;
    (void)c;
    if (file_pick(p, "A backup, also from another computer", "*.B01") && *file_name(p))
    {
        adopt(p);
    }
}

void on_drop(FORM *f, CONTROL *c)
{
    char p[PATHLEN + 1];
    const char *s = drop_text();
    (void)f;
    (void)c;
    if (*drop_kind() != '.' && !working)
    {
        sprintf(p, "%.*s", (int)strcspn(s, "\n") > PATHLEN ? PATHLEN : (int)strcspn(s, "\n"), s);
        if (!file_is_folder(p))
        {
            adopt(p);
        }
        else if (set_now())                     /* one more folder for this set */
        {
            if (set_add_folder(set_now(), p) && sets_save())
            {
                sprintf(p, "%s has %d folders now.", set_now()->name, set_now()->nfrom);
                say(p);
            }
            else
            {
                app_say(why);
            }
        }
    }
}

void m_quit(FORM *f, CONTROL *c)
{
    (void)f;
    (void)c;
    if (working)
    {
        if (app_yes("Stop the work, and quit?"))
        {
            stop = quitting = 1;
        }
        return;
    }
    app_quit();
}

void on_main_close(FORM *f, CONTROL *c)
{
    m_quit(f, c);
}

void on_main_done(FORM *f, CONTROL *c)
{
    (void)f;
    (void)c;
    stop = 1;
}

/* ---- the start ---- */

static void given(const char *path)
{
    adopt(path);
}

void start(void)
{
    int i, n = 0;
    char b[60];
    work_step = step;
    work_volume = volume;
    work_note = note;
    work_shown = new_in;
    sets_load();
    form_show(&frm_main);
    show_sets();
    for (i = 0; i < nsets; i++)
    {
        n += set_due(sets[i]) <= 0;
    }
    if (n)
    {
        sprintf(b, n == 1 ? "One backup is due." : "%d backups are due: Backup > All that are due.", n);
        say(b);
    }
    share_files(given);
    port_open();
}
