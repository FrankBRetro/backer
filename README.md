# Backer

A backup program for the Atari ST, STE, TT and Falcon: to a hard disk, a network drive or floppy disks, with changes only after the first time. It runs in GEM windows under TOS,
MultiTOS and the like, with 80 columns or more, and was made with SpIDE, from the [spasm](https://github.com/FrankBRetro/spasm) project.

![Backer](docs/backer.png)

## Use

A *set* says which folders are backed up and where to. *Set > New...* asks for that; folders can also be dropped into the dialog, or later on the window. `*.BAK *.O` leaves files out.

*What has changed* (^B) makes the next backup. The first one is full. Those after it have only the files whose date or size is different, until a full one is due again; the set says after how many. So
does how many full ones are kept: older ones go, with those that belong to them, but only once a new full one is complete.

*Bring files back...* (^R) shows all files as they were at the time of a backup, also those that had not changed then. Type a part of a name to find some, choose them, and say where they
shall go: to where they were, or to another folder, for example to compare them with [FDiff](https://github.com/FrankBRetro/fdiff). Dates and attributes come back too.

*Check it* (^K) reads everything that is needed for a backup and compares the sums. If a file is broken, only that one is lost, and *What went wrong...* names it.

The work goes on in the window, with a bar that shows how far it is; other programs can be used meanwhile under MultiTOS, and *Stop* stops it. A backup that was stopped, or did not fit,
is deleted from a hard disk again; on floppy disks its files stay, but Backer does not count them. The ones before it stay.

### Floppy disks

If the place is `A:\`, Backer asks for the next disk when one is full. Write the name that it tells on the disk. To bring files back it asks for the last disk first, since that has the list.
Disks have to be formatted, and what is on them stays.

## Files

A backup is one file, `NAME0001.B01`, or one for each disk, `.B02` and so on. The first 128 letters are a readable label, the rest is described at the top of `BACKUP.C`: files in pieces,
packed if that makes them smaller, each with a CRC-32, and a list of all files at the end. `BACKER.SET` beside the program has the sets. If it is lost, or on another computer, *File > Look into a backup...*
finds out everything from the backups themselves.

## Scripts

With STREX, under MultiTOS, the port is `BACKER.1`. A name with spaces stands in `""`.

| | |
|---|---|
| `BACKUP set [FULL]` | answers when it is done: how many files are in it, 0 if nothing had changed |
| `CHECK set [number]` | how many files are fine |
| `RESTORE set number pattern folder` | files with the pattern in their path, `*` for all; the folder, or `KEEP` for where they were |
| `SETS`, `DONE set`, `FILES set number` | what there is, a line each |
| `NOTES`, `STATE`, `STOP` | what went wrong; per cent or `IDLE` |
| `NEWSET name`, `FOLDER set path`, `TO set path`, `SKIP set patterns`, `ADOPT path` | |

```rexx
options results
address 'BACKER.1' 'BACKUP Texts'
if rc \= 0 then address 'BACKER.1' 'ERROR'
say result
```

The port also knows what every program made with SpIDE does: `GET`, `SET`, `CLICK`, `MENU`, `KEY`, `TYPE`, `FORMS`, `CONTROLS`, `THEME`, `ERROR`, `VERSION`, `QUIT`.

## Building

`make` in this folder, with the spasm project beside it (or `make SPASM=/where/it/is`). `BACKER.PRG` is for every Atari, `BACKR030.PRG` for a 68030 and up.
`make test` runs the tests on a simulated Atari. `BACKER.PRJ` opens in SpIDE on the Atari too.

## Known limits

20 sets with 8 folders each, 99 disks for a backup, paths of up to 250 letters. A file that changes without another date or size is not noticed. The list of all files has to fit into memory,
about 60 bytes for each. Empty folders are not kept. Nothing is encrypted.
**Tested in the simulator of the spasm project so far, not on an Atari. Before you rely on it, make a backup, check it, and bring some files back into another folder.**

MIT licence, see LICENSE.
