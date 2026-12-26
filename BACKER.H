/* Backer, a backup program for the Atari. Copyright (c) 2026 Francis C Bullen. SPDX-License-Identifier: MIT (see LICENSE) */
#ifndef BACKER_H
#define BACKER_H
#include "FORMS.H"
#include <formlow.h>
#include <date.h>
#include <drag.h>
#include <easy.h>
#include <folder.h>
#include <share.h>
#include <table.h>
#include <toolbar.h>
#include <work.h>
#include <sprthrd.h>
#include <tos.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { NAMELEN = 24, MAXSETS = 20, MAXFROM = 8, MAXDONE = 100, PATHLEN = 250 };
typedef struct DONE                             /* a backup that was made */
{
    short number, full, volumes, bad;           /* bad: files that could not be read */
    long date, files, size;                     /* yyyymmdd; how many files are in it, and how big it is */
    short time;                                 /* hhmm */
} DONE;
typedef struct SET
{
    char name[NAMELEN + 1], code[5];            /* code: its files are called CODE0001.B01 */
    char *from[MAXFROM];                        /* folders, with \ at the end */
    int nfrom;
    char to[140], skip[80];                     /* skip: patterns such as *.BAK, with spaces between them */
    short pack, every, keep, days;              /* pack: compress; every: a full one after so many; keep: so many full ones and what belongs to them; days: until one is due */
    DONE done[MAXDONE];
    int ndone;
} SET;
extern SET *sets[MAXSETS];
extern int nsets;
extern char why[200];

/* ---- SETS.C ---- */
int  complain(const char *text, const char *about);            /* writes why. Always 0 */
SET *set_new(const char *name);                 /* NULL: why */
SET *set_named(const char *name);
void set_free(SET *s);                          /* only what is known about it: its backups stay */
int  set_add_folder(SET *s, const char *path);  /* 0: it is no folder, or there are too many */
void sets_load(void);
int  sets_save(void);
long set_due(const SET *s);                     /* in how many days; 0 and less: now. 10000: never */
int  set_adopt(const char *path);               /* a backup's file, perhaps from another computer: its set gets known. 0: why */
void today_now(long *date, short *time);

/* ---- BACKUP.C: the work. Draws nothing ---- */
typedef struct ENTRY                            /* a file as it was at the time of a backup */
{
    char *path;
    long size;
    unsigned short date, time;                  /* as TOS has them */
    short attr, number;                         /* number: the backup that holds it. 0: not yet */
    short picked;
} ENTRY;
typedef struct LIST
{
    ENTRY *e;
    long n, room;
} LIST;
extern int  (*work_step)(const char *what, long done, long all);       /* called often, with kilobytes; 0: stop */
extern int  (*work_volume)(const char *name, int number, int wrong);   /* another disk is needed; 0: stop. wrong: the one that is in was not it */
extern void (*work_shown)(const char *folder);                         /* there is something new in this folder: other programs want to know */
extern void (*work_note)(const char *what, const char *path);          /* something went wrong with one file, and the work goes on */
int  backup_run(SET *s, int full);              /* 1: done; 0: why */
int  backup_list(SET *s, int number, LIST *l);  /* all files as they were then */
long backup_restore(SET *s, LIST *l, const char *to, int older_only);  /* those that are picked. to: a folder, or "" for where they were. older_only: 0 replaces all, 1 only older ones, 2 none. How many, or -1 */
long backup_check(SET *s, int number);          /* reads all that is needed for this one: how many files are fine, or -1; work_note tells about the others */
void backup_delete(SET *s, int number);
void list_free(LIST *l);
char *volume_name(const SET *s, int number, int volume, char *b);
int  read_label(const char *path, SET *s, DONE *d, int *volume);       /* what a backup's file says about itself */
long pack(const unsigned char *in, long n, unsigned char *out, long room);             /* its size, or 0 if it gets no smaller */
long unpack(const unsigned char *in, long n, unsigned char *out, long room);           /* -1: it is broken */

/* ---- MAIN.C ---- */
extern int working;                             /* 1: a backup, 2: a check, 3: files are restored */
extern int percent;
extern char last_notes[1000];                   /* what went wrong, a line each */
SET *set_now(void);
void show_sets(void);
void begin_backup(SET *s, int full);            /* they start in a moment, and draw as they go on */
void begin_check(SET *s);                       /* the one that is chosen */
void begin_check_number(SET *s, int number);
void begin_restore(SET *s, LIST *l, const char *to, int how);
void later_answer(void *held);                  /* a script waits for the end of it */

/* ---- SETFORM.C, RESTORE.C, PORT.C ---- */
void set_edit(SET *s);                          /* NULL: a new one */
int  choose_folder(char *path, const char *title);
void restore_show(SET *s, int number);
void restore_close(void);
void port_open(void);
#endif
