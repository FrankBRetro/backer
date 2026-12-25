; SpIDE form
form restore "Bring files back" window 560 320 sizable remember close=on_restore_close
label l1 8 8 56 16 "As of:"
combo which 64 6 200 18 "" change=on_which
label l2 288 8 48 16 "Find:" across=right
edit look 336 8 216 16 "" max=26 change=on_restore_look across=right
table files 8 30 544 212 "File:31\nSize:9>\nDate:17\nIn:4>" across=stretch down=stretch
label line 8 246 544 16 "" across=stretch down=bottom
label l3 8 270 32 16 "To:" down=bottom
combo to 40 268 272 18 "Where they were\nAnother folder..." change=on_to down=bottom
combo older 328 268 224 18 "Replace files there\nReplace older ones only\nReplace nothing" down=bottom
button all 8 296 112 16 "Choose all" click=on_all down=bottom
button go 208 296 144 16 "Bring them back" default click=on_go down=bottom
button done 440 296 112 16 "Close" click=on_restore_done across=right down=bottom
