' pull.bas: GIT PULL when only the case of a name changes, and when the transfer breaks (issue #189), with GitHub played by
' files of the A: drive and the module's test build: fakegh.py makes both and says where they go. From the CMM2's
' apps/git/test, run here on both drives. Neither tells README.txt from Readme.txt; on A: a file keeps its old
' capitals until its text changes
OPTION EXPLICIT
OPTION DEFAULT NONE
CONST BIG$ = "A:/fakegh/cdaa98e76d64"
DIM INTEGER pass, fail
DIM STRING w$
Pulls "A:"
Pulls "B:"
DRIVE "A:"
PRINT pass; " passed,"; fail; " failed"
END

SUB Pulls d$
  w$ = d$ + "/g189"
  Wipe
  MKDIR w$
  DRIVE d$
  CHDIR w$
  At "1"
  GIT CLONE "t/proj", "main"
  CHDIR w$ + "/proj"
  PRINT "---- "; d$; " 1: Readme.txt became README.txt, Docs/guide.txt Docs/GUIDE.txt with a new text"
  At "2"
  GIT PULL
  Check "the readme is there", First$("README.txt"), "the readme"
  Check "one file, its name", Shown$("README.TXT", ""), CHOICE(d$ = "A:", "Readme.txt", "README.txt")
  Check "the guide is the second edition", First$("Docs/GUIDE.txt"), "the guide, second edition"
  Check "one file, its name", Shown$("GUIDE.TXT", "Docs/"), "GUIDE.txt"
  Check "nothing counted as changed", STR$(MM.INFO(GIT STATUS)), "0"
  PRINT "---- "; d$; " 2: the connection lost in the middle of big.txt"
  At "3"
  Swap BIG$ + ".cut"
  ON ERROR SKIP
  GIT PULL
  PRINT "  "; MM.ERRMSG$
  ON ERROR CLEAR
  Check "big.txt is the old one", First$("big.txt"), "line 1 of the big file"
  Check "whole", STR$(MM.INFO(FILESIZE "big.txt")), "10266"
  Check "nothing counted as changed", STR$(MM.INFO(GIT STATUS)), "0"
  Swap BIG$ + ".bad"
  ON ERROR SKIP
  GIT PULL
  PRINT "  "; MM.ERRMSG$
  ON ERROR CLEAR
  Check "a damaged one: big.txt is the old one", First$("big.txt"), "line 1 of the big file"
  Check "nothing counted as changed", STR$(MM.INFO(GIT STATUS)), "0"
  Swap BIG$ + ".whole"
  GIT PULL
  Check "the whole one: big.txt is the new one", First$("big.txt"), "LINE 1 OF THE BIG FILE, CHANGED"
  Check "nothing counted as changed", STR$(MM.INFO(GIT STATUS)), "0"
  PRINT "---- "; d$; " 3: README.txt changed here, readme.txt new on GitHub; NOTES.TXT and SAME.TXT new here"
  Make "README.txt", "the readme, changed here"
  Make "NOTES.TXT", "my notes"
  Make "SAME.TXT", "the same"
  At "4"
  GIT PULL
  Check "the readme changed here is kept", First$("readme.txt"), "the readme, changed here"
  Check "GitHub's is beside it", First$("readme.txt.remote"), "the readme, changed on GitHub"
  Check "the notes made here are kept", First$("notes.txt"), "my notes"
  Check "GitHub's are beside them", First$("notes.txt.remote"), "GitHub's notes"
  Check "the same text on both sides", First$("same.txt"), "the same"
  Check "keep.bas is deleted", STR$(MM.INFO(EXISTS FILE "keep.bas")), "0"
  Check "the two changed here count as changed", STR$(MM.INFO(GIT STATUS)), "2"
  Check "no temporary file left", STR$(MM.INFO(EXISTS FILE ".cmm2git.part")), "0"
  GIT CLOSE
  Wipe
END SUB
SUB At n$
  Del "A:/fakegh/main"
  COPY "A:/fakegh/main." + n$ TO "A:/fakegh/main"
END SUB
SUB Swap f$
  Del BIG$
  COPY f$ TO BIG$
END SUB
SUB Del n$
  IF MM.INFO(EXISTS FILE n$) THEN KILL n$
END SUB
' the folder this makes, w$, and what is in it
SUB Wipe
  DRIVE LEFT$(w$, 2)
  CHDIR "/"
  WipeDir w$ + "/proj/Docs"
  WipeDir w$ + "/proj"
  WipeDir w$
END SUB
SUB WipeDir p$
  LOCAL STRING f$
  IF NOT MM.INFO(EXISTS DIR p$) THEN EXIT SUB
  DO
    f$ = DIR$(p$ + "/*", FILE)
    IF f$ = "" THEN EXIT DO
    KILL p$ + "/" + f$
  LOOP
  RMDIR p$
END SUB
SUB Make n$, t$
  OPEN n$ FOR OUTPUT AS #1
  PRINT #1, t$
  CLOSE #1
END SUB
FUNCTION First$(n$)
  IF NOT MM.INFO(EXISTS FILE n$) THEN
    First$ = "(no file)"
    EXIT FUNCTION
  ENDIF
  OPEN n$ FOR INPUT AS #1
  IF NOT EOF(#1) THEN LINE INPUT #1, First$
  CLOSE #1
END FUNCTION
' the names of n$ in the folder d$, whatever their capitals
FUNCTION Shown$(n$, d$)
  LOCAL STRING f$ = DIR$(d$ + "*", FILE)
  DO WHILE f$ <> ""
    IF UCASE$(f$) = n$ THEN Shown$ = Shown$ + CHOICE(Shown$ = "", "", ", ") + f$
    f$ = DIR$()
  LOOP
END FUNCTION
SUB Check what$, got$, want$
  IF got$ = want$ THEN
    INC pass
    PRINT "  ok    "; what$
  ELSE
    INC fail
    PRINT "  WRONG "; what$; ": "; got$; ", not "; want$
  ENDIF
END SUB
