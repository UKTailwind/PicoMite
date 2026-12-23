' nn_xor.bas - a small neural network learns XOR while you watch.
'
' XOR is 1 when exactly one of its two inputs is 1. No single straight line separates those answers, so the network
' needs a hidden layer: 2 inputs, 4 hidden units and 1 output, each a sigmoid. It is trained by backpropagation,
' written in BASIC with the MATH commands for neural networks (SIGMOID and V_OUTER) beside V_MULT, C_ADD, C_SUB,
' C_MUL, SCALE and M_TRANSPOSE.
'
' The square on the left is the network's answer for every input from (0,0) to (1,1): blue for 0, yellow for 1. Its
' corners are the four examples it learns from. On the right, its error falls as it learns.
' RUN "nn_xor", SHOT saves the finished screen as nn_xor.bmp and ends without waiting for a key.
' The PicoMite's, from the Colour Maximite 2's apps/nn (a545aac): the same but for MODE 3 below.
Option Explicit
Option Base 0
Const ROUNDS = 1500, EVERY = 50, RATE = 1, N = 32
Dim xs(1,3) = (0,0, 0,1, 1,0, 1,1), ts(3) = (0,1,1,0)
Dim w1(1,3), b1(3), w2(3,0), b2(0), w2t(0,3)
Dim xv(1), hv(3), yv(0), d2(0), d1(3), g1(3), g2(0), dw1(1,3), dw2(3,0), tv(0)
Dim integer i, j, r, s, sq, ex, ey, ew, eh, px, py
Dim err, dir$

On Error Skip 1
Math Sigmoid hv(), hv()
If MM.Errno Then Print "nn_xor needs MATH SIGMOID and MATH V_OUTER, which this firmware does not have" : End
' A PicoMite's VGA or HDMI screen starts in MODE 1, which has two colours: MODE 3 (640 x 480, 16 colours) shows the
' blue and the yellow. Its LCD panels show every colour as it is; an RP2040 has no MODE 3 and stays in MODE 1.
On Error Skip 1
Mode 3

dir$ = MM.Info(Current)
Do While Len(dir$) > 0 And Right$(dir$, 1) <> "/" : dir$ = Left$(dir$, Len(dir$) - 1) : Loop

' The starting weights: small and different from each other, the same every time
For i = 0 To 1 : For j = 0 To 3 : w1(i,j) = Sin((i * 4 + j + 1) * 1.7) : Next : Next
For j = 0 To 3 : w2(j,0) = Sin((j + 100) * 1.7) : Next

CLS
sq = Min(MM.VRES - 80, MM.HRES \ 2 - 40) \ N * N
ex = sq + 80 : ey = 40 : ew = MM.HRES - ex - 20 : eh = sq
Text 20, 10, "A network learns XOR: blue is 0, yellow is 1"
Box ex, ey, ew, eh, 1, RGB(GRAY)
Text ex, ey + eh + 6, "its error, from round 0 to " + Str$(ROUNDS)
ShowNet 0

For r = 1 To ROUNDS
  err = 0
  For s = 0 To 3
    xv(0) = xs(0,s) : xv(1) = xs(1,s) : tv(0) = ts(s)
    Forward
    ' the output's error times the sigmoid's slope, y * (1 - y)
    Math C_Sub yv(), tv(), d2()
    err = err + d2(0) * d2(0)
    Math Scale yv(), -1, g2() : Math Add g2(), 1, g2() : Math C_Mul g2(), yv(), g2()
    Math C_Mul d2(), g2(), d2()
    ' the hidden layer's: the output's error back through w2, times h * (1 - h)
    Math M_Transpose w2(), w2t()
    Math V_Mult w2t(), d2(), d1()
    Math Scale hv(), -1, g1() : Math Add g1(), 1, g1() : Math C_Mul g1(), hv(), g1()
    Math C_Mul d1(), g1(), d1()
    ' each weight moved against its share of the error
    Math V_Outer hv(), d2(), dw2() : Math Scale dw2(), -RATE, dw2() : Math C_Add w2(), dw2(), w2()
    Math V_Outer xv(), d1(), dw1() : Math Scale dw1(), -RATE, dw1() : Math C_Add w1(), dw1(), w1()
    Math Scale d2(), -RATE, d2() : Math C_Add b2(), d2(), b2()
    Math Scale d1(), -RATE, d1() : Math C_Add b1(), d1(), b1()
  Next
  ' the error: the mean of the four squared errors, 0 to 0.3 on the graph
  i = ex + r * ew \ ROUNDS : j = ey + eh - Min(err / 4 / 0.3, 1) * eh
  If r > 1 Then Line px, py, i, j, 1, RGB(YELLOW)
  px = i : py = j
  If r Mod EVERY = 0 Then ShowNet r
Next

For s = 0 To 3
  xv(0) = xs(0,s) : xv(1) = xs(1,s)
  Forward
  Text sq + 80, ey + eh + 30 + s * 16, Str$(xs(0,s)) + " XOR " + Str$(xs(1,s)) + " = " + Str$(ts(s)) + ": the network says " + Str$(yv(0), 1, 3)
Next
If UCase$(MM.CmdLine$) = "SHOT" Then Save Image dir$ + "nn_xor.bmp" : End
Text 20, MM.VRES - 20, "Press any key"
Do While Inkey$ = "" : Loop
CLS
End

' The network: xv() in, hv() the hidden layer, yv() out
Sub Forward
  Math V_Mult w1(), xv(), hv() : Math C_Add hv(), b1(), hv() : Math Sigmoid hv(), hv()
  Math V_Mult w2(), hv(), yv() : Math C_Add yv(), b2(), yv() : Math Sigmoid yv(), yv()
End Sub

' The network's answer at N x N points of the square, and the four examples at its corners, each filled with the
' answer it should give
Sub ShowNet(round%)
  Local integer a, b, c = sq \ N
  Local o
  For b = 0 To N - 1
    For a = 0 To N - 1
      xv(0) = a / (N - 1) : xv(1) = 1 - b / (N - 1)
      Forward
      o = yv(0)
      Box 20 + a * c, 40 + b * c, c, c, 1, RGB(255 * o, 255 * o, 255 * (1 - o)), RGB(255 * o, 255 * o, 255 * (1 - o))
    Next
  Next
  For a = 0 To 3
    Circle 30 + xs(0,a) * (sq - 20), 50 + (1 - xs(1,a)) * (sq - 20), 9, 2, 1, RGB(WHITE), Choice(ts(a), RGB(YELLOW), RGB(BLUE))
  Next
  Text 20, 40 + sq + 6, "round" + Str$(round%, 5) + "  "
End Sub
