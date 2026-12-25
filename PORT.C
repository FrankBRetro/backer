/* The port for scripts, "BACKER". A set's name with spaces stands in "".
 *   SETS                 name|last backup|days until it is due|place, a line each
 *   BACKUP set [FULL]    makes one, and answers when it is done: how many files are in it
 *   CHECK set [number]   reads it all: how many files are fine
 *   RESTORE set number pattern folder      brings back the files whose path has the pattern in it (* for all) into the folder, or KEEP for where they were
 *   DONE set             number|date|time|F or C|files|size|files left out, a line each
 *   FILES set number     path|size|number of the backup that has it, a line each
 *   NOTES                what went wrong the last time      STATE: how many per cent are done, or IDLE      STOP
 *   NEWSET name          FOLDER set path      TO set path      SKIP set patterns      ADOPT path: a backup's file
 * Copyright (c) 2026 Francis C Bullen. SPDX-License-Identifier: MIT (see LICENSE) */
#include "BACKER.H"
#include <strex.h>

static char *out;
static long used, room;

static void add(const char *s)
{
    long n = strlen(s);
    if (used + n + 2 > room)
    {
        long more = (room + n) * 3 / 2 + 400;
        char *q = realloc(out, more);
        if (!q)
        {
            return;
        }
        out = q;
        room = more;
    }
    if (used)
    {
        out[used++] = '\n';
    }
    strcpy(out + used, s);
    used += n;
}

static long given(void)
{
    strex_result(out ? out : "");
    free(out);
    out = NULL;
    used = room = 0;
    return STREX_OK;
}

static int is(const char *a, const char *b)
{
    return !stricmp(a, b);
}

static char *next(char **s)
{
    char *p = *s + strspn(*s, " "), *e;
    if (*p == '"')
    {
        e = strchr(++p, '"');
        e = e ? e : p + strlen(p);
    }
    else
    {
        e = p + strcspn(p, " ");
    }
    *s = *e ? e + 1 : e;
    *e = 0;
    *s += strspn(*s, " ");
    return p;
}

static long command(char *cmd, char *arg)
{
    static LIST list;
    char b[400];
    SET *s;
    int i;
    long n;
    if (is(cmd, "SETS"))
    {
        for (i = 0; i < nsets; i++)
        {
            const DONE *d = sets[i]->ndone ? &sets[i]->done[sets[i]->ndone - 1] : NULL;
            sprintf(b, "%s|%ld|%ld|%s", sets[i]->name, d ? d->date : 0L, set_due(sets[i]), sets[i]->to);
            add(b);
        }
        return given();
    }
    if (is(cmd, "STATE"))
    {
        sprintf(b, working ? "%d" : "IDLE", percent);
        strex_result(b);
        return STREX_OK;
    }
    if (is(cmd, "STOP"))
    {
        m_stop(NULL, NULL);
        return STREX_OK;
    }
    if (is(cmd, "NOTES"))
    {
        strex_result(last_notes);
        return STREX_OK;
    }
    for (i = 0; i < 9; i++)
    {
        static const char *const words[] = { "BACKUP", "CHECK", "RESTORE", "NEWSET", "FOLDER", "TO", "SKIP", "ADOPT", "FILES" };
        if (working && is(cmd, words[i]))
        {
            return strex_fail("Something else is worked on.");
        }
    }
    if (is(cmd, "ADOPT"))
    {
        if (!set_adopt(arg))
        {
            return strex_fail(why);
        }
        sets_save();
        show_sets();
        return STREX_OK;
    }
    if (is(cmd, "NEWSET"))
    {
        if (!set_new(arg))
        {
            return strex_fail(why);
        }
        sets_save();
        show_sets();
        return STREX_OK;
    }
    for (i = 0; i < 8; i++)
    {
        static const char *const words[] = { "BACKUP", "CHECK", "RESTORE", "DONE", "FILES", "FOLDER", "TO", "SKIP" };
        if (is(cmd, words[i]))
        {
            break;
        }
    }
    if (i == 8)
    {
        return STREX_UNKNOWN;
    }
    s = set_named(next(&arg));
    if (!s)
    {
        return strex_fail("There is no such set.");
    }
    switch (i)
    {
        case 0:
            begin_backup(s, is(arg, "FULL"));
            later_answer(strex_hold());
            return STREX_HELD;
        case 1:
            if (!s->ndone)
            {
                return strex_fail("There is no backup yet.");
            }
            begin_check_number(s, *arg ? atoi(arg) : s->done[s->ndone - 1].number);
            later_answer(strex_hold());
            return STREX_HELD;
        case 2:
        {
            char *p;
            restore_close();
            list_free(&list);
            if (!backup_list(s, atoi(next(&arg)), &list))
            {
                return strex_fail(why);
            }
            p = next(&arg);
            for (n = 0; n < list.n; n++)
            {
                list.e[n].picked = is(p, "*") || strstr(list.e[n].path, p) != NULL;
            }
            if (!*arg)
            {
                return strex_fail("A folder is expected, or KEEP.");
            }
            begin_restore(s, &list, is(arg, "KEEP") ? "" : arg, 0);
            later_answer(strex_hold());
            return STREX_HELD;
        }
        case 3:
            for (i = 0; i < s->ndone; i++)
            {
                const DONE *d = &s->done[i];
                sprintf(b, "%d|%ld|%04d|%c|%ld|%ld|%d", d->number, d->date, d->time, d->full ? 'F' : 'C', d->files, d->size, d->bad);
                add(b);
            }
            return given();
        case 4:
            list_free(&list);
            if (!backup_list(s, atoi(arg), &list))
            {
                return strex_fail(why);
            }
            for (n = 0; n < list.n; n++)
            {
                sprintf(b, "%s|%ld|%d", list.e[n].path, list.e[n].size, list.e[n].number);
                add(b);
            }
            list_free(&list);
            return given();
        case 5:
            if (!set_add_folder(s, arg))
            {
                return strex_fail(why);
            }
            break;
        case 6:
            if (arg[0] && arg[1] == ':')
            {
                sprintf(s->to, "%.130s", arg);
                if (s->to[strlen(s->to) - 1] != '\\')
                {
                    strcat(s->to, "\\");
                }
                s->ndone = 0;
                break;
            }
            return strex_fail("A path is expected.");
        default:
            sprintf(s->skip, "%.79s", arg);
    }
    sets_save();
    show_sets();
    return STREX_OK;
}

void port_open(void)
{
    strex_open("BACKER", command);
}
