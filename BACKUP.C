/* Backer: making backups, looking into them and bringing files back.
 *
 * A backup is one file, or several if it goes to disks: CODE0001.B01, CODE0001.B02... Each begins with a label of 128 letters:
 *     BACKER 1|name|code|number|volume|1 = full|yyyymmdd|hhmm|     filled with spaces, and a new line at the end
 * Behind the labels the files go on as if they were one. In them stand objects:
 *     'F' for a file, then the length of its path (2 bytes), the path, size (4), date (2) and time (2) as TOS has them, attributes (2)
 *         and pieces: length (2), length as it is stored (2), and that. If both are equal it is not packed. A length of 0 ends them. Then comes the CRC-32 of the file
 *     'C' for the list of all files as they were, also those that are in earlier backups: the same with an empty path; its text has path|size|date|time|attributes|number, a line each
 *     'E' the end, and 31 letters: the volume and the place where the 'C' stands
 * Numbers have their high byte first.
 * Copyright (c) 2026 Francis C Bullen. SPDX-License-Identifier: MIT (see LICENSE) */
#include "BACKER.H"

enum { PIECE = 16384, LABEL = 128, ROOM = 32768 };
int  (*work_step)(const char *what, long done, long all);
int  (*work_volume)(const char *name, int number, int wrong);
void (*work_shown)(const char *folder);
void (*work_note)(const char *what, const char *path);
static unsigned char *raw, *packed;             /* a piece as it is, and packed */
static unsigned long crc_table[256];
static long done_kb, all_kb, done_rest;

/* ---- packing: tokens as LZ4 has them. Four bits for letters that come, four for the length of what is repeated, and where that is ---- */

static short *table;                            /* where three letters were seen last: 1 more than the place */

static long put_length(unsigned char *out, long o, long n)
{
    for (n -= 15; n >= 255; n -= 255)
    {
        out[o++] = 255;
    }
    out[o++] = (unsigned char)n;
    return o;
}

long pack(const unsigned char *in, long n, unsigned char *out, long room)
{
    long i = 0, from = 0, o = 0, m, k;
    if (!table && (table = malloc(4096 * sizeof(short))) == NULL)
    {
        return 0;
    }
    memset(table, 0, 4096 * sizeof(short));
    while (i + 4 < n)
    {
        unsigned h = ((in[i] << 4) ^ (in[i + 1] << 2) ^ in[i + 2] ^ (in[i + 3] << 5)) & 4095;
        m = (unsigned short)table[h];
        table[h] = (short)(i + 1);
        if (m-- && in[m] == in[i] && in[m + 1] == in[i + 1] && in[m + 2] == in[i + 2] && in[m + 3] == in[i + 3])
        {
            long lits = i - from;
            for (k = 4; i + k < n && in[m + k] == in[i + k]; k++)
            {
            }
            if (o + lits + lits / 255 + k / 255 + 8 > room)
            {
                return 0;
            }
            out[o++] = (unsigned char)((lits < 15 ? lits : 15) << 4 | (k - 4 < 15 ? k - 4 : 15));
            if (lits >= 15)
            {
                o = put_length(out, o, lits);
            }
            memcpy(out + o, in + from, lits);
            o += lits;
            out[o++] = (unsigned char)((i - m) >> 8);
            out[o++] = (unsigned char)(i - m);
            if (k - 4 >= 15)
            {
                o = put_length(out, o, k - 4);
            }
            i += k;
            from = i;
        }
        else
        {
            i++;
        }
    }
    m = n - from;                               /* the rest are letters */
    if (o + m + m / 255 + 4 > room)
    {
        return 0;
    }
    out[o++] = (unsigned char)((m < 15 ? m : 15) << 4);
    if (m >= 15)
    {
        o = put_length(out, o, m);
    }
    memcpy(out + o, in + from, m);
    o += m;
    return o < n ? o : 0;
}

long unpack(const unsigned char *in, long n, unsigned char *out, long room)
{
    long i = 0, o = 0, k, at;
    while (i < n)
    {
        int t = in[i++];
        k = t >> 4;
        if (k == 15)
        {
            do
            {
                if (i >= n)
                {
                    return -1;
                }
                k += in[i];
            }
            while (in[i++] == 255);
        }
        if (i + k > n || o + k > room)
        {
            return -1;
        }
        memcpy(out + o, in + i, k);
        i += k;
        o += k;
        if (i == n)
        {
            return o;
        }
        if (i + 2 > n)
        {
            return -1;
        }
        at = o - ((long)in[i] << 8 | in[i + 1]);
        i += 2;
        k = t & 15;
        if (k == 15)
        {
            do
            {
                if (i >= n)
                {
                    return -1;
                }
                k += in[i];
            }
            while (in[i++] == 255);
        }
        k += 4;
        if (at < 0 || at >= o || o + k > room)
        {
            return -1;
        }
        while (k--)
        {
            out[o++] = out[at++];
        }
    }
    return o;
}

static unsigned long crc_of(unsigned long c, const unsigned char *b, long n)
{
    if (!crc_table[1])
    {
        int i, k;
        for (i = 0; i < 256; i++)
        {
            unsigned long v = i;
            for (k = 0; k < 8; k++)
            {
                v = v & 1 ? v >> 1 ^ 0xedb88320UL : v >> 1;
            }
            crc_table[i] = v;
        }
    }
    while (n--)
    {
        c = crc_table[(c ^ *b++) & 255] ^ c >> 8;
    }
    return c;
}

/* ---- the volumes ---- */

static struct
{
    SET *s;
    DONE d;
    int file, volume, last;                     /* file: -1 there is none open; last: how many volumes there are, when reading */
    long at, room, total;                       /* room: what still fits on this disk */
    unsigned char *b;                           /* a buffer; at is the place in the file behind it */
    long n, pos;                                /* what is in it, and where we are when reading */
    int bad;
} v = { NULL };

char *volume_name(const SET *s, int number, int volume, char *b)
{
    sprintf(b, "%s%s%04d.B%02d", s->to, s->code, number, volume);
    return b;
}

static int memory(void)
{
    raw = raw ? raw : malloc(PIECE);
    packed = packed ? packed : malloc(PIECE);
    v.b = v.b ? v.b : malloc(ROOM);
    return (raw && packed && v.b) || complain("There is not enough memory.", NULL);
}

static void no_memory(void)
{
    free(raw);
    free(packed);
    free(v.b);
    free(table);
    raw = packed = v.b = NULL;
    table = NULL;
}

static int changeable(const char *path)         /* disks that one can take out */
{
    return toupper((unsigned char)*path) <= 'B';
}

static long free_on(const char *path)
{
    long d[4];
    double f;
    if (Dfree(d, toupper((unsigned char)*path) - 'A' + 1))
    {
        return 0;
    }
    f = (double)d[0] * d[2] * d[3];
    return f > 2e9 ? 2000000000L : (long)f;
}

static int next_volume_out(void)
{
    char p[PATHLEN + 20], label[LABEL + 1], h[LABEL + 1];
    int n, asked = 0;
    v.volume++;
    if (v.volume > 99)
    {
        return complain("The backup needs more than 99 disks.", NULL);
    }
    volume_name(v.s, v.d.number, v.volume, p);
    for (;;)
    {
        if (v.volume > 1 && changeable(p) && !work_volume(file_name(p), v.volume, asked))
        {
            return complain("Stopped.", NULL);
        }
        asked = 1;
        v.room = free_on(p) - 2048;
        if (v.room < 20000)
        {
            if (changeable(p) && v.volume > 1)
            {
                continue;
            }
            return complain("There is no room left on the disk with %s.", v.s->to);
        }
        v.file = (int)Fcreate(p, 0);
        if (v.file >= 0)
        {
            break;
        }
        if (!changeable(p) || v.volume == 1)
        {
            v.file = -1;
            return complain("%s can't be written.", p);
        }
    }
    n = sprintf(h, "BACKER 1|%s|%s|%d|%d|%d|%ld|%d|", v.s->name, v.s->code, v.d.number, v.volume, v.d.full, v.d.date, v.d.time);
    memset(label, ' ', LABEL);
    memcpy(label, h, n);
    label[LABEL - 1] = '\n';
    if (Fwrite(v.file, LABEL, label) != LABEL)
    {
        return complain("%s can't be written.", p);
    }
    v.at = LABEL;
    v.room -= LABEL;
    return 1;
}

static int flush(void)
{
    long from = 0;
    while (from < v.n)
    {
        long n = v.n - from, w;
        n = n > v.room ? v.room : n;
        w = n > 0 ? Fwrite(v.file, n, v.b + from) : 0;
        if (w > 0)
        {
            from += w;
            v.at += w;
            v.room -= w;
            v.total += w;
        }
        if (from < v.n && w < n)                /* full, or worse */
        {
            v.room = 0;
        }
        if (from < v.n && v.room <= 0)
        {
            Fclose(v.file);
            v.file = -1;
            if (!changeable(v.s->to))
            {
                return complain("The disk with %s is full.", v.s->to);
            }
            if (!next_volume_out())
            {
                return 0;
            }
        }
    }
    v.n = 0;
    return 1;
}

static int out(const void *b, long n)
{
    const char *p = b;
    while (n)
    {
        long k = ROOM - v.n;
        k = k > n ? n : k;
        memcpy(v.b + v.n, p, k);
        v.n += k;
        p += k;
        n -= k;
        if (v.n == ROOM && !flush())
        {
            return 0;
        }
    }
    return 1;
}

static int out_number(unsigned long x, int bytes)
{
    unsigned char b[4];
    int i;
    for (i = bytes; i--; x >>= 8)
    {
        b[i] = (unsigned char)x;
    }
    return out(b, bytes);
}

int read_label(const char *path, SET *s, DONE *d, int *volume)
{
    char b[LABEL + 1], *p, *part[9];
    int f = (int)Fopen(path, 0), i;
    long n;
    if (f < 0)
    {
        return complain("%s can't be opened.", path);
    }
    n = Fread(f, LABEL, b);
    Fclose(f);
    b[LABEL] = 0;
    if (n != LABEL || strncmp(b, "BACKER 1|", 9))
    {
        return complain("%s is not a backup of Backer.", file_name(path));
    }
    for (p = b, i = 0; i < 9 && p; i++)
    {
        part[i] = p;
        p = strchr(p, '|');
        if (p)
        {
            *p++ = 0;
        }
    }
    if (i < 9 || strlen(part[1]) > NAMELEN || strlen(part[2]) > 4)
    {
        return complain("%s has a broken label.", file_name(path));
    }
    strcpy(s->name, part[1]);
    strcpy(s->code, part[2]);
    d->number = atoi(part[3]);
    *volume = atoi(part[4]);
    d->full = atoi(part[5]);
    d->date = atol(part[6]);
    d->time = atoi(part[7]);
    return 1;
}

static int open_volume(int volume, long at)
{
    char p[PATHLEN + 20];
    static SET s;
    DONE d;
    int n, wrong = 0;
    if (v.file >= 0)
    {
        Fclose(v.file);
        v.file = -1;
    }
    v.volume = volume;
    v.n = v.pos = 0;
    volume_name(v.s, v.d.number, volume, p);
    while (!read_label(p, &s, &d, &n) || stricmp(s.code, v.s->code) || d.number != v.d.number || n != volume)
    {
        if (!changeable(p))
        {
            return complain("%s is not there, or broken.", p);
        }
        if (!work_volume(file_name(p), volume, wrong))
        {
            return complain("Stopped.", NULL);
        }
        wrong = 1;
    }
    v.file = (int)Fopen(p, 0);
    if (v.file < 0)
    {
        v.file = -1;
        return complain("%s can't be opened.", p);
    }
    v.at = at ? at : LABEL;
    return Fseek(v.at, v.file, 0) == v.at || complain("%s is shorter than it should be.", p);
}

static int in(void *b, long n)
{
    char *q = b;
    while (n)
    {
        long k = v.n - v.pos;
        if (!k)
        {
            v.n = Fread(v.file, ROOM, v.b);
            v.pos = 0;
            if (v.n < 0)
            {
                v.n = 0;
                return complain("The backup can't be read here.", NULL);
            }
            v.at += v.n;
            if (!v.n)
            {
                if (v.volume >= v.last)
                {
                    return complain("The backup ends too early.", NULL);
                }
                if (!open_volume(v.volume + 1, 0))
                {
                    return 0;
                }
            }
            continue;
        }
        k = k > n ? n : k;
        if (q)
        {
            memcpy(q, v.b + v.pos, k);
            q += k;
        }
        v.pos += k;
        n -= k;
    }
    return 1;
}

static int in_number(unsigned long *x, int bytes)
{
    unsigned char b[4];
    int i;
    if (!in(b, bytes))
    {
        return 0;
    }
    for (*x = 0, i = 0; i < bytes; i++)
    {
        *x = *x << 8 | b[i];
    }
    return 1;
}

static void shut(void)
{
    if (v.file >= 0)
    {
        Fclose(v.file);
    }
    v.file = -1;
}

/* the last volume there is: for a hard disk it is looked for, since the set may not know */
static int volumes_of(SET *s, int number)
{
    char p[PATHLEN + 20];
    int i, n = 1;
    for (i = 0; i < s->ndone; i++)
    {
        if (s->done[i].number == number && s->done[i].volumes)
        {
            return s->done[i].volumes;
        }
    }
    while (n < 99 && file_exists(volume_name(s, number, n + 1, p)))
    {
        n++;
    }
    return n;
}

static int open_backup(SET *s, int number)
{
    if (!memory())
    {
        return 0;
    }
    shut();
    v.s = s;
    v.d.number = number;
    v.last = volumes_of(s, number);
    return 1;
}

/* ---- lists of files ---- */

void list_free(LIST *l)
{
    while (l->n)
    {
        free(l->e[--l->n].path);
    }
    free(l->e);
    l->e = NULL;
    l->room = 0;
}

static ENTRY *list_add(LIST *l, const char *path)
{
    ENTRY *e;
    if (l->n == l->room)
    {
        long room = l->room * 3 / 2 + 100;
        e = realloc(l->e, room * sizeof *e);
        if (!e)
        {
            complain("There is not enough memory.", NULL);
            return NULL;
        }
        l->e = e;
        l->room = room;
    }
    e = &l->e[l->n];
    memset(e, 0, sizeof *e);
    e->path = strdup(path);
    if (!e->path)
    {
        complain("There is not enough memory.", NULL);
        return NULL;
    }
    l->n++;
    return e;
}

static int by_path(const void *a, const void *b)
{
    return stricmp(((const ENTRY *)a)->path, ((const ENTRY *)b)->path);
}

static ENTRY *list_find(LIST *l, const char *path)
{
    ENTRY k;
    k.path = (char *)path;
    return l->n ? bsearch(&k, l->e, l->n, sizeof *l->e, by_path) : NULL;
}

static int fits(const char *s, const char *p)   /* *.BAK, T?MP.* */
{
    for (; *p; p++)
    {
        if (*p == '*')
        {
            p++;
            for (; *s; s++)
            {
                if (fits(s, p))
                {
                    return 1;
                }
            }
            return fits(s, p) || !strcmp(p, ".*");
        }
        if (!*s || (*p != '?' && toupper((unsigned char)*p) != toupper((unsigned char)*s)))
        {
            return 0;
        }
        s++;
    }
    return !*s;
}

static int left_out(SET *s, const char *name)
{
    const char *p = s->skip;
    char b[40];
    while (*(p += strspn(p, " ,;")))
    {
        int n = strcspn(p, " ,;");
        sprintf(b, "%.*s", n > 39 ? 39 : n, p);
        if (fits(name, b))
        {
            return 1;
        }
        p += n;
    }
    return 0;
}

/* all files in a folder and those in it. The path has a \ at its end */
static int scan(SET *s, LIST *l, char *path)
{
    FILEINFO *f;
    int n, i, len = strlen(path), ok = 1;
    if (!work_step(path, 0, 0))
    {
        return complain("Stopped.", NULL);
    }
    if (len > PATHLEN - 130)
    {
        work_note("Too deep", path);
        return 1;
    }
    strcpy(path + len, "*.*");
    n = folder_read(path, &f);
    path[len] = 0;
    if (n < 0)
    {
        work_note("Can't be read", path);
        return 1;
    }
    for (i = 0; i < n && ok; i++)
    {
        if (!strcmp(f[i].name, ".") || !strcmp(f[i].name, "..") || left_out(s, f[i].name))
        {
            continue;
        }
        strcpy(path + len, f[i].name);
        if (f[i].folder)
        {
            strcat(path, "\\");
            if (stricmp(path, s->to))           /* not the backups themselves */
            {
                ok = scan(s, l, path);
            }
        }
        else
        {
            ENTRY *e = list_add(l, path);
            ok = e != NULL;
            if (e)
            {
                e->size = f[i].size;
                e->date = f[i].date;
                e->time = f[i].time;
                e->attr = f[i].attr;
            }
        }
    }
    path[len] = 0;
    if (n >= 0)
    {
        free(f);
    }
    return ok;
}

static int progress(const char *what, long n)
{
    done_rest += n;
    done_kb += done_rest >> 10;
    done_rest &= 1023;
    return work_step(what, done_kb, all_kb) || complain("Stopped.", NULL);
}

/* ---- making one ---- */

static int piece_out(const unsigned char *b, long n, int packing)
{
    long k = packing ? pack(b, n, packed, PIECE - 1) : 0;
    return out_number(n, 2) && out_number(k ? k : n, 2) && out(k ? packed : b, k ? k : n);
}

static int head_out(int kind, const char *path, long size, unsigned date, unsigned time, int attr)
{
    int n = strlen(path);
    return out_number(kind, 1) && out_number(n, 2) && out(path, n) && out_number(size, 4) && out_number(date, 2) && out_number(time, 2) && out_number(attr, 2);
}

/* 0: the backup can't go on; -1: only this file is left out */
static int file_out(SET *s, ENTRY *e)
{
    int f = (int)Fopen(e->path, 0), ok = 1;
    long n, size = 0;
    unsigned long crc = 0xffffffffUL;
    if (f < 0)
    {
        work_note("Can't be opened", e->path);
        return progress(e->path, e->size) ? -1 : 0;
    }
    ok = head_out('F', e->path, e->size, e->date, e->time, e->attr);
    while (ok && (n = Fread(f, PIECE, raw)) > 0)
    {
        crc = crc_of(crc, raw, n);
        size += n;
        ok = piece_out(raw, n, s->pack) && progress(e->path, n);
    }
    Fclose(f);
    if (ok)
    {
        ok = out_number(0, 2) && out_number(crc ^ 0xffffffffUL, 4);
    }
    if (ok && (n < 0 || size != e->size))
    {
        work_note(n < 0 ? "Can't be read to its end" : "Has changed meanwhile", e->path);
        if (n < 0)
        {
            return -1;
        }
        e->size = size;
    }
    return ok;
}

static int catalogue_out(LIST *l)
{
    char b[PATHLEN + 60], t[40];
    unsigned long crc = 0xffffffffUL;
    long i, n = 0;
    int volume, ok;
    if (!flush())                               /* so that its place is known */
    {
        return 0;
    }
    volume = v.volume;
    sprintf(t, "%02d|%ld|", volume, v.at);
    ok = head_out('C', "", 0, 0, 0, 0);
    for (i = 0; ok && i < l->n; i++)
    {
        const ENTRY *e = &l->e[i];
        int k;
        if (!e->number)
        {
            continue;
        }
        k = sprintf(b, "%s|%ld|%u|%u|%d|%d\n", e->path, e->size, e->date, e->time, e->attr, e->number);
        if (n + k > PIECE)
        {
            crc = crc_of(crc, raw, n);
            ok = piece_out(raw, n, 1);
            n = 0;
        }
        memcpy(raw + n, b, k);
        n += k;
    }
    if (ok && n)
    {
        crc = crc_of(crc, raw, n);
        ok = piece_out(raw, n, 1);
    }
    memset(b, ' ', 32);
    b[0] = 'E';
    memcpy(b + 1, t, strlen(t));
    ok = ok && out_number(0, 2) && out_number(crc ^ 0xffffffffUL, 4);
    if (ok && v.room - v.n < 32)                /* the end is never in two pieces */
    {
        ok = flush() && (v.room >= 32 || !changeable(v.s->to) || (shut(), next_volume_out()));
    }
    return ok && out(b, 32) && flush();
}

void backup_delete(SET *s, int number)
{
    char p[PATHLEN + 20];
    int i, k;
    for (i = 0; i < s->ndone; i++)
    {
        if (s->done[i].number == number)
        {
            if (!changeable(s->to))
            {
                for (k = 1; k <= 99 && file_exists(volume_name(s, number, k, p)); k++)
                {
                    Fdelete(p);
                }
            }
            memmove(&s->done[i], &s->done[i + 1], (--s->ndone - i) * sizeof(DONE));
            return;
        }
    }
}

/* the ones before the last few full ones */
static void clear_old(SET *s)
{
    int i, fulls = 0;
    for (i = s->ndone - 1; i >= 0; i--)
    {
        fulls += s->done[i].full;
        if (s->keep > 0 && fulls == s->keep)
        {
            break;
        }
    }
    while (i-- > 0)
    {
        backup_delete(s, s->done[0].number);
    }
}

int backup_run(SET *s, int full)
{
    LIST l, before;
    long i, count = 0;
    int k, ok = 1, bad = 0;
    char path[PATHLEN + 140];
    memset(&l, 0, sizeof l);
    memset(&before, 0, sizeof before);
    if (!s->nfrom || !*s->to)
    {
        return complain(s->nfrom ? "%s has no place for its backups yet." : "%s has no folders yet.", s->name);
    }
    if (!file_is_folder(s->to) && !changeable(s->to) && !folder_make(s->to))
    {
        return complain("The folder %s is not there.", s->to);
    }
    if (!memory())
    {
        return 0;
    }
    for (i = s->ndone - 1, k = 0; i >= 0 && !s->done[i].full; i--)
    {
        k++;
    }
    full = full || i < 0 || k + 1 >= s->every;
    if (!full && !backup_list(s, s->done[s->ndone - 1].number, &before))
    {
        list_free(&before);
        if (changeable(s->to))
        {
            return 0;
        }
        work_note("The last backup can't be read, so this is a full one", s->name);
        full = 1;
    }
    for (k = 0; k < s->nfrom && ok; k++)
    {
        strcpy(path, s->from[k]);
        ok = scan(s, &l, path);
    }
    all_kb = done_kb = done_rest = 0;
    if (ok && l.n)
    {
        qsort(l.e, l.n, sizeof *l.e, by_path);
        for (i = 1, k = 0; i < l.n; i++)        /* folders in each other: files come twice */
        {
            if (stricmp(l.e[i].path, l.e[k].path))
            {
                l.e[++k] = l.e[i];
            }
            else
            {
                free(l.e[i].path);
            }
        }
        l.n = k + 1;
    }
    for (i = 0; ok && i < l.n; i++)
    {
        ENTRY *e = &l.e[i], *b = full ? NULL : list_find(&before, e->path);
        if (b && b->size == e->size && b->date == e->date && b->time == e->time)
        {
            e->number = b->number;
        }
        else
        {
            count++;
            all_kb += (e->size + 1023) >> 10;
        }
    }
    if (ok && !l.n)
    {
        ok = complain("There are no files in the folders of %s.", s->name);
    }
    if (ok && !count && l.n == before.n)
    {
        list_free(&l);
        list_free(&before);
        complain("Nothing has changed since the last backup.", NULL);
        return 2;
    }
    list_free(&before);
    if (ok)
    {
        shut();
        v.s = s;
        memset(&v.d, 0, sizeof v.d);
        v.d.number = s->ndone ? s->done[s->ndone - 1].number + 1 : 1;
        v.d.full = full;
        today_now(&v.d.date, &v.d.time);
        v.volume = 0;
        v.n = v.total = 0;
        if (s->ndone == MAXDONE)
        {
            backup_delete(s, s->done[0].number);
        }
        ok = next_volume_out();
    }
    for (i = 0; ok && i < l.n; i++)
    {
        ENTRY *e = &l.e[i];
        if (!e->number)
        {
            int r = file_out(s, e);
            ok = r != 0;
            if (r > 0)
            {
                e->number = v.d.number;
                v.d.files++;
            }
            else
            {
                bad++;
            }
        }
    }
    ok = ok && catalogue_out(&l);
    shut();
    if (ok)
    {
        v.d.volumes = v.volume;
        v.d.size = v.total;
        v.d.bad = bad;
        s->done[s->ndone++] = v.d;
        if (full)
        {
            clear_old(s);
        }
        work_shown(s->to);
    }
    else if (v.volume && !changeable(s->to))    /* half a backup is none */
    {
        char w[sizeof why];
        strcpy(w, why);
        for (k = 1; k <= v.volume; k++)
        {
            Fdelete(volume_name(s, v.d.number, k, path));
        }
        strcpy(why, w);
    }
    list_free(&l);
    no_memory();
    return ok;
}

/* ---- reading them ---- */

typedef struct HEAD
{
    int kind;
    char path[PATHLEN + 1];
    unsigned long size, date, time, attr;
} HEAD;

static int head_in(HEAD *h)
{
    unsigned long k, n;
    if (!in_number(&k, 1))
    {
        return 0;
    }
    h->kind = (int)k;
    *h->path = 0;
    if (k == 'E')
    {
        return 1;
    }
    if ((k != 'F' && k != 'C') || !in_number(&n, 2) || n > PATHLEN)
    {
        return complain("The backup is broken here.", NULL);
    }
    if (!in(h->path, n))
    {
        return 0;
    }
    h->path[n] = 0;
    return in_number(&h->size, 4) && in_number(&h->date, 2) && in_number(&h->time, 2) && in_number(&h->attr, 2);
}

/* the next piece into raw, or only past it. -1: broken; 0: that was the last one, and right tells whether the sum is */
static long piece_in(unsigned long *crc, int skip, int *right)
{
    unsigned long n, k;
    if (!in_number(&n, 2))
    {
        return -1;
    }
    if (!n)
    {
        if (!in_number(&k, 4))
        {
            return -1;
        }
        *right = skip || k == (*crc ^ 0xffffffffUL);
        return 0;
    }
    if (!in_number(&k, 2) || n > PIECE || k > n)
    {
        complain("The backup is broken here.", NULL);
        return -1;
    }
    if (skip)
    {
        return in(NULL, k) ? n : -1;
    }
    if (!in(k == n ? raw : packed, k))
    {
        return -1;
    }
    if (k < n && unpack(packed, k, raw, n) != n)
    {
        memset(raw, 0, n);                      /* the sum will tell; the pieces behind it can still be read */
    }
    *crc = crc_of(*crc, raw, n);
    return n;
}

int backup_list(SET *s, int number, LIST *l)
{
    char b[33], line[PATHLEN + 60];
    HEAD h;
    long n, i;
    int k = 0, right = 1, volume;
    unsigned long crc = 0xffffffffUL;
    memset(l, 0, sizeof *l);
    if (!open_backup(s, number) || !open_volume(v.last, 0))
    {
        return 0;
    }
    n = Fseek(-32, v.file, 2);
    if (n < 0 || Fread(v.file, 32, b) != 32 || *b != 'E')
    {
        shut();
        return complain("The backup %s has no end.", s->name);
    }
    b[32] = 0;
    volume = atoi(b + 1);
    if (!open_volume(volume, atol(strchr(b, '|') + 1)) || !head_in(&h) || h.kind != 'C')
    {
        shut();
        return complain("The list of files in this backup can't be read.", NULL);
    }
    while ((n = piece_in(&crc, 0, &right)) > 0)
    {
        for (i = 0; i < n; i++)
        {
            if (raw[i] == '\n')
            {
                char *p, *part[6];
                ENTRY *e;
                int j;
                line[k] = 0;
                k = 0;
                part[0] = line;
                for (j = 5; j > 0 && (p = strrchr(line, '|')) != NULL; j--)    /* from the end: a long name may have a bar in it */
                {
                    *p = 0;
                    part[j] = p + 1;
                }
                if (!j)
                {
                    e = list_add(l, line);
                    if (!e)
                    {
                        shut();
                        return 0;
                    }
                    e->size = atol(part[1]);
                    e->date = (unsigned short)atol(part[2]);
                    e->time = (unsigned short)atol(part[3]);
                    e->attr = atoi(part[4]);
                    e->number = atoi(part[5]);
                }
            }
            else if (k < (int)sizeof line - 1)
            {
                line[k++] = raw[i];
            }
        }
    }
    shut();
    if (n < 0 || !right)
    {
        return complain("The list of files in this backup is broken.", NULL);
    }
    return 1;
}

static int folders_for(char *path)              /* all that lead to this file */
{
    char *p;
    for (p = path + 3; (p = strchr(p, '\\')) != NULL; p++)
    {
        *p = 0;
        if (!file_is_folder(path))
        {
            Dcreate(path);
        }
        *p = '\\';
    }
    return 1;
}

/* goes through a backup; what: NULL for a check, or the list with the files that are wanted. count: how many were fine */
static int go_through(SET *s, int number, LIST *what, const char *to, int older, long *count)
{
    HEAD h;
    if (!open_backup(s, number) || !open_volume(1, 0))
    {
        return 0;
    }
    for (;;)
    {
        ENTRY *e;
        unsigned long crc = 0xffffffffUL;
        int f = -1, right = 1, wanted, broken = 0;
        long n;
        char p[2 * PATHLEN + 4];
        if (!head_in(&h))
        {
            shut();
            return 0;
        }
        if (h.kind == 'E')
        {
            shut();
            return 1;
        }
        e = h.kind == 'F' && what ? list_find(what, h.path) : NULL;
        wanted = !what || (e && e->picked && e->number == number);
        if (what && wanted)
        {
            sprintf(p, "%s%s", to, *to ? h.path + 3 : h.path);
            if (older && file_exists(p))
            {
                FILEINFO *l;
                int k = older == 2 ? 0 : folder_read(p, &l);
                if (older == 2 || (k == 1 && (l[0].date > h.date || (l[0].date == h.date && l[0].time >= h.time))))
                {
                    wanted = 0;
                    e->picked = 0;
                }
                if (k > 0)
                {
                    free(l);
                }
            }
        }
        if (what && wanted)
        {
            folders_for(p);
            f = (int)Fcreate(p, 0);
            if (f < 0)
            {
                Fattrib(p, 1, 0);               /* one that is protected is in its place */
                f = (int)Fcreate(p, 0);
            }
            if (f < 0)
            {
                work_note("Can't be written", p);
                wanted = 0;
                f = -1;
            }
        }
        while ((n = piece_in(&crc, !wanted, &right)) > 0)
        {
            if (f >= 0 && Fwrite(f, n, raw) != n)
            {
                Fclose(f);
                Fdelete(p);
                shut();
                return complain("The disk is full: %s could not be written.", p);
            }
            if (wanted && !progress(*h.path ? h.path : s->name, n))
            {
                if (f >= 0)
                {
                    Fclose(f);
                    Fdelete(p);
                }
                shut();
                return 0;
            }
        }
        broken = n < 0 || !right;
        if (f >= 0)
        {
            if (!broken)
            {
                unsigned short t[2];
                t[0] = (unsigned short)h.time;
                t[1] = (unsigned short)h.date;
                Fdatime(t, f, 1);
            }
            Fclose(f);
            if (!broken && h.attr & 7)
            {
                Fattrib(p, 1, (int)h.attr & 7);
            }
        }
        if (broken && wanted)
        {
            work_note("Is broken in the backup", *h.path ? h.path : "The list of files");
            if (e)
            {
                e->picked = 0;
            }
        }
        if (n < 0)
        {
            shut();
            return 0;
        }
        if (wanted && !broken && h.kind == 'F')
        {
            ++*count;
            if (e)
            {
                e->picked = 2;
            }
        }
    }
}

long backup_restore(SET *s, LIST *l, const char *to, int older)
{
    long i, count = 0;
    int number, next, ok = 1;
    all_kb = done_kb = done_rest = 0;
    for (i = 0; i < l->n; i++)
    {
        all_kb += l->e[i].picked ? (l->e[i].size + 1023) >> 10 : 0;
    }
    for (number = 0; ok; number = next)         /* one backup after the other: that is the way disks are put in */
    {
        next = 0;
        for (i = 0; i < l->n; i++)
        {
            if (l->e[i].picked && l->e[i].number > number && (!next || l->e[i].number < next))
            {
                next = l->e[i].number;
            }
        }
        if (!next)
        {
            break;
        }
        ok = go_through(s, next, l, to, older, &count);
    }
    if (ok)
    {
        for (i = 0; i < l->n; i++)
        {
            if (l->e[i].picked == 1)
            {
                work_note("Is not in the backup", l->e[i].path);
            }
        }
    }
    no_memory();
    return ok ? count : -1;
}

long backup_check(SET *s, int number)
{
    LIST l;
    long count = 0, i;
    int n, ok;
    static char used[10000];
    all_kb = done_kb = done_rest = 0;
    if (!backup_list(s, number, &l))
    {
        list_free(&l);
        no_memory();
        return -1;
    }
    memset(used, 0, sizeof used);
    for (i = 0; i < l.n; i++)
    {
        n = l.e[i].number;
        if (n > 0 && n < 10000)
        {
            used[n] = 1;
        }
    }
    used[number < 10000 ? number : 0] = 1;
    for (i = 0; i < s->ndone; i++)
    {
        all_kb += used[s->done[i].number] ? s->done[i].size >> 10 : 0;
    }
    list_free(&l);
    for (ok = 1, n = 1; n <= number && n < 10000 && ok; n++)
    {
        if (used[n])
        {
            ok = go_through(s, n, NULL, "", 0, &count);
        }
    }
    no_memory();
    return ok ? count : -1;
}
