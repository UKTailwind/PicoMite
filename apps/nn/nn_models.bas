' nn_models.bas - TinyMaix's example models run by nn.mod, each answer named, timed and checked against the PC's.
'
' Needs nn.mod and the models folder made by make.py --ref (the models, the pictures as raw bytes, the PC's outputs
' as .ref files and the labels) in B:/nn/models (the SD card). Each picture's bytes are made 0 to 1 and given to the model; its
' outputs are compared with the PC's, which ran the same model on the same bytes (apps/nn/ref/nnref.c).
' RUN "nn_models", n runs each model n times and gives the time of the last run (default 3).
Option Explicit
Option Base 0
Dim m$, pic$, dir$, lab$
Dim integer w, h, c, n, i, k, best, runs, bad
Dim t, d, worst

dir$ = "B:/nn/models/"
runs = Val(MM.CmdLine$) : If runs < 1 Then runs = 3
USER LOAD "B:/nn/nn"
Print "model      picture   in           answer                          p       ms   largest difference"
Do
  Read m$, pic$
  If m$ = "" Then Exit Do
  USER MODEL dir$ + m$ + ".tmdl"
  USER INFO w, h, c, n
  Dim x(w * h * c - 1), y(n - 1), r(n - 1), e(n - 1)
  USER READ dir$ + m$ + "_" + pic$ + ".raw", x(), BYTE
  Math Scale x(), 1 / 255, x()
  For k = 1 To runs : USER RUN x(), y() : Next
  USER READ dir$ + m$ + "_" + pic$ + ".ref", r(), DOUBLE
  Math C_Sub y(), r(), e()
  d = Max(Math(Max e()), -Math(Min e()))
  worst = Max(worst, d)
  t = Math(Max y(), best)
  t = USER(TIME)
  lab$ = Label$(m$, best)
  Print Left$(m$ + Space$(10), 10); " "; Left$(pic$ + Space$(9), 9); " "; Left$(Str$(w) + "x" + Str$(h) + "x" + Str$(c) + Space$(12), 12); " ";
  Print Left$(Str$(best) + " " + lab$ + Space$(31), 31); Str$(y(best), 2, 3); Str$(t, 6, 1); "   "; Str$(d)
  If d > 0 Then bad = bad + 1
  Erase x(), y(), r(), e()
Loop
USER CLOSE
Print "nn_models:"; bad; " of the outputs' sets differ from the PC's; the largest difference"; worst
End

' The name of answer k of model m$
Function Label$(m$, k)
  Local integer i
  Local s$
  Select Case m$
    Case "mnist" : Label$ = "the digit " + Str$(k)
    Case "vww96" : Label$ = Choice(k, "a person", "no person")
    Case Else
      Open dir$ + m$ + ".txt" For Input As #1
      For i = 0 To k : Line Input #1, s$ : Next
      Close #1
      Label$ = Left$(s$, 24)
  End Select
End Function

Data "mnist", "2", "cifar10", "20-7", "cifar10", "478-5", "cifar10", "51-8", "cifar10", "68-3", "cifar10", "75-2"
Data "cifar10", "94-4", "vww96", "0250", "vww96", "0384", "vww96", "0389", "vww96", "1111", "vww96", "1943"
Data "vww96", "2992", "mbnet128", "tiger", "", ""
