' ttfctx.bas: TrueType fonts and SAVE CONTEXT, LOAD CONTEXT and FILES, which put the memory's map back as it was
Option Explicit
Option Default None
Dim integer good, bad, w, h0, h1, i
Dim string f$
h0 = MM.Info(heap)
LOAD FONT "DejaVuSans", 9, 20
w = MM.Info(text width "Hello, world", 9)
h1 = MM.Info(heap)
' ---- the same fonts then and now ----
SAVE CONTEXT
LOAD CONTEXT
is "the font is there", MM.Info(text width "Hello, world", 9) = w, ""
is "no memory lost", Abs(h1 - MM.Info(heap)) < 5000, Str$(h1 - MM.Info(heap))
' ---- another font since ----
SAVE CONTEXT
LOAD FONT "DejaVuSerif", 10, 30
LOAD CONTEXT
is "all gone", lost(9) And lost(10), ""
is "their memory given back", h0 - MM.Info(heap) < 6000, Str$(h0 - MM.Info(heap))
LOAD FONT "DejaVuSans", 9, 20
is "and loaded again", MM.Info(text width "Hello, world", 9) = w, ""
' ---- a font loaded since, none before ----
Font close all
SAVE CONTEXT
LOAD FONT "DejaVuSans", 9, 20
LOAD CONTEXT
is "gone, none before", lost(9), ""
is "nothing lost", h0 - MM.Info(heap) < 6000, Str$(h0 - MM.Info(heap))
' ---- FILES saves and loads one itself ----
LOAD FONT "DejaVuSans", 9, 20
Font 9
h1 = MM.Info(heap)
For i = 1 To 3
  Files "*.bas"
Next
is "there after FILES", MM.Info(text width "Hello, world", 9) = w, ""
is "and FONT is 1, as FILES leaves it", MM.Info(font) = 1, Str$(MM.Info(font))
Font 9
is "no memory lost by it", Abs(h1 - MM.Info(heap)) < 5000, Str$(h1 - MM.Info(heap))
Font 1
Font close all
is "all given back", h0 - MM.Info(heap) < 6000, Str$(h0 - MM.Info(heap))
Print
Print good; " right,"; bad; " wrong"
Print "DONE"
End

Function lost(n As integer) As integer
  Local integer x
  On error skip 1
  x = MM.Info(text width "Hello", n)
  lost = MM.Errno <> 0 Or x <> Int(w * 0.4)             ' (font 9 has a built in one, 8 wide)
  On error clear
  If n = 9 Then
    lost = MM.Info(text width "Hello", 9) = 40
  EndIf
End Function

Sub is what$, ok As integer, v$
  If ok Then
    Inc good
  Else
    Inc bad
    Print "WRONG: "; what$; "  ["; v$; "]"
  EndIf
End Sub
