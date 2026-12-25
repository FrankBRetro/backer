/* Backer: what is backed up, and where to.
 * Copyright (c) 2026 Francis C Bullen. SPDX-License-Identifier: MIT (see LICENSE) */
#include "BACKER.H"

static SET *set;                                /* NULL: a new one */
static char *from[MAXFROM];
static int nfrom;

static void show_from(int row)
{
    char *t = malloc(MAXFROM * (PATHLEN + 2L) + 1);
    int i;
    if (t)
    {
        *t = 0;
        for (i = 0; i < nfrom; i++)
        {
            strcat(strcat(t, i ? "\n" : ""), from[i]);
        }
        ctl_set_text(&setform_from, t);
        ctl_set(&setform_from, row);
        ctl_redraw(&setform_from);
        free(t);
    }
}

static void add_from(const char *path)
{
    char b[PATHLEN + 2];
    int i;
    sprintf(b, "%.200s", path);
    if (*b && b[strlen(b) - 1] != '\\')
    {
        strcat(b, "\\");
    }
    for (i = 0; i < nfrom; i++)
    {
        if (!stricmp(from[i], b))
        {
            return;
        }
    }
    if (nfrom == MAXFROM)
    {
        app_say("A set has 8 folders at the most.");
    }
    else if ((from[nfrom] = strdup(b)) != NULL)
    {
        show_from(nfrom++);
    }
}

/* the file selector gives a folder with or without a name behind it */
int choose_folder(char *path, const char *title)
{
    char p[140];
    sprintf(p, "%.130s", path);
    if (!file_pick(p, title, "*.*"))
    {
        return 0;
    }
    if (*file_name(p) && !file_is_folder(p))
    {
        *(char *)file_name(p) = 0;
    }
    if (*p && p[strlen(p) - 1] != '\\')
    {
        strcat(p, "\\");
    }
    strcpy(path, p);
    return *p != 0;
}

void on_from_add(FORM *f, CONTROL *c)
{
    static char p[PATHLEN];
    (void)f;
    (void)c;
    if (choose_folder(p, "Open the folder that shall be backed up"))
    {
        add_from(p);
    }
}

void on_from_away(FORM *f, CONTROL *c)
{
    int i = (int)ctl_value(&setform_from);
    (void)f;
    (void)c;
    if (i >= 0 && i < nfrom)
    {
        free(from[i]);
        memmove(&from[i], &from[i + 1], (--nfrom - i) * sizeof *from);
        show_from(i < nfrom ? i : nfrom - 1);
    }
}

void on_to_choose(FORM *f, CONTROL *c)
{
    char p[PATHLEN];
    (void)f;
    (void)c;
    sprintf(p, "%.130s", ctl_text(&setform_to));
    if (choose_folder(p, "Open the folder for the backups"))
    {
        ctl_set_text(&setform_to, p);
    }
}

void on_setform_drop(FORM *f, CONTROL *c)
{
    const char *s = drop_text();
    char p[PATHLEN + 1];
    (void)f;
    (void)c;
    while (*s)
    {
        int n = strcspn(s, "\n");
        if (n < PATHLEN)
        {
            sprintf(p, "%.*s", n, s);
            if (file_is_folder(p))
            {
                add_from(p);
            }
        }
        s += n;
        s += *s == '\n';
    }
}

static int number(CONTROL *c, int most)
{
    int n = atoi(ctl_text(c));
    return n < 0 ? 0 : n > most ? most : n;
}

void on_setform_ok(FORM *f, CONTROL *c)
{
    char name[NAMELEN + 1], to[140];
    SET *s = set, *other;
    int i;
    (void)c;
    sprintf(name, "%.24s", ctl_text(&setform_name));
    sprintf(to, "%.130s", ctl_text(&setform_to));
    if (*to && to[strlen(to) - 1] != '\\')
    {
        strcat(to, "\\");
    }
    if (!nfrom || !*to || to[1] != ':')
    {
        app_say(nfrom ? "Where shall the backups go? C:\\BACKUP\\ would be a folder, A:\\ disks." : "Which folders shall be backed up? Add... chooses one.");
        return;
    }
    for (i = 0; i < nfrom; i++)
    {
        if (!stricmp(from[i], to))
        {
            app_say("The backups can't go into the folder that is backed up. One inside of it is fine.");
            return;
        }
    }
    other = set_named(name);
    if (s && other != s && (other || !*name || strchr(name, '|')))
    {
        app_say(other ? "There is a set of this name already." : "The set needs a name.");
        return;
    }
    if (!s && (s = set_new(name)) == NULL)
    {
        app_say(why);
        return;
    }
    strcpy(s->name, name);
    if (stricmp(s->to, to) && s->ndone && !app_yes("The backups that are elsewhere stay there, and a full one comes next. Go on?"))
    {
        return;
    }
    if (stricmp(s->to, to))
    {
        s->ndone = 0;
        strcpy(s->to, to);
    }
    sprintf(s->skip, "%.79s", ctl_text(&setform_skip));
    s->pack = (short)ctl_value(&setform_pack);
    s->every = number(&setform_every, 999);
    s->keep = number(&setform_keep, 99);
    s->days = number(&setform_days, 999);
    while (s->nfrom)
    {
        free(s->from[--s->nfrom]);
    }
    for (i = 0; i < nfrom; i++)
    {
        set_add_folder(s, from[i]);
    }
    if (!sets_save())
    {
        app_say(why);
    }
    f->result = 1;
    form_close(f);
}

void set_edit(SET *s)
{
    char b[12];
    int i;
    set = s;
    while (nfrom)
    {
        free(from[--nfrom]);
    }
    for (i = 0; s && i < s->nfrom; i++)
    {
        if ((from[nfrom] = strdup(s->from[i])) != NULL)
        {
            nfrom++;
        }
    }
    form_title(&frm_setform, s ? "Set" : "New set");
    ctl_set_text(&setform_name, s ? s->name : "");
    ctl_set_text(&setform_to, s ? s->to : "");
    ctl_set_text(&setform_skip, s ? s->skip : "");
    ctl_set(&setform_pack, s ? s->pack : 1);
    sprintf(b, "%d", s ? s->every : 10);
    ctl_set_text(&setform_every, b);
    sprintf(b, "%d", s ? s->keep : 3);
    ctl_set_text(&setform_keep, b);
    sprintf(b, "%d", s ? s->days : 7);
    ctl_set_text(&setform_days, b);
    show_from(nfrom ? 0 : -1);
    ctl_focus(&setform_name);
    form_modal(&frm_setform);
    if (!s && nsets)                            /* the new one is the last */
    {
        show_sets();
        ctl_set(&main_sets, nsets - 1);
    }
    show_sets();
}
