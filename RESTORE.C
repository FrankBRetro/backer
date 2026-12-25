/* Backer: which files are brought back.
 * Copyright (c) 2026 Francis C Bullen. SPDX-License-Identifier: MIT (see LICENSE) */
#include "BACKER.H"

static SET *set;
static LIST list;
static char folder[PATHLEN];

static void show_files(void)
{
    char b[PATHLEN + 60], d[14], t[14], look[30];
    long i, size = 0, n = 0;
    sprintf(look, "%.26s", ctl_text(&restore_look));
    for (i = 0; look[i]; i++)
    {
        look[i] = toupper((unsigned char)look[i]);
    }
    table_clear(&restore_files);
    for (i = 0; i < list.n; i++)
    {
        const ENTRY *e = &list.e[i];
        FILEINFO f;
        sprintf(b, "%.240s", e->path);
        if (*look)
        {
            char *q;
            for (q = b; *q; q++)
            {
                *q = toupper((unsigned char)*q);
            }
            if (!strstr(b, look))
            {
                continue;
            }
        }
        memset(&f, 0, sizeof f);
        f.date = e->date;
        f.time = e->time;
        sprintf(b, "%.200s\t%ld\t%s %s\t%d", e->path, e->size, file_date(&f, d), file_time(&f, t), e->number);
        if (table_add(&restore_files, b, BLACK, i) < 0)
        {
            app_say("There is not enough memory to show all of them. Type a part of the name.");
            break;
        }
        n++;
        size += (e->size + 1023) >> 10;
    }
    ctl_redraw(&restore_files);
    sprintf(b, "%ld files, %ld K. Shift chooses several.", n, size);
    ctl_set_text(&restore_line, b);
}

static int load(int number)
{
    int ok;
    list_free(&list);
    graf_mouse(BUSYBEE, NULL);
    ok = backup_list(set, number, &list);
    graf_mouse(ARROW, NULL);
    if (!ok)
    {
        app_say(why);
        list_free(&list);
    }
    show_files();
    return ok;
}

void restore_show(SET *s, int number)
{
    char *b = malloc(MAXDONE * 40L + 1);
    long n = 0;
    int i, row = 0;
    set = s;
    if (!b)
    {
        return;
    }
    for (i = s->ndone - 1; i >= 0; i--)
    {
        const DONE *d = &s->done[i];
        n += sprintf(b + n, "%s%04ld-%02ld-%02ld %02d:%02d, %d", n ? "\n" : "", d->date / 10000, d->date / 100 % 100, d->date % 100, d->time / 100, d->time % 100, d->number);
        row = d->number == number ? s->ndone - 1 - i : row;
    }
    ctl_set_text(&restore_which, b);
    ctl_set(&restore_which, row);
    free(b);
    ctl_set_text(&restore_look, "");
    ctl_set(&restore_to, 0);
    ctl_set(&restore_older, 0);
    if (load(number))
    {
        form_show(&frm_restore);
    }
}

void restore_close(void)
{
    if (frm_restore.win)
    {
        form_close(&frm_restore);
    }
    table_clear(&restore_files);
    list_free(&list);
}

void on_which(FORM *f, CONTROL *c)
{
    (void)f;
    load(set->done[set->ndone - 1 - (int)ctl_value(c)].number);
}

void on_restore_look(FORM *f, CONTROL *c)
{
    (void)f;
    (void)c;
    show_files();
}

void on_to(FORM *f, CONTROL *c)
{
    char b[PATHLEN + 30];
    (void)f;
    if (ctl_value(c) == 1)
    {
        if (choose_folder(folder, "Open the folder where they shall go"))
        {
            sprintf(b, "Where they were\n%.200s", folder);
            ctl_set_text(c, b);
            ctl_set(c, 1);
        }
        else
        {
            ctl_set_text(c, "Where they were\nAnother folder...");
            ctl_set(c, 0);
        }
    }
}

void on_all(FORM *f, CONTROL *c)
{
    (void)f;
    (void)c;
    table_pick(&restore_files, -1, 1);
    ctl_redraw(&restore_files);
}

void on_go(FORM *f, CONTROL *c)
{
    long i, n = 0;
    char b[120];
    (void)f;
    (void)c;
    if (working)
    {
        return;
    }
    for (i = 0; i < list.n; i++)
    {
        list.e[i].picked = 0;
    }
    for (i = table_picked(&restore_files, -1); i >= 0; i = table_picked(&restore_files, (int)i))
    {
        list.e[table_tag(&restore_files, (int)i)].picked = 1;
        n++;
    }
    if (!n)
    {
        app_say("Choose the files first.");
        return;
    }
    sprintf(b, n == 1 ? "Replace the file that is there now?" : "Replace %ld files that are there now, if they are?", n);
    if (!ctl_value(&restore_to) && !ctl_value(&restore_older) && !app_yes(b))
    {
        return;
    }
    begin_restore(set, &list, ctl_value(&restore_to) ? folder : "", (int)ctl_value(&restore_older));
}

void on_restore_done(FORM *f, CONTROL *c)
{
    on_restore_close(f, c);
}

void on_restore_close(FORM *f, CONTROL *c)
{
    (void)f;
    (void)c;
    if (!working)
    {
        restore_close();
    }
}
