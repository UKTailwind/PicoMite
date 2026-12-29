' ttftest.bas: LOAD FONT, FONT, TEXT, PRINT and MM.INFO(TEXT ...) with TrueType fonts, checked by what they answer and
' what is on the screen (320 x 240 or larger). RUN "ttftest.bas", "4" runs it in MODE 4; with nothing after it, in the mode there is
Option Explicit
Option Default None
Dim integer began = Timer
If MM.CmdLine$ <> "" Then
  Execute "MODE " + MM.CmdLine$
  Pause 5000                                            ' (the monitor locks on before anything is drawn)
  began = Timer
EndIf
Dim string dr$ = "B:/ttf/"
If MM.Info(filesize "A:/ttf/ttf.mod") > 0 Then
  dr$ = "A:/ttf/"
EndIf
Dim integer good, bad, heap0, w, w2, h, i, x, y, k, a(3), base
Dim string e$, s$, r$
Dim float t

' (there is no MM.INFO(MODE): what a red pixel comes back as says if there are only two colours)
Pixel 0, 0, RGB(red)
Dim integer two = (Pixel(0, 0) And &hFF) <> 0      ' (black and white: a background colour under white letters is black)

heap0 = MM.Info(heap)
CLS
' ---- loading ----
LOAD FONT "DejaVuSans.ttf"
is "load, #8 at 20", MM.Info(text width "Hello, world", 8) > 80 And MM.Info(text width "Hello, world", 8) < 130, Str$(MM.Info(text width "Hello, world", 8))
LOAD FONT "DejaVuSansMono", #9, 24
is "fixed width", MM.Info(text width "iiii", 9) = MM.Info(text width "WWWW", 9), Str$(MM.Info(text width "iiii", 9))
is "proportional", MM.Info(text width "iiii", 8) < MM.Info(text width "WWWW", 8) / 2, ""
base = MM.Info(heap)
LOAD FONT dr$ + "DejaVuSans.ttf", 10, 40, 0
is "one file twice, once in memory", base - MM.Info(heap) < 100000, Str$(base - MM.Info(heap))
is "twice the size, twice the width", Abs(MM.Info(text width "Hello, world", 10) - 2 * MM.Info(text width "Hello, world", 8)) < 8, ""
is "size as a multiple", MM.Info(text width "Hello, world", 8, 2) = MM.Info(text width "Hello, world", 8, 40), ""
is "size in pixels", MM.Info(text width "Hello, world", 10, 20) = MM.Info(text width "Hello, world", 8), ""
' ---- built in fonts ----
is "width, font 1", MM.Info(text width "Hello", 1) = 40, Str$(MM.Info(text width "Hello", 1))
is "width, font 3 doubled", MM.Info(text width "Hello", 3, 2) = 160, Str$(MM.Info(text width "Hello", 3, 2))
is "fit, font 1, to a word", MM.Info(text fit "one two three", 8 * 9, 1) = 8, Str$(MM.Info(text fit "one two three", 72, 1))
is "fit, font 1, the space hangs", MM.Info(text fit "one two three", 8 * 7, 1) = 8, Str$(MM.Info(text fit "one two three", 56, 1))
is "fit, font 1, a long word", MM.Info(text fit "abcdefghij", 8 * 4, 1) = 4, Str$(MM.Info(text fit "abcdefghij", 32, 1))
is "fit, font 1, all", MM.Info(text fit "one two", 500, 1) = 7, ""
' ---- fit ----
s$ = "The quick brown fox jumps over the lazy dog"
k = MM.Info(text fit s$, 150, 8)
is "fit goes in", MM.Info(text width Left$(s$, k - 1), 8) <= 150, Str$(k)
is "fit ends a word", Mid$(s$, k, 1) = " ", Str$(k)
i = Instr(k + 1, s$, " ")
is "and no more would", MM.Info(text width Left$(s$, i - 1), 8) > 150, Str$(i)
is "fit of nothing", MM.Info(text fit "", 100, 8) = 0, ""
is "fit in no room", MM.Info(text fit "abc", 0, 8) = 0, ""
is "width of nothing", MM.Info(text width "", 8) = 0, ""
' ---- drawing ----
CLS
w = MM.Info(text width "Maximite", 8, 40)
Text 100, 100, "Maximite", , 8, 40, RGB(yellow), RGB(blue)
is "end of the text", MM.Info(hpos) = 100 + w, Str$(MM.Info(hpos)) + " " + Str$(100 + w)
look 100, 100, w, 40, RGB(blue)
is "the box is filled, no more", two Or (a(0) = 0 And a(1) > 200 And a(2) = 0), Str$(a(0)) + " " + Str$(a(1)) + " " + Str$(a(2))
is "full letters in the colour", two Or a(3) > 100, Str$(a(3))
CLS RGB(green)
Text 100, 100, "Maximite", "LT", 8, 40, RGB(yellow), -1
is "over the page: corner kept", Pixel(100, 100) = Pixel(5, 5), Hex$(Pixel(100, 100))
CLS
Text MM.HRes / 2, 100, "Maximite", "CM", 8, 40, RGB(white), RGB(red)
look Int(MM.HRes / 2) - Int(w / 2), 80, w, 40, RGB(red)
is "centred", two Or (a(0) <= 40 And a(2) <= 40), Str$(a(0)) + " " + Str$(a(2))
CLS
Text 300, 200, "Maximite", "RB", 8, 40, RGB(white), RGB(red)
look 300 - w, 160, w, 40, RGB(red)
is "right and bottom", two Or (a(0) <= 40 And a(2) <= 40), Str$(a(0)) + " " + Str$(a(2))
CLS
Text 300, 100, "Maximite", "LTD", 8, 40, RGB(white), RGB(red)
is "turned: longer down than across", bottom() - top() > 100, Str$(bottom()) + " " + Str$(top())
' ---- the same letters however the font is named ----
CLS
Text 10, 10, "Same", "LT", 8, 32, RGB(white), RGB(black)
Text 10, 60, "Same", "LT", "DejaVuSans", 32, RGB(white), RGB(black)
Text 10, 110, "Same", "LT", dr$ + "dejavusans.ttf", 32, RGB(white), RGB(black)
is "by name", same(10, 10, 10, 60, 100, 32) And same(10, 10, 10, 110, 100, 32), ""
Text 10, 200, "Bold", "LT", "DejaVuSans-Bold", 32
is "a name loads its font", MM.Info(text width "Bold", 11, 32) = MM.Info(text width "Bold", "DejaVuSans-Bold", 32), Str$(MM.Info(text width "Bold", 11, 32))
' ---- FONT and PRINT ----
Font 9
is "FONT: height", MM.Info(fontheight) = 24, Str$(MM.Info(fontheight))
is "FONT: width", MM.Info(fontwidth) * 4 = MM.Info(text width "0000", 9), Str$(MM.Info(fontwidth))
is "MM.INFO(FONT)", MM.Info(font) = 9, Str$(MM.Info(font))
CLS
Print "Maximite";
is "PRINT moves along", MM.Info(hpos) = MM.Info(text width "Maximite", 9), Str$(MM.Info(hpos))
Print
is "PRINT's new line", MM.Info(hpos) = 0 And MM.Info(vpos) = 24, Str$(MM.Info(hpos)) + " " + Str$(MM.Info(vpos))
Font 8, 40
CLS
Print "Maxi";
Print "mite";
Text 0, 100, "Maximite", "LT", 8, 40
is "PRINT in pieces, as in one", same(0, 0, 0, 100, 200, 40), ""
CLS
For i = 1 To 8
  Print Mid$("Maximite", i, 1);
Next
Text 0, 100, "Maximite", "LT", 8, 40
is "and a letter at a time", same(0, 0, 0, 100, 200, 40), ""
CLS
Print @(50, 100) "Maximite";
is "PRINT @", MM.Info(hpos) = 50 + w And MM.Info(vpos) = 100, Str$(MM.Info(hpos)) + " " + Str$(MM.Info(vpos))
CLS
Print "a", "b";
x = MM.Info(hpos) - MM.Info(text width "b", 8, 40)
Print
Print "Wider", "b";
is "commas line up", x = MM.Info(hpos) - MM.Info(text width "b", 8, 40), Str$(x) + " " + Str$(MM.Info(hpos))
Print
' ---- a long line goes on to the next ----
CLS
Font 8, 20
s$ = String$(100, "m")
Print s$;
is "a long line wraps", MM.Info(vpos) >= 40 And MM.Info(vpos) = 20 * Int(100 / Int(MM.HRes / MM.Info(text width "m", 8, 20))), Str$(MM.Info(vpos)) + " " + Str$(MM.Info(hpos))
Print
' ---- characters ----
CLS
s$ = Chr$(&hC3) + Chr$(&hA9) + Chr$(&hE2) + Chr$(&h82) + Chr$(&hAC)
is "UTF-8 is letters", MM.Info(text width s$, 9) = 2 * MM.Info(text width "0", 9), Str$(MM.Info(text width s$, 9))
is "Windows-1252 too", MM.Info(text width Chr$(233) + Chr$(128), 9) = 2 * MM.Info(text width "0", 9), ""
Text 0, 0, s$, "LT", 9
Text 0, 50, Chr$(233) + Chr$(128), "LT", 9
is "and the same ones", same(0, 0, 0, 50, 40, 24), ""
' ---- numbers and formats as PRINT has them ----
Font 9
CLS
Print 1234.5;
is "a number", MM.Info(hpos) = MM.Info(text width " 1234.5", 9), Str$(MM.Info(hpos))
Font 1
' ---- errors ----
fails "LOAD FONT 'nothere.ttf', 8"
fails "LOAD FONT 'DejaVuSans.ttf', 1"
fails "LOAD FONT 'DejaVuSans.ttf', 6"
fails "LOAD FONT 'DejaVuSans.ttf', 17"
fails "LOAD FONT 'DejaVuSans.ttf', 8, 5"
fails "LOAD FONT 'DejaVuSans.ttf', 8, 251"
fails "LOAD FONT 'DejaVuSans.ttf', 8, 20, 2"
fails "LOAD FONT '" + dr$ + "ttf.mod', 8"
fails "TEXT 0,0,'a',,8,251"
fails "TEXT 0,0,'a',,'nothere'"
fails "TEXT 0,0,'a',,16"
fails "FONT 10,7000"
fails "FONT CLOSE 16"
fails "FONT CLOSE 1"
fails "FONT CLOSE 'nothere'"
fails "e$=STR$(MM.INFO(TEXT WIDTH))"
fails "e$=STR$(MM.INFO(TEXT WIDTH 'a',16))"
fails "e$=STR$(MM.INFO(TEXT FIT 'a'))"
is "after them the fonts are there", MM.Info(text width "Hello, world", 8) > 80, ""
fails "LOAD FONT 'nothere'"
is "a wrong name leaves font 8", MM.Info(text width "Hello, world", 8) > 80, ""
Dim string close$ = "DejaVuSansMono"
Font close$, 24
is "a string variable named close", MM.Info(font) = 9, Str$(MM.Info(font))
' ---- a .FNT file over font 8, that is in use ----
Font 8
Open dr$ + "ttftest.fnt" For Output As #1
Print #1, "DefineFont #8"
Print #1, "02410808 818181FF FF818181 FFFFFFFF FFFFFFFF"
Print #1, "End DefineFont"
Close #1
LOAD FONT dr$ + "ttftest"
is "a .FNT over it", MM.Info(text width "AB", 8) = 16, Str$(MM.Info(text width "AB", 8))
LOAD FONT "DejaVuSans"
is "and it over the .FNT", MM.Info(text width "Hello, world", 8) > 80, ""
Font close 8
is "and the built in one is back", MM.Info(text width "AB", 8) = 8, Str$(MM.Info(text width "AB", 8))
LOAD FONT "DejaVuSans"
Kill dr$ + "ttftest.fnt"
' ---- closing ----
Font 9
Font close 9
is "FONT CLOSE of the current one: the built in 9 again", MM.Info(fontheight) = 10, Str$(MM.Info(fontheight))
Font close "DejaVuSans-Bold"
Font close 8
is "the other with the same file is there", MM.Info(text width "Hello, world", 10, 20) > 80, ""
LOAD FONT "DejaVuSerif", 2, 30
is "font 2 replaced", MM.Info(text width "Hello", 2) <> 60, Str$(MM.Info(text width "Hello", 2))
Font close all
is "and put back", MM.Info(text width "Hello", 2) = 60, Str$(MM.Info(text width "Hello", 2))
is "the memory given back", heap0 - MM.Info(heap) < 6000, Str$(heap0 - MM.Info(heap))
Font 1
Print
Print "MODE "; MM.CmdLine$; ": "; good; " right,"; bad; " wrong"
Print "DONE"
End

Sub is what$, ok As integer, v$
  If ok Then
    Inc good
  Else
    Inc bad
    Print
    Print "WRONG: "; what$; "  ["; v$; "]"
  EndIf
End Sub

' cmd$, with ' for its quotes, is to end in an error: what it says is listed
Sub fails cmd$
  Local string m$, c$
  Local integer i
  For i = 1 To Len(cmd$)
    If Mid$(cmd$, i, 1) = "'" Then
      c$ = c$ + Chr$(34)
    Else
      c$ = c$ + Mid$(cmd$, i, 1)
    EndIf
  Next
  On error skip 1
  Execute c$
  m$ = MM.ErrMsg$
  If MM.Errno = 0 Then
    Inc bad
    Print "WRONG: no error from "; cmd$
  Else
    Inc good
    Print "  "; cmd$; "  ->  "; m$
  EndIf
  On error clear
End Sub

' a(0) pixels of the box that are black, a(1) not black, a(2) around it that are not black, a(3) in the letters' full colour
Sub look x0 As integer, y0 As integer, bw As integer, bh As integer, bc As integer
  Local integer i, j, c
  Math set 0, a()
  Pixel 0, 0, bc
  bc = Pixel(0, 0) And &hFFFFFF
  Pixel 0, 0, 0
  For j = y0 - 3 To y0 + bh + 2
    For i = x0 - 3 To x0 + bw + 2
      c = Pixel(i, j) And &hFFFFFF
      If i < x0 Or i >= x0 + bw Or j < y0 Or j >= y0 + bh Then
        If c Then
          Inc a(2)
        EndIf
      Else
        If c = 0 Then
          Inc a(0)
        ElseIf c = bc Then
          Inc a(1)
        ElseIf (c And &hE0E000) = &hE0E000 Then
          Inc a(3)
        EndIf
      EndIf
    Next
  Next
End Sub

Function same(x1 As integer, y1 As integer, x2 As integer, y2 As integer, sw As integer, sh As integer) As integer
  Local integer i, j, n
  same = 1
  For j = 0 To sh - 1
    For i = 0 To sw - 1
      If Pixel(x1 + i, y1 + j) <> Pixel(x2 + i, y2 + j) Then
        same = 0
      EndIf
      If Pixel(x1 + i, y1 + j) And &hFFFFFF Then
        Inc n
      EndIf
    Next
  Next
  If n < 20 Then
    same = 0
  EndIf
End Function

Function top() As integer
  Local integer i, j
  For j = 0 To MM.VRes - 1 Step 4
    For i = 200 To Min(400, MM.HRes - 1) Step 2
      If Pixel(i, j) And &hFFFFFF Then
        top = j
        Exit Function
      EndIf
    Next
  Next
End Function
Function bottom() As integer
  Local integer i, j
  For j = MM.VRes - 1 To 0 Step -4
    For i = 200 To Min(400, MM.HRes - 1) Step 2
      If Pixel(i, j) And &hFFFFFF Then
        bottom = j
        Exit Function
      EndIf
    Next
  Next
End Function
