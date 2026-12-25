; SpIDE form
form main "Backer" window 600 296 sizable remember close=on_main_close done=on_main_done drop=on_drop
toolbar bar 0 0 600 24 "=BACKUP.IMG ~Back up what has changed\n=RESTORE.IMG ~Bring files back\n=VERIFY.IMG ~Check the backup\n=STOP.IMG ~Stop\n-\n=NEW.IMG ~New set\n=EDIT.IMG ~Change the set\n=DELETE.IMG ~Delete the set" click=on_bar across=stretch
table sets 8 30 584 104 "Set:18\nLast backup:18\nDue:16\nPlace:18" change=on_sets click=on_sets_open across=stretch
table done 8 140 584 100 "Number:7>\nMade:18\nKind:9\nFiles:7>\nSize:10>\nDisks:6>\nLost:6>" click=on_done_open across=stretch down=stretch
progress how 8 246 584 16 "0 100" across=stretch down=bottom
label line 8 270 584 16 "" across=stretch down=bottom
