# Interpret the actual llvm-objdump Thumb instructions (not cycle-accurate).
# Usage: assemble hdmi_pio_mode1_m0.S for Cortex-M0+ with
# PICO_RP2040=1, PM_PIO_HDMI=1, PM_HDMI_MODE1_FAST_RB=1; pass the .o file.
import re, subprocess, random, struct
import sys
from functools import lru_cache

@lru_cache(None)
def symbol(v, rd):
    q=v&1; xn=v.bit_count()>4 or (v.bit_count()==4 and not v&1)
    for i in range(1,8): q |= (((q>>(i-1))^(v>>i)^xn)&1)<<i
    balance=2*q.bit_count()-8; m=not xn
    if rd==0 or balance==0: w=q|0x100 if m else (q^255)|0x200
    elif (rd>0)==(balance>0): w=(q^255)|(int(m)<<8)|0x200
    else: w=q|(int(m)<<8)
    return w,rd+2*w.bit_count()-10

def step(pair, state, mask):
    rd=2*state-8; s=[]
    for i in range(4):
        v=((pair>>(((mask>>i)&1)*2))&3)*85
        w,rd=symbol(v,rd);s.append(w)
    return [s[0]|s[1]<<10|((rd+8)//2)<<27,s[2]|s[3]<<10]

class Program:
    def __init__(self,path):
        self.code={}; self.sym={}
        out=subprocess.check_output(['llvm-objdump','-d',path],text=True)
        base=-0x10000
        for line in out.splitlines():
            if line.startswith('Disassembly of section '):
                base+=0x10000
                continue
            m=re.match(r'^([0-9a-f]+) <([^>]+)>:',line)
            if m:self.sym[m[2]]=base+int(m[1],16);continue
            m=re.match(r'^\s*([0-9a-f]+):\s+[0-9a-f]{4}\s+([a-z]+)\s+(.+)',line)
            if m:self.code[base+int(m[1],16)]=(m[2],m[3].strip().split(' @')[0])
    def run(self,name,mem,argv,output):
        r=[0x12233000+i for i in range(16)]; r[:min(len(argv),4)]=argv[:4]
        r[13]=0x3fff0
        for i,v in enumerate(argv[4:]): struct.pack_into('<I',mem,r[13]+4*i,v)
        r[14]=0xffffffff;initial=r.copy();pc=self.sym[name];z=False;n=0;cycles=0
        def reg(s):
            s=s.strip();return {'sp':13,'lr':14,'pc':15}.get(s,int(s[1:]) if s.startswith('r') else -1)
        def val(s):return int(s[1:],0) if s.startswith('#') else r[reg(s)]
        def rd(a,sz=4):
            assert a>=0 and a+sz<=len(mem),hex(a)
            return int.from_bytes(mem[a:a+sz],'little')
        def wr(a,v):
            assert output<=a<output+1280 or 0x3ff00<=a<0x40000,hex(a)
            mem[a:a+4]=(v&0xffffffff).to_bytes(4,'little')
        while pc!=0xffffffff:
            op,arg=self.code[pc];pc+=2;n+=1;cycles+=1
            assert n<10000
            if op in ('ldm','stm','push','pop'):
                pre,ls=arg.split('{');rs=[reg(x) for x in ls.strip('}').split(',')];cycles+=len(rs)
                if op=='push':
                    r[13]-=4*len(rs);a=r[13]
                    for i,k in enumerate(rs):wr(a+4*i,r[k])
                elif op=='pop':
                    a=r[13]
                    for i,k in enumerate(rs):r[k]=rd(a+4*i)
                    r[13]+=4*len(rs)
                    if 15 in rs:pc=r[15]
                else:
                    b=reg(pre.split(',')[0].strip().rstrip('!'));a=r[b]
                    if op=='ldm':
                        for i,k in enumerate(rs):r[k]=rd(a+4*i)
                    else:
                        for i,k in enumerate(rs):wr(a+4*i,r[k])
                    if '!' in pre:r[b]=a+4*len(rs)
                continue
            if op in ('b','bne','beq'):
                if op=='b' or (op=='bne' and not z) or (op=='beq' and z):pc=((pc-2)&~0xffff)+int(arg.split()[0],16);cycles+=1
                continue
            if op in ('ldr','ldrb','ldrh'):
                d,addr=arg.split(', ',1);v=[x.strip() for x in addr.strip('[]').split(',')];a=val(v[0])+(val(v[1]) if len(v)>1 else 0)
                r[reg(d)]=rd(a,{'ldr':4,'ldrb':1,'ldrh':2}[op]);cycles+=1;continue
            a=[x.strip() for x in arg.split(',')];d=reg(a[0]);
            if op=='cmp':z=(val(a[0])==val(a[1]));continue
            if op in ('mov','movs','uxtb','uxth'):v=val(a[1]);v=v&255 if op=='uxtb' else v&65535 if op=='uxth' else v
            else:
                x,y=(val(a[0]),val(a[1])) if len(a)==2 else (val(a[1]),val(a[2]))
                if op in ('add','adds'):v=x+y
                elif op=='subs':v=x-y
                elif op=='orrs':v=x|y
                elif op=='ands':v=x&y
                elif op=='eors':v=x^y
                elif op=='muls':v=x*y
                elif op=='lsls':v=x<<y
                elif op=='lsrs':v=x>>y
                else:raise ValueError((op,arg))
            r[d]=v&0xffffffff
            if op.endswith('s'):z=r[d]==0
        assert r[4:12]==initial[4:12],(name,r,initial)
        assert r[13]==initial[13]
        return n,cycles

if len(sys.argv) != 2:
    raise SystemExit('usage: test_mode1_fast_rb_m0.py <assembled mode1 object>')
p=Program(sys.argv[1]);rng=random.Random(135)
m=bytearray(0x40000)
def put(a,seq):m[a:a+4*len(seq)]=struct.pack('<'+'I'*len(seq),*seq)
def get(a,n):return list(struct.unpack_from('<'+'I'*n,m,a))
T=0x1000;Z=0x6000;RB=0x7000;MAP=0x9000;CELLS=0xa000;ZERO=0xb000;OUT=0xc000
for pair in range(16):
    for state in range(9):
        for mask in range(16):put(T+1152*pair+128*state+8*mask,step(pair,state,mask))
for c in range(4):
    for state in range(9):
        a=step(c*5,state,0);b=step(c*5,a[0]>>27,0);put(Z+64*state+16*c,a+b)
for mask in range(256):
    w=[]
    for i in range(0,8,2):
        a,d=symbol(255*((mask>>i)&1),0);b,d=symbol((255*((mask>>(i+1))&1))^1,d);assert d==0;w.append(a|(b<<10))
    put(RB+16*mask,w)

def reset_out():put(OUT-4,[0xfeedbeef]);put(OUT,[0xdeadbeef]*320);put(OUT+1280,[0xfeedbeef])
def verify(w):assert get(OUT,320)==w;assert get(OUT-4,1)==[0xfeedbeef] and get(OUT+1280,1)==[0xfeedbeef]
rb_counts=set();dense_counts=set();sparse_counts=set()
for trial in range(128):
    mask=[rng.randrange(256) for _ in range(80)];attrs=[rng.randrange(4) for _ in mask]
    if trial<13:
        mask=[(trial*80+i)%256 for i in range(80)];attrs=[((trial*80+i)//256)%4 for i in range(80)]
    desc=[];want=[]
    for a,b in zip(attrs,mask):
        bg=a&1;fg=a>>1;desc += [(16*(fg-bg))&0xffffffff,RB+16*255*bg];want+=get(RB+16*(255*bg+b*(fg-bg)),4)
    put(MAP,desc);m[CELLS:CELLS+80]=bytes(mask);reset_out()
    rb_counts.add(p.run('pm_hdmi_mode1_rb_m0',m,[MAP,CELLS,OUT],OUT));verify(want)
    # Arbitrary green pair / mask, including every sparse group count.
    attrs=[rng.randrange(16) for _ in mask]
    if trial%21:
        for g in range(trial%21):mask[g*4:g*4+4]=[0]*4
    put(MAP,[T+1152*a for a in attrs]);put(CELLS,[(b&15)*8+((b&240)<<7) for b in mask]);m[ZERO:ZERO+80]=bytes(16*(a&3) for a in attrs)
    want=[];state=4
    for a,b in zip(attrs,mask):
        q=step(a,state,b&15);w=step(a,q[0]>>27,b>>4);want+=q+w;state=w[0]>>27
    reset_out();dense_counts.add(p.run('pm_hdmi_mode1_lane_m0',m,[MAP,CELLS,OUT],OUT));verify(want)
    reset_out();sparse_counts.add(p.run('pm_hdmi_mode1_sparse_m0',m,[MAP,CELLS,OUT,ZERO,Z],OUT));verify(want)
print('compiled Thumb: 128 RB + 128 dense + 128 sparse full lanes, guards and callee-saved registers PASS')
print('RB instructions / nominal cycles',rb_counts,'dense',dense_counts,'sparse min/max',min(sparse_counts),max(sparse_counts))

# Direct kernels: all 256 attributes x 256 masks, followed by random
# mixed rows with zero-group density from 0 to 20. Check every word,
# including exact green disparity metadata. Inputs remain immutable.
ATTR=0xd000; BITMAP=0xe000; GMAP=0xf000
put(GMAP,[T+1152*(((a>>1)&3)|(((a>>5)&3)<<2)) for a in range(256)])
direct_b=set();direct_r=set();direct_g=set()
for trial in range(820+128):
    if trial<820:
        attrs=[((trial*80+i)&65535)>>8 for i in range(80)]
        mask=[(trial*80+i)&255 for i in range(80)]
    else:
        attrs=[rng.randrange(256) for _ in range(80)]
        mask=[rng.randrange(1,256) for _ in range(80)]
        for g in range(trial%21):mask[g*4:g*4+4]=[0]*4
    m[ATTR:ATTR+80]=bytes(attrs);m[BITMAP:BITMAP+80]=bytes(mask)
    for lane,shift,counts in [('b',0,direct_b),('r',3,direct_r)]:
        want=[]
        for a,b in zip(attrs,mask):
            bg=(a>>shift)&1;fg=(a>>(shift+4))&1
            want+=get(RB+16*(255*bg+b*(fg-bg)),4)
        reset_out();counts.add(p.run('pm_hdmi_mode1_rb_direct_'+lane+'_m0',m,[ATTR,BITMAP,OUT,RB],OUT));verify(want)
    want=[];state=4
    for a,b in zip(attrs,mask):
        pair=((a>>1)&3)|(((a>>5)&3)<<2)
        q=step(pair,state,b&15);w=step(pair,q[0]>>27,b>>4);want+=q+w;state=w[0]>>27
    reset_out();direct_g.add(p.run('pm_hdmi_mode1_green_direct_m0',m,[ATTR,BITMAP,OUT,GMAP,Z],OUT));verify(want)
    assert m[ATTR:ATTR+80]==bytes(attrs) and m[BITMAP:BITMAP+80]==bytes(mask)
print('Direct Thumb: 948 full lines x 3 lanes, all 65536 attribute/mask combinations, all 21 zero-group densities, guards and callee-saved registers PASS')
print('Direct B/R instructions / nominal cycles',direct_b,direct_r,'green min/max',min(direct_g),max(direct_g))

# Full aligned pack path, with arbitrary upper bits in colour halfwords.
# Test real alias and separate layer pointers, and check the output bounds.
P=0x10000;Q=0x10100;FG=0x10200;BG=0x10400
pack_alias=set();pack_separate=set()
for trial in range(256):
    base=bytes(rng.randrange(256) for _ in range(80))
    layer=bytes(rng.randrange(256) for _ in range(80))
    fg=[rng.randrange(65536) for _ in range(80)]
    bg=[rng.randrange(65536) for _ in range(80)]
    m[P:P+80]=base;m[Q:Q+80]=layer
    m[FG:FG+160]=struct.pack('<80H',*fg);m[BG:BG+160]=struct.pack('<80H',*bg)
    for alias in (False,True):
        reset_out();counts=pack_alias if alias else pack_separate
        counts.add(p.run('pm_hdmi_mode1_pack_m0',m,[P,P if alias else Q,FG,BG,OUT],OUT))
        want=(base if alias else bytes(a|b for a,b in zip(base,layer)))+bytes(((a&15)<<4)|(b&15) for a,b in zip(fg,bg))
        assert m[OUT:OUT+160]==want
        assert get(OUT-4,1)==[0xfeedbeef] and get(OUT+160,280)==[0xdeadbeef]*280
        assert get(OUT+1280,1)==[0xfeedbeef]
        assert m[P:P+80]==base and m[Q:Q+80]==layer
        assert m[FG:FG+160]==struct.pack('<80H',*fg) and m[BG:BG+160]==struct.pack('<80H',*bg)
print('Pack Thumb: 256 alias + 256 separate-layer rows, arbitrary 16-bit tile colours, guards and callee-saved registers PASS')
print('Pack instructions / nominal cycles alias',pack_alias,'separate',pack_separate)
# Previous mask preparation, measured in the same instruction model.
OFFSETS=0x10600
m[OFFSETS:OFFSETS+512]=struct.pack('<256H',*((b&15)*8+((b&240)<<7) for b in range(256)))
mask=bytes(rng.randrange(1,256) for _ in range(80));m[P:P+80]=mask;reset_out()
old_prepare=p.run('pm_hdmi_mode1_prepare_m0',m,[P,P,OUT,OFFSETS],OUT)
assert get(OUT,80)==[(b&15)*8+((b&240)<<7) for b in mask]
print('Previous dense mask preparation instructions / nominal cycles',old_prepare)
