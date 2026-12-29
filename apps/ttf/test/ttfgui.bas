' ttfgui.bas: GUI controls made with a TrueType font current, to look at (OPTION GUI CONTROLS 20 first): gui.bmp in ttf
Option Explicit
Option Default None
Dim string dr$ = "B:/ttf/"
If MM.Info(filesize "A:/ttf/ttf.mod") > 0 Then
  dr$ = "A:/ttf/"
EndIf
If MM.CmdLine$ <> "" Then
  Execute "MODE " + MM.CmdLine$
  Pause 5000
EndIf
CLS
LOAD FONT "DejaVuSans", 10, 16
LOAD FONT "DejaVuSerif", 11, 26
Colour RGB(white), RGB(black)
Font 11
GUI caption #1, "Kitchen", 10, 4, "LT", RGB(yellow), RGB(black)
Font 10
GUI frame #2, "Lights", 8, 46, 160, 130, RGB(cyan)
GUI switch #3, "ON|OFF", 18, 62, 80, 34, RGB(white), RGB(blue)
GUI checkbox #4, "Follow the sun", 18, 108, 20, RGB(green)
GUI button #5, "Press", 18, 136, 80, 32, RGB(white), RGB(blue)
GUI displaybox #6, 176, 50, 136, 28, RGB(white), RGB(blue)
CtrlVal(#6) = "21.5" + Chr$(176) + "C, warm"
GUI radio #7, "Warm", 190, 100, 9, RGB(yellow)
GUI radio #8, "Cold", 190, 126, 9, RGB(yellow)
GUI numberbox #9, 176, 146, 90, 28, RGB(white), RGB(blue)
CtrlVal(#9) = 42
CtrlVal(#3) = 1
CtrlVal(#4) = 1
CtrlVal(#7) = 1
Pause 300
Save image dr$ + "gui.bmp"
Print "DONE"
