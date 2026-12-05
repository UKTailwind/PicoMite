' RC8 regression: RAM FILE LOAD must not clear the running BASIC runtime.
' Copy this file and rc8_ram_payload.bas to B:/ on an RP2350 with PSRAM.
' Uses a free RAM slot (1-4), never overwrites an occupied slot.
Option EXPLICIT
Dim Integer slot, i, firstval, nextval, result, failures, checks, marker
Dim String firstline, nextline
If MM.Info(PSRAM SIZE) = 0 Then
  Print "SKIP: PSRAM required"
  End
EndIf
For i = 1 To 4
  If slot = 0 And Peek(WORD MM.Info(FLASH ADDRESS i + 3)) = 0 Then slot = i
Next i
If slot = 0 Then
  Print "SKIP: no free RAM slot 1-4"
  End
EndIf
Print "RC8 RAM FILE LOAD slot"; slot
Open "B:/rc8_ram_payload.bas" For Input As #1
Line Input #1, firstline
Restore sampledata
Read firstval
marker = 1234
Gosub loadcheck
Check "GOSUB return", marker, 1235
Check "FUNCTION return", result, 42
Check "DATA before load", firstval, 17
Read nextval
Check "DATA after load", nextval, 29
Line Input #1, nextline
Close #1
Check "file position before load", firstline = "PRINT " + Chr$(34) + "RC8 PAYLOAD OK" + Chr$(34), 1
Check "open file survives load", nextline = "END", 1
Check "slot contains program", Peek(BYTE MM.Info(FLASH ADDRESS slot + 3)), 1
Print "Checks:"; checks; " failures:"; failures
If failures = 0 Then
  Print "RC8 RAM FILE LOAD PASS"
Else
  Print "RC8 RAM FILE LOAD FAIL"
EndIf
Print "At prompt: RAM RUN "; Str$(slot)
Print "After payload test: RAM ERASE "; Str$(slot)
End

loadcheck:
  result = LoadProbe(20)
  marker = marker + 1
Return

sampledata:
Data 17, 29

Function LoadProbe(v As Integer) As Integer
  Local Integer keep
  keep = 22
  LoadSlot
  LoadProbe = v + keep
End Function

Sub LoadSlot
  Local Integer keep
  keep = 99
  RAM FILE LOAD slot, "B:/rc8_ram_payload.bas"
  Check "SUB local survives load", keep, 99
End Sub

Sub Check(what$, got As Integer, want As Integer)
  checks = checks + 1
  If got = want Then
    Print "ok: "; what$
  Else
    Print "FAIL: "; what$; " got"; got; " expected"; want
    failures = failures + 1
  EndIf
End Sub
