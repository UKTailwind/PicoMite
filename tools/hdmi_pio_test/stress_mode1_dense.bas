' M1P1HDMI: dense arbitrary MODE 1, independent tile colours.
MODE 1
CLS
DIM INTEGER addr, x, y, f, b
DIM STRING s$
addr=MM.INFO(WRITEBUFF)
FOR y=0 TO 479
  ' Distinct row ID defeats the exact line-reuse cache.
  POKE BYTE addr+80*y,y MOD 256
  POKE BYTE addr+80*y+1,y\256
  FOR x=2 TO 79
    POKE BYTE addr+80*y+x,1+INT(RND*255)
  NEXT x
NEXT y
FOR y=0 TO 39
  FOR x=0 TO 79
    f=(x+3*y) MOD 16
    b=(5*x+7*y+1) MOD 16
    TILE x,y,RGB(255*(f\8),85*((f\2) MOD 4),255*(f MOD 2)),RGB(255*(b\8),85*((b\2) MOD 4),255*(b MOD 2))
  NEXT x
NEXT y
PAUSE 1000
s$=MM.INFO(HDMI STATS)
MODE 2
PRINT s$
