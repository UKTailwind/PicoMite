' ttfdemo.bas: TrueType fonts on the PicoMite: a PC3, a PicoCalc or another with loadable programs and PSRAM
' A key goes on to the next page, and so do 10 seconds. On HDMI RUN "ttfdemo.bas", "3" shows it in MODE 3, 640 x 480 in 16 colours, and so with 2 and 5; with
' nothing after the name it is MODE 4. RUN "ttfdemo.bas", "save" saves each page as a BMP file instead of waiting
Option Explicit
Option Default None
Option Escape                                   ' in strings \176 is CHR$(176), a degree sign, and \q a quote
Const SANS = 10, BOLD = 11, MONO = 12, SERIF = 13
Dim integer saving, shot
Dim integer NAVY = RGB(16, 24, 56), PALE = RGB(205, 215, 240), GOLD_ = RGB(255, 200, 80), SKY = RGB(110, 190, 255)
Dim integer CARD = RGB(24, 40, 88)
Dim integer m = 4, few
Dim string a$ = LCase$(MM.CmdLine$)
saving = Instr(a$, "save") > 0
For shot = 2 To 5
  If Instr(a$, Str$(shot)) Then
    m = shot
  EndIf
Next
shot = 0
On Error Skip 1
Mode m                                          ' a panel has no MODE and stays as it is
few = MM.Errno = 0 And m < 4                    ' 16 colours: no shades to draw the sky with
On Error Clear
Pause 5000                                      ' (a monitor needs a moment after a change of mode)
Dim integer W = MM.HRes, H = MM.VRes
Dim float SC = Min(W / 320, H / 240)            ' the pages are drawn for 320 x 240, and larger on a larger screen

' the letters' shapes come from the file: DejaVuSansMono's are all of one width, the others' each have their own
LOAD FONT "DejaVuSans", SANS, 12
LOAD FONT "DejaVuSans-Bold", BOLD, 12
LOAD FONT "DejaVuSansMono", MONO, 12
LOAD FONT "DejaVuSerif", SERIF, 12

title_page
sizes_page
widths_page
words_page
weather_page
CLS
End

Function px(n As float) As integer
  px = Int(n * W / 320 + 0.5)
End Function
Function py(n As float) As integer
  py = Int(n * H / 240 + 0.5)
End Function
Function fs(n As float) As integer              ' a font's size
  fs = Int(n * SC + 0.5)
End Function

' ---------------------------------------------------------------- letters over a picture
Sub title_page
  Local integer i, y, x
  Local float f
  CLS
  For y = 0 To H - 1
    If few Then Exit For
    f = y / H
    i = Val(Mid$("0426", (y And 3) + 1, 1))     ' (32 steps of a colour: rows in fours hide them)
    Line 0, y, W, y, 1, RGB(20 + 225 * f ^ 1.3 + i, 20 + 130 * f ^ 1.8 + i, 80 + 40 * Sin(Pi * f) + i)
  Next
  For i = 1 To 70
    Pixel Int(Rnd * W), Int(Rnd * H / 3), RGB(255, 255, 220)
  Next
  Circle px(240), py(172), px(24), 0, 1, RGB(255, 235, 150), RGB(255, 235, 150)
  For x = 0 To W - 1
    f = x * 800 / W
    y = py(172 + 18 * Sin(f / 90) + 8 * Sin(f / 37))
    Line x, y, x, H, 1, Choice(few, RGB(0, 64, 255), RGB(60, 30, 70))
    y = py(196 + 14 * Sin(f / 120 + 2) + 5 * Sin(f / 29))
    Line x, y, x, H, 1, Choice(few, RGB(blue), RGB(25, 14, 40))
  Next
  ' a colour of -1 for the background: only the letters, their edges mixed with what is there
  Text W / 2 + px(2), py(62), "PicoMite", "CM", SERIF, fs(66), RGB(black), -1
  Text W / 2, py(60), "PicoMite", "CM", SERIF, fs(66), RGB(white), -1
  Text W / 2, py(105), "TrueType fonts in MMBasic", "CM", SANS, fs(20), GOLD_, -1
  Text W / 2, py(224), "TEXT 9,9,t$,\qLT\q,\qDejaVuSerif\q,66,c,-1", "CM", MONO, fs(12), PALE, -1
  done "title"
End Sub

' ---------------------------------------------------------------- one file, any size
Sub sizes_page
  Local integer y = py(36), i, s(6) = (9, 11, 13, 16, 20, 24, 28)
  heading "One file, any size"
  For i = 0 To 6
    Text px(8), y, "Maximite " + Str$(fs(s(i))), "LT", SANS, fs(s(i)), PALE, NAVY
    Inc y, fs(s(i)) + py(2)
  Next
  y = py(36)
  face "DejaVu Sans", SANS, y
  face "DejaVu Sans Bold", BOLD, y
  face "DejaVu Serif", SERIF, y
  face "DejaVu Sans Mono", MONO, y
  Text W / 2, py(210), "Any to 250", "CM", BOLD, fs(52), GOLD_, NAVY
  done "sizes"
End Sub

Sub face what$, f As integer, y As integer
  Text px(180), y, what$, "LT", SANS, fs(10), SKY, NAVY
  Text px(180), y + fs(10), "Hamburg 123", "LT", f, fs(20), RGB(white), NAVY
  Inc y, py(34)
End Sub

' ---------------------------------------------------------------- FONT and PRINT, each letter its own width and all the same
Sub widths_page
  heading "FONT and PRINT"
  RBox px(6), py(34), px(150), py(182), 8, SKY, CARD
  RBox px(164), py(34), px(150), py(182), 8, SKY, CARD
  Text px(14), py(40), "Their own widths", "LT", BOLD, fs(14), GOLD_, -1
  Text px(172), py(40), "All of one width", "LT", BOLD, fs(14), GOLD_, -1
  lines px(14), SANS
  lines px(172), MONO
  Font 1
  Colour RGB(white), RGB(black)
  Text W / 2, py(228), "FONT 10, 15 and PRINT: the file decides", "CM", SANS, fs(13), PALE, NAVY
  done "widths"
End Sub

Sub lines x As integer, f As integer
  Local integer i, y = py(60)
  Font f, fs(15)
  Colour RGB(white), CARD
  Print @(x, y) "iiiiiiiiii"
  Print @(x, y + py(16)) "MMMMMMMMMM"
  Print @(x, y + py(32)) "AVATAR To We"
  Print @(x, y + py(48)) "0123456789"
  Colour GOLD_, CARD
  For i = 1 To 4
    Print @(x, y + py(54 + 16 * i)) "FOR i=1 TO"; 10 ^ i
  Next
  Colour SKY, CARD
  Print @(x, y + py(136)) "Cr\232me \147ok\148 5 \128"
End Sub

' ---------------------------------------------------------------- MM.INFO(TEXT FIT ...)
Sub words_page
  Local string t$
  heading "Words that fit"
  t$ = "MM.INFO(TEXT FIT t$, pixels, font, size) says how many characters go into a width, up to a word's end."
  RBox px(6), py(34), px(150), py(116), 8, GOLD_, RGB(250, 244, 228)
  para t$, px(14), py(40), px(134), SERIF, fs(15), RGB(40, 24, 10)
  RBox px(164), py(34), px(150), py(116), 8, SKY, CARD
  para t$, px(172), py(40), px(134), SANS, fs(13), PALE
  RBox px(6), py(156), px(308), py(80), 8, RGB(90, 200, 120), RGB(10, 30, 16)
  code 0, "Do While t$ <> \q\q"
  code 1, "  n = MM.Info(text fit t$, wide, f, size)"
  code 2, "  Text x, y, Left$(t$, n), \qLT\q, f, size, c, -1"
  code 3, "  t$ = Mid$(t$, n + 1)"
  code 4, "  Inc y, size"
  code 5, "Loop"
  done "words"
End Sub

Sub code n As integer, s$
  Text px(12), py(160 + n * 12), s$, "LT", MONO, fs(11), RGB(140, 255, 160), -1
End Sub

Sub para s$, x As integer, y0 As integer, across As integer, f As integer, size As integer, c As integer
  Local string t$ = s$
  Local integer n, y = y0
  Do While t$ <> ""
    n = MM.Info(text fit t$, across, f, size)
    Text x, y, Left$(t$, n), "LT", f, size, c, -1
    t$ = Mid$(t$, n + 1)
    Inc y, size
  Loop
End Sub

' ---------------------------------------------------------------- all of it together
Sub weather_page
  Local integer i, x, y, x0, y0
  Local float v(8) = (12, 10.5, 13, 19, 22, 21.5, 18.5, 15, 13)
  heading "Z\252rich, today"
  RBox px(6), py(34), px(122), py(92), 8, SKY, CARD
  Text px(68), py(62), "21.5\176", "CM", BOLD, fs(38), RGB(white), -1
  Text px(67), py(90), "feels like 23\176", "CM", SANS, fs(13), GOLD_, -1
  Text px(67), py(110), "Sunny spells", "CM", SERIF, fs(17), PALE, -1
  RBox px(134), py(34), px(180), py(92), 8, SKY, CARD
  row 48, "Wind", "14 km/h", "SW"
  row 69, "Humidity", "58 %", "falling"
  row 90, "Pressure", "1021 hPa", "steady"
  row 111, "Coffee", "4.50 \128", "always"
  RBox px(6), py(132), px(308), py(104), 8, SKY, CARD
  ' the chart, its scale's name turned
  Text px(10), py(180), "\176C today", "LMU", SANS, fs(13), GOLD_, -1
  For i = 0 To 3
    y = py(218 - (i * 5 + 2) * 4.6)
    Line px(42), y, px(306), y, 1, RGB(60, 80, 140)
    Text px(38), y, Str$(10 + i * 5), "RM", SANS, fs(12), PALE, -1
  Next
  For i = 0 To 8
    x = px(50 + i * 30)
    y = py(218 - (v(i) - 8) * 4.6)
    If i > 0 Then
      Line x0, y0, x, y, 2, GOLD_
    EndIf
    Text x, py(219), Str$(i * 3, 2, 0, "0") + ":00", "CT", SANS, fs(11), PALE, -1
    x0 = x
    y0 = y
  Next
  For i = 0 To 8
    Circle px(50 + i * 30), py(218 - (v(i) - 8) * 4.6), fs(3), 1, 1, RGB(white), RGB(230, 90, 60)
  Next
  done "weather"
End Sub

Sub row y As integer, a$, b$, c$
  Text px(140), py(y), a$, "LM", SANS, fs(14), PALE, -1
  Text px(264), py(y), b$, "RM", BOLD, fs(15), RGB(white), -1
  Text px(309), py(y), c$, "RM", SANS, fs(12), SKY, -1
End Sub

' ---------------------------------------------------------------- each page's beginning and end
Sub heading s$
  CLS NAVY
  Text W / 2, py(17), s$, "CM", SERIF, fs(26), RGB(white), NAVY
End Sub

Sub done s$
  If saving Then
    Inc shot
    Save image "B:/ttf/demo" + Str$(shot) + "_" + s$ + ".bmp"
  Else
    Local integer t = Timer
    Do While Inkey$ = "" And Timer - t < 10000 : Loop
  EndIf
End Sub
