' nn_digits.bas - draw a digit, and a neural network says which it is.
'
' The network has 784 inputs (a 28 x 28 picture), 64 hidden units and 10 outputs, one for each digit. It was
' trained on the MNIST digits by train_digits.py on a PC, and runs here with MATH as it is: V_MULT, C_ADD, CLAMP
' and MATH(MAX. Its weights are read from nn_digits.bin, beside this program.
'
' Draw with the mouse's left button, or move with the cursor keys and draw with SPACE. The right button or C
' clears the grid, S saves the screen as nn_digits.bmp, and Q ends the program.
' RUN "nn_digits", TEST checks the network on 200 of MNIST's test digits (nn_dtest.bin and nn_dtest.txt).
'
' MNIST: Yann LeCun, Corinna Cortes and Christopher J.C. Burges, Creative Commons Attribution-Share Alike 3.0.
'
' The PicoMite's, from the Colour Maximite 2's apps/nn (a545aac): its mouse is DEVICE(MOUSE n, ...) on the channel
' MM.INFO(USB n) gives for it, and on a VGA or HDMI screen the program uses MODE 3 for its colours. Its weights take
' about 400 KB, so it needs a PicoMite with PSRAM (a PicoMitePC3, for one); keep it with its files on B:, the SD card.
Option Explicit
Option Base 0
Dim w1(783,63), b1(63), w2(63,9), b2(9)  ' the weights, (inputs, outputs) as MATH V_MULT takes them, and biases
Dim x(783), h(63), y(9), p(9)            ' the input, the hidden layer, the outputs and their probabilities
Dim gp(29,29)                            ' the drawing, 0 to 1, with a border of 0 all round: gp(x + 1, y + 1)
Dim tg(27,27)                            ' a test digit
Dim buf%(4096)                           ' a LONGSTRING: 32 KB of a file at a time
Dim integer best, cell, gx, gy, rx
Dim dir$, t0

dir$ = MM.Info(Current)
Do While Len(dir$) > 0 And Right$(dir$, 1) <> "/" : dir$ = Left$(dir$, Len(dir$) - 1) : Loop
' A PicoMite's VGA or HDMI screen starts in MODE 1, which has two colours: MODE 3 (640 x 480, 16 colours) shows the
' greys. Its LCD panels show every colour as it is; an RP2040 has no MODE 3 and stays in MODE 1.
On Error Skip 1
Mode 3

t0 = Timer
Open dir$ + "nn_digits.bin" For Input As #1
ReadBytes 1, Peek(VarAddr w1()), 784 * 64 * 8
ReadBytes 1, Peek(VarAddr b1()), 64 * 8
ReadBytes 1, Peek(VarAddr w2()), 64 * 10 * 8
ReadBytes 1, Peek(VarAddr b2()), 10 * 8
Close #1
Print "nn_digits: 50,890 weights read in"; Int(Timer - t0); " ms"

If UCase$(MM.CmdLine$) = "TEST" Then RunTest : End
Interactive
End

' n% bytes of the open file #fn% into memory at a%: through the LONGSTRING buf%(), 32 KB at a time
Sub ReadBytes(fn%, a%, n%)
  Local integer done, k
  Do While done < n%
    k = Min(n% - done, 32768)
    If LInput(buf%(), fn%, k) <> k Then Error "The file is too short"
    Memory Copy Peek(VarAddr buf%()) + 8, a% + done, k
    done = done + k
  Loop
End Sub

' The network: x() in, y() out, best the digit with the largest output, p() the probabilities
Sub Classify
  Local m, i
  Math V_Mult w1(), x(), h()
  Math C_Add h(), b1(), h()
  Math Clamp h(), 0, 1E18, h()            ' ReLU: the negatives made 0
  Math V_Mult w2(), h(), y()
  Math C_Add y(), b2(), y()
  m = Math(Max y(), best)
  For i = 0 To 9 : p(i) = Exp(y(i) - m) : Next   ' softmax: e^y over the sum of them
  Math Scale p(), 1 / Math(Sum p()), p()
End Sub

' The drawing made into the network's input as MNIST's digits were made: the larger side of the box around the ink
' made 20 pixels, and the centre of mass put at (14, 14). train_digits.py's normalise() does the same.
Sub Normalise
  Local integer x0 = 99, x1 = -1, y0 = 99, y1 = -1, i, j, ix, iy
  Local m, cx, cy, sc, sx, sy, fx, fy, v
  For j = 1 To 28
    For i = 1 To 28
      v = gp(i, j)
      If v > 0.1 Then
        If i < x0 Then x0 = i
        If i > x1 Then x1 = i
        If j < y0 Then y0 = j
        If j > y1 Then y1 = j
      EndIf
      m = m + v : cx = cx + v * (i - 1) : cy = cy + v * (j - 1)
    Next
  Next
  If x1 < 0 Then Math Set 0, x() : Exit Sub
  sc = 20 / Max(x1 - x0 + 1, y1 - y0 + 1)
  cx = cx / m : cy = cy / m
  For j = 0 To 27
    For i = 0 To 27
      sx = cx + (i - 14) / sc + 1 : sy = cy + (j - 14) / sc + 1
      ix = Int(sx) : iy = Int(sy)
      If ix < 0 Or ix > 28 Or iy < 0 Or iy > 28 Then
        x(j * 28 + i) = 0
      Else
        fx = sx - ix : fy = sy - iy
        x(j * 28 + i) = (1 - fx) * (1 - fy) * gp(ix, iy) + fx * (1 - fy) * gp(ix + 1, iy) + (1 - fx) * fy * gp(ix, iy + 1) + fx * fy * gp(ix + 1, iy + 1)
      EndIf
    Next
  Next
End Sub

' 200 of MNIST's test digits, placed as someone might draw them: how many it gets right, and how many answers are the
' PC's (train_digits.py's, through the same steps)
Sub RunTest
  Local integer k, i, j, lab, ref, right, same
  Local tn, t
  Open dir$ + "nn_dtest.bin" For Input As #2
  Open dir$ + "nn_dtest.txt" For Input As #3
  For k = 1 To 200
    ReadBytes 2, Peek(VarAddr tg()), 784 * 8
    For j = 0 To 27 : For i = 0 To 27 : gp(i + 1, j + 1) = tg(i, j) : Next : Next
    Input #3, lab, ref
    t = Timer
    Normalise
    Classify
    tn = tn + Timer - t
    If best = lab Then right = right + 1
    If best = ref Then same = same + 1
  Next
  Close #2 : Close #3
  Print "nn_digits:"; right; " of 200 test digits right;"; same; " answers the same as the PC's"
  Print "nn_digits: normalised and classified in"; Int(tn / 20 + 0.5) / 10; " ms a digit"
End Sub

' ---- drawing ------------------------------------------------------------------------------------------------------
Sub Interactive
  Local integer ms, mx, my, cx, cy, kx = 14, ky = 14, drew, k
  Local last, key$
  CLS
  cell = Min((MM.VRES - 100) \ 28, (MM.HRES \ 2) \ 28)
  gx = 20 : gy = 50 : rx = gx + 28 * cell + 40
  Text gx, 10, "Draw a digit: the left button or SPACE draws, the right button or C clears, Q ends"
  Box gx - 2, gy - 2, 28 * cell + 4, 28 * cell + 4, 1, RGB(GRAY)
  ShowGuess 0
  ms = MouseChan()
  If ms >= 0 Then
    GUI Cursor On 1 : GUI Cursor Link Mouse
  Else
    GUI Cursor On 1, gx + kx * cell + cell \ 2, gy + ky * cell + cell \ 2
  EndIf
  Do
    If ms >= 0 Then
      mx = Device(Mouse ms, X) : my = Device(Mouse ms, Y)
      If Device(Mouse ms, L) Then
        If mx >= gx And my >= gy Then
          cx = (mx - gx) \ cell : cy = (my - gy) \ cell
          If cx < 28 And cy < 28 Then Paint cx, cy : drew = 1
        EndIf
      ElseIf drew Then
        Normalise : Classify : ShowGuess 1 : drew = 0
      EndIf
      If Device(Mouse ms, R) Then ClearGrid
    EndIf
    key$ = Inkey$
    If key$ <> "" Then
      k = Asc(UCase$(key$))
      If k = 128 Then ky = Max(ky - 1, 0)
      If k = 129 Then ky = Min(ky + 1, 27)
      If k = 130 Then kx = Max(kx - 1, 0)
      If k = 131 Then kx = Min(kx + 1, 27)
      If k >= 128 And k <= 131 Then GUI Cursor gx + kx * cell + cell \ 2, gy + ky * cell + cell \ 2
      If k = 32 Then Paint kx, ky : Normalise : Classify : ShowGuess 1
      If k = 67 Then ClearGrid
      If k = 83 Then Save Image dir$ + "nn_digits.bmp"
      If k = 81 Then Exit Do
    EndIf
    If drew And Timer - last > 400 Then Normalise : Classify : ShowGuess 1 : last = Timer
  Loop
  GUI Cursor Off
  CLS
End Sub

' A pen two cells wide: the cell itself 1, its four neighbours 0.7, the corners 0.3 (never made lighter)
Sub Paint(cx, cy)
  Local integer i, j
  Local v
  For j = -1 To 1
    For i = -1 To 1
      If cx + i >= 0 And cx + i < 28 And cy + j >= 0 And cy + j < 28 Then
        v = Choice(i = 0 And j = 0, 1, Choice(i = 0 Or j = 0, 0.7, 0.3))
        If v > gp(cx + i + 1, cy + j + 1) Then
          gp(cx + i + 1, cy + j + 1) = v
          Box gx + (cx + i) * cell, gy + (cy + j) * cell, cell, cell, 1, RGB(255 * v, 255 * v, 255 * v), RGB(255 * v, 255 * v, 255 * v)
        EndIf
      EndIf
    Next
  Next
End Sub

Sub ClearGrid
  Math Set 0, gp()
  Box gx, gy, 28 * cell, 28 * cell, 1, RGB(BLACK), RGB(BLACK)
  ShowGuess 0
End Sub

' The ten probabilities as bars, and the network's answer large; with show% = 0, empty
Sub ShowGuess(show%)
  Local integer d, lh = 28 * cell \ 12, w = MM.HRES - rx - 60
  Local c
  For d = 0 To 9
    Text rx, gy + d * lh + 2, Str$(d)
    c = Choice(d = best, RGB(GREEN), RGB(GRAY))
    Box rx + 20, gy + d * lh, w, lh - 4, 1, RGB(BLACK), RGB(BLACK)
    If show% Then Box rx + 20, gy + d * lh, Max(1, p(d) * w), lh - 4, 1, c, c
  Next
  Box rx, gy + 10 * lh, MM.HRES - rx, 2 * lh, 1, RGB(BLACK), RGB(BLACK)
  If show% Then Text rx + 20, gy + 10 * lh + 4, "It's a " + Str$(best) + Str$(Int(p(best) * 100 + 0.5), 4) + "%", "LT", 1, 2, RGB(GREEN)
End Sub

' The mouse's channel, 1 to 4 (MM.INFO(USB n) is 2 for a USB mouse), or -1 if there is none
Function MouseChan()
  Local integer n
  MouseChan = -1
  For n = 1 To 4
    On Error Skip 1
    If MM.Info(USB n) = 2 Then MouseChan = n : Exit Function
  Next
End Function
