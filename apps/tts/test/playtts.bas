' playtts.bas - PLAY TTS on a board: it speaks for about a minute. Needs OPTION AUDIO, and tts.mod and the gb, us and de
' voices in A:/tts or B:/tts; with sql.mod in A:/sql or B:/sql it speaks through a query too.
Option Explicit
Option Default None
Dim Integer tests, pass, said, n, order(10), a%(200), i, free0, free1, ticks
Dim Float t, t0, t1, gap, idle, late
Dim String m$

Sub Check(n$, good As Integer)
  Inc tests
  If good Then
    Inc pass
    Print "ok    "; n$
  Else
    Print "WRONG "; n$
  EndIf
End Sub

Sub Fails(n$, want$)          ' the command before it was to fail with an error that holds want$
  m$ = MM.ErrMsg$
  Check n$ + ": " + m$, MM.Errno <> 0 And Instr(m$, want$) > 0
  On Error Clear
End Sub

Sub S1
  Inc said : order(said) = 1
End Sub
Sub S2
  Inc said : order(said) = 2
End Sub
Sub S3
  Inc said : order(said) = 3
End Sub
Sub Tick
  Local Float x = Timer
  If ticks Then If Abs(x - t1 - 20) > late Then late = Abs(x - t1 - 20)
  t1 = x : Inc ticks
End Sub

Sub Count(s$, most As Float)    ' what BASIC does while the sound is s$, for most ms at most
  Local Float x, was = Timer
  n = 0 : gap = 0 : t0 = was
  Do While MM.Info(SOUND) = s$
    Inc n : x = Timer
    If x - was > gap Then gap = x - was
    was = x
    If x - t0 > most Then Exit Do
  Loop
  t = Timer - t0
End Sub

Sub Listen
  Count "TTS", 60000
End Sub

free0 = MM.Info(HEAP)
Count "OFF", 2000
idle = n / t
Print "      no speech: longest hold-up "; Str$(gap, 0, 2); " ms"

t = Timer
Play TTS "Hello. This is the PicoMite speaking, on the 26th of December 2026. How are you today?", S1
Print "      the first PLAY TTS took "; Str$(Timer - t, 0, 1); " ms"
Check "MM.INFO(SOUND) is TTS at once", MM.Info(SOUND) = "TTS"
Listen
Print "      "; Str$(t / 1000, 0, 2); " s; BASIC ran at "; Str$(100 * n / t / idle, 0, 1); "% of its speed; longest hold-up "; Str$(gap, 0, 2); " ms"
Pause 1
Check "its interrupt", said = 1 And order(1) = 1

said = 0
t = Timer
Play TTS "One.", S1
Play TTS "Two.", S2
Play TTS Voice "de", 120, 90
Play TTS "Drei.", S3
Play TTS Voice "gb"
Print "      three more and two voices: "; Str$(Timer - t, 0, 1); " ms"
Listen : Pause 1
Check "three in turn, two voices", said = 3 And order(1) = 1 And order(2) = 2 And order(3) = 3

said = 0
Play TTS "This will be stopped before it has all been said, and nobody will hear the end of it.", S2
Play TTS "Nor will anybody hear this.", S3
Pause 1500
Play Stop
Pause 1
Check "PLAY STOP", MM.Info(SOUND) = "OFF"
Check "and the interrupt of what was being said", said = 1 And order(1) = 2

Play TTS "This stops for a second, and then it goes on from where it was."
Pause 1000
Play Pause
Check "PLAY PAUSE", MM.Info(SOUND) = "PAUSED TTS"
Pause 1000
Check "it waits", MM.Info(SOUND) = "PAUSED TTS"
Play Resume
Check "PLAY RESUME", MM.Info(SOUND) = "TTS"
Play Volume 40, 40
Listen
Play Volume 100, 100

LongString Clear a%()
For i = 1 To 4
  LongString Append a%(), "This is a long string, sentence number " + Str$(i) + ", which goes on for a while so that all of it is longer than BASIC's strings are. "
Next
Print "      a LONGSTRING of"; LLen(a%())
Play TTS Voice "us", 200
Play TTS a%()
ticks = 0 : late = 0
SetTick 20, Tick
Listen
SetTick 0, 0
Check "a LONGSTRING", t > 8000
Print "      "; Str$(t / 1000, 0, 2); " s; a SETTICK of 20 ms was late by "; Str$(late, 0, 2); " ms at most"
Play TTS Voice "gb"

Open "playtts.txt" For Output As #1
Print #1, "This is read from a file."
Print #1, "It has two lines."
Close #1
said = 0
Play TTS File "playtts.txt", S1
Kill "playtts.txt"
Listen : Pause 1
Check "PLAY TTS FILE", said = 1 And t > 2000

On Error Skip : Play TTS File "none.txt"
Fails "a file there is not", "Cannot open"
On Error Skip : Play TTS Voice "xx"
Fails "a voice there is not", "There is no voice xx"
On Error Skip : Play TTS Voice "gb", 900
Fails "a speed there is not", "900"
Play TTS "While it speaks, another sound is refused."
On Error Skip : Play Tone 440, 440, 100
Fails "PLAY TONE while it speaks", "in use for TTS"
Listen
Play Tone 440, 440, 300
On Error Skip : Play TTS "No."
Fails "PLAY TTS during a tone", "in use for TONE"
Pause 400
Check "and the tone is over", MM.Info(SOUND) = "OFF"

If MM.Info(EXISTS FILE "A:/sql/sql.mod") Or MM.Info(EXISTS FILE "B:/sql/sql.mod") Then
  Play TTS "This is said while a database counts to ten thousand, and it should be heard without a gap."
  SQL Open ":memory:", 1024      ' (its usual 2 MB do not fit beside the speech)
  t = Timer
  SQL Query "WITH RECURSIVE c(x) AS (SELECT 1 UNION ALL SELECT x + 1 FROM c WHERE x < 10000) SELECT sum(x) FROM c"
  i = SQL(NEXT)
  Check "SQL while it speaks", SQL(1) = 50005000
  Print "      the query took "; Str$(Timer - t, 0, 1); " ms"
  SQL Close
  Check "SQL CLOSE leaves it speaking", MM.Info(SOUND) = "TTS"
  Listen
EndIf

free1 = MM.Info(HEAP)
Play TTS Close
Print "      free: "; free0; " before, "; free1; " with it, "; MM.Info(HEAP); " after PLAY TTS CLOSE"
Check "PLAY TTS CLOSE gives the memory back", MM.Info(HEAP) > free0 - 8192
Play TTS "And again."
Check "and the next one loads it again", MM.Info(SOUND) = "TTS"
Listen
Print pass; " of"; tests; " as they should be"
End
