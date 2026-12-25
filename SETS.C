/* Backer: the sets, which are kept in BACKER.SET beside the program.
 * Copyright (c) 2026 Francis C Bullen. SPDX-License-Identifier: MIT (see LICENSE) */
#include "BACKER.H"

SET *sets[MAXSETS];
int nsets;
char why[200];

int complain(const char *text, const char *about)
{
    char b[130];
    sprintf(b, "%.120s", about ? about : "");
    sprintf(why, text, b);
    return 0;
}

void today_now(long *date, short *time)
{
    int y, m, d;
    long s = time_now();
    date_split(date_today(), &y, &m, &d);
    *date = y * 10000L + m * 100 + d;
    *time = (short)(s / 3600 * 100 + s / 60 % 60);
}

SET *set_named(const char *name)
{
    int i;
    for (i = 0; i < nsets; i++)
    {
        if (!stricmp(sets[i]->name, name))
        {
            return sets[i];
        }
    }
    return NULL;
}

/* four letters for its files, that no other one has */
static void find_code(SET *s)
{
    char b[8];
    int i, n = 0, k = 0;
    for (i = 0; s->name[i] && n < 4; i++)
    {
        if (isalnum((unsigned char)s->name[i]) && !(s->name[i] & 128))
        {
            s->code[n++] = toupper((unsigned char)s->name[i]);
        }
    }
    while (n < 4)
    {
        s->code[n++] = '_';
    }
    s->code[4] = 0;
    for (;;)
    {
        for (i = 0; i < nsets && (sets[i] == s || stricmp(sets[i]->code, s->code)); i++)
        {
        }
        if (i == nsets)
        {
            return;
        }
        sprintf(b, "%d", ++k);
        strcpy(s->code + 4 - strlen(b), b);
    }
}

SET *set_new(const char *name)
{
    SET *s;
    if (!*name || strlen(name) > NAMELEN || strchr(name, '|'))
    {
        complain(*name ? "%s can't be a name here." : "The set needs a name.", name);
        return NULL;
    }
    if (set_named(name) || nsets == MAXSETS)
    {
        complain(nsets == MAXSETS ? "There are 20 sets already, and that is the most." : "There is a set %s already.", name);
        return NULL;
    }
    s = calloc(1, sizeof(SET));
    if (!s)
    {
        complain("There is not enough memory.", NULL);
        return NULL;
    }
    strcpy(s->name, name);
    s->pack = 1;
    s->every = 10;
    s->keep = 3;
    s->days = 7;
    sets[nsets++] = s;
    find_code(s);
    return s;
}

void set_free(SET *s)
{
    int i;
    for (i = 0; i < nsets && sets[i] != s; i++)
    {
    }
    if (i < nsets)
    {
        memmove(&sets[i], &sets[i + 1], (--nsets - i) * sizeof *sets);
    }
    while (s->nfrom)
    {
        free(s->from[--s->nfrom]);
    }
    free(s);
}

int set_add_folder(SET *s, const char *path)
{
    char p[PATHLEN + 1];
    int i, n;
    sprintf(p, "%.200s", path);
    n = strlen(p);
    if (n && p[n - 1] != '\\')
    {
        strcat(p, "\\");
    }
    if (n < 2 || p[1] != ':')
    {
        return complain("%s is not a folder.", path);
    }
    for (i = 0; i < s->nfrom; i++)
    {
        if (!stricmp(s->from[i], p))
        {
            return 1;
        }
    }
    if (s->nfrom == MAXFROM)
    {
        return complain("A set has 8 folders at the most.", NULL);
    }
    s->from[s->nfrom] = strdup(p);
    if (!s->from[s->nfrom])
    {
        return complain("There is not enough memory.", NULL);
    }
    s->nfrom++;
    return 1;
}

long set_due(const SET *s)
{
    long last, left;
    if (!s->days)
    {
        return 10000;
    }
    if (!s->ndone)
    {
        return 0;
    }
    last = s->done[s->ndone - 1].date;
    left = date_make((int)(last / 10000), (int)(last / 100 % 100), (int)(last % 100)) + s->days - date_today();
    return left;
}

/* ---- the file:  S|name|code|to|skip|pack|every|keep|days   F|folder   B|number|full|volumes|bad|date|time|files|size ---- */

static char *file(char *b)
{
    static char p[140];
    if (!*p)
    {
        sprintf(p, "%c:", 'A' + Dgetdrv());
        Dgetpath(p + 2, 0);
        strcat(p, p[strlen(p) - 1] == '\\' ? "BACKER.SET" : "\\BACKER.SET");
    }
    return strcpy(b, p);
}

int sets_save(void)
{
    char b[400], p[140], *t = malloc(400L + nsets * (400L + MAXFROM * 260L + MAXDONE * 70L));
    long n = 0;
    int i, k, ok;
    if (!t)
    {
        return complain("There is not enough memory.", NULL);
    }
    n = sprintf(t, "BACKER 1\r\n");
    for (i = 0; i < nsets; i++)
    {
        SET *s = sets[i];
        n += sprintf(t + n, "S|%s|%s|%s|%s|%d|%d|%d|%d\r\n", s->name, s->code, s->to, s->skip, s->pack, s->every, s->keep, s->days);
        for (k = 0; k < s->nfrom; k++)
        {
            n += sprintf(t + n, "F|%s\r\n", s->from[k]);
        }
        for (k = 0; k < s->ndone; k++)
        {
            const DONE *d = &s->done[k];
            n += sprintf(b, "B|%d|%d|%d|%d|%ld|%d|%ld|%ld\r\n", d->number, d->full, d->volumes, d->bad, d->date, d->time, d->files, d->size);
            strcat(t, b);
        }
    }
    ok = file_write(file(p), t, n);
    free(t);
    return ok || complain("%s can't be written.", p);
}

void sets_load(void)
{
    char p[140], *t = file_read(file(p), NULL), *l, *next, *part[9];
    SET *s = NULL;
    int n;
    for (l = t; l && *l; l = next)
    {
        next = l + strcspn(l, "\r\n");
        while (*next == '\r' || *next == '\n')
        {
            *next++ = 0;
        }
        for (n = 0; n < 9 && l; n++)
        {
            part[n] = l;
            l = strchr(l, '|');
            if (l)
            {
                *l++ = 0;
            }
        }
        if (*part[0] == 'S' && n == 9)
        {
            s = set_new(part[1]);
            if (s)
            {
                sprintf(s->code, "%.4s", part[2]);
                sprintf(s->to, "%.139s", part[3]);
                sprintf(s->skip, "%.79s", part[4]);
                s->pack = atoi(part[5]);
                s->every = atoi(part[6]);
                s->keep = atoi(part[7]);
                s->days = atoi(part[8]);
            }
        }
        else if (*part[0] == 'F' && s && n > 1)
        {
            set_add_folder(s, part[1]);
        }
        else if (*part[0] == 'B' && s && n == 9 && s->ndone < MAXDONE)
        {
            DONE *d = &s->done[s->ndone++];
            d->number = atoi(part[1]);
            d->full = atoi(part[2]);
            d->volumes = atoi(part[3]);
            d->bad = atoi(part[4]);
            d->date = atol(part[5]);
            d->time = atoi(part[6]);
            d->files = atol(part[7]);
            d->size = atol(part[8]);
        }
    }
    free(t);
}

static int by_number(const void *a, const void *b)
{
    return ((const DONE *)a)->number - ((const DONE *)b)->number;
}

int set_adopt(const char *path)
{
    static SET found, other;
    SET *s;
    DONE d;
    FILEINFO *f;
    char p[PATHLEN + 20];
    int volume, n, i, k, fresh = 0;
    memset(&d, 0, sizeof d);
    if (!read_label(path, &found, &d, &volume))
    {
        return 0;
    }
    s = set_named(found.name);
    if (!s)
    {
        s = set_new(found.name);
        if (!s)
        {
            return 0;
        }
        fresh = 1;
    }
    sprintf(p, "%.*s", (int)(file_name(path) - path), path);
    if (!fresh && stricmp(s->to, p) && s->ndone)
    {
        return complain("There is a set %s already, whose backups are elsewhere. Give it another name first.", s->name);
    }
    strcpy(s->code, found.code);
    sprintf(s->to, "%.139s", p);
    s->ndone = 0;
    sprintf(p + strlen(p), "%s????.B01", s->code);
    n = folder_read(p, &f);                     /* all that belong to it */
    for (i = 0; i < n && s->ndone < MAXDONE; i++)
    {
        memset(&d, 0, sizeof d);
        sprintf(p, "%s%s", s->to, f[i].name);
        if (!f[i].folder && read_label(p, &other, &d, &volume) && !stricmp(other.code, s->code) && volume == 1)
        {
            d.size = f[i].size;
            for (k = 2; k < 100 && file_exists(volume_name(s, d.number, k, p)); k++)
            {
            }
            d.volumes = toupper((unsigned char)*s->to) <= 'B' ? 0 : k - 1;
            s->done[s->ndone++] = d;
        }
    }
    if (n >= 0)
    {
        free(f);
    }
    qsort(s->done, s->ndone, sizeof(DONE), by_number);
    *why = 0;
    return 1;
}
