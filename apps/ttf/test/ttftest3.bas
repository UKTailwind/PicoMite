' ttftest3.bas: what is typed (INPUT, LINE INPUT), controls, commas and a thread with TrueType fonts, to look at (320 x 240 or larger)
Option Explicit
Option Default None
Dim string a$, b$, dr$ = "B:/ttf/"
If MM.Info(filesize "A:/ttf/ttf.mod") > 0 Then
  dr$ = "A:/ttf/"
EndIf
If MM.CmdLine$ <> "" Then
  Execute "MODE " + MM.CmdLine$
  Pause 5000                                            ' (the monitor locks on before anything is drawn)
EndIf
CLS
LOAD FONT "DejaVuSerif", 8, 30
LOAD FONT "DejaVuSans", 9, 20
Font 8
Input "Name"; a$
Print "Hello, "; a$; "!"
Font 9
Line Input "A line: ", b$
Print "It was: "; b$
Colour RGB(yellow), RGB(blue)
Print "Col", "1", "two"
Print "", 1, 22
Colour RGB(white), RGB(black)
Text MM.HRes - 4, 4, "right", "RT", "DejaVuSerif", 40, RGB(cyan)
Text MM.HRes - 4, 60, "turned", "LTD", 8, , RGB(magenta)
Thread start 1, clock
Pause 300
Thread stop 1
Save image dr$ + "t3.bmp"
Print "DONE"

Sub clock
  Local integer i
  For i = 1 To 5
    Text 10, 190, "thread" + Str$(i), "LT", 8, 40, RGB(green), RGB(black)
    Thread yield
  Next
End Sub
