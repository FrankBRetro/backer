; SpIDE form
form setform "Set" dialog 480 300 modal drop=on_setform_drop
label l1 16 14 80 16 "Name:"
edit name 104 14 200 16 "" max=24
label l2 16 38 80 16 "Folders:"
list from 104 38 264 80 ""
button add 376 38 88 16 "Add..." click=on_from_add
button away 376 60 88 16 "Remove" click=on_from_away
label l3 16 128 80 16 "Goes to:"
edit to 104 128 264 16 "" max=33
button choose 376 128 88 16 "Choose..." click=on_to_choose
label l4 16 152 80 16 "Leave out:"
edit skip 104 152 264 16 "" max=33
label l5 376 152 96 16 "*.BAK *.O"
check pack 104 176 264 16 "Pack: smaller, but slower" checked
label l6 16 200 312 16 "A full backup after so many small ones:"
edit every 336 200 32 16 "10" max=3
label l7 16 220 312 16 "Keep so many full ones (0: all):"
edit keep 336 220 32 16 "3" max=3
label l8 16 240 312 16 "Due after so many days (0: never):"
edit days 336 240 32 16 "7" max=3
button ok 104 272 104 16 "OK" default click=on_setform_ok
button cancel 264 272 104 16 "Cancel" cancel
