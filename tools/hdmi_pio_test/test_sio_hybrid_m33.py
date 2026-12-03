"""Host instruction-model check for the Stage 10 Thumb-2 kernel.
Requires llvm-objdump. Models SIO with reference TMDS, not device timing.
"""
import re, subprocess, random, sys
from functools import lru_cache
@lru_cache(None)
def enc(v,rd):
    xnor=v.bit_count()>4 or (v.bit_count()==4 and not(v&1)); q=v&1
    for i in range(1,8): q |= ((((q>>(i-1)) ^ (v>>i) ^ xnor)&1)<<i)
    bal=2*q.bit_count()-8; m=int(not xnor)
    if rd==0 or bal==0: w=q|256 if m else (q^255)|512
    elif (rd>0)==(bal>0): w=(q^255)|(m<<8)|512
    else: w=q|(m<<8)
    return w,rd+2*w.bit_count()-10

def pair(a,b,rd):
    x,rd=enc(a,rd); y,rd=enc(b,rd); return x|(y<<10),rd
rb=[sum((((c>>k)&1)*255)<<shift for k,shift in ((0,0),(3,8),(4,16),(7,24))) for c in range(256)]
g=[]
for d in range(9):
    for k in range(128):
        w,n=pair(((k>>1)&3)*85,((k>>5)&3)*85,2*(d-4))
        assert -8<=n<=8 and n%2==0
        g.append(w|(((n//2+4)*128)<<20))
# Interpret the instructions actually emitted by the assembler. This models
# the SIO as two reference TMDS lanes, not timing or silicon behavior.
if len(sys.argv) != 2:
    raise SystemExit('usage: python test_sio_hybrid_m33.py assembled-object.o')
dis=subprocess.check_output(['llvm-objdump','-d',sys.argv[1]],text=True)
planar = '<pm_hdmi_sio_scanline_m33>:' in dis
stride, active = (400,72) if planar else (320,0)
entry = 'pm_hdmi_sio_scanline_m33' if planar else 'pm_hdmi_sio_hybrid_m33'
dis=dis.split('<'+entry+'>:')[1]
ins=[]
for l in dis.splitlines():
    m=re.match(r'\s*([0-9a-f]+):\s+(?:[0-9a-f]{4}\s+){1,2}\s*([\w.]+)\s+(.*)',l)
    if m: ins.append((int(m[1],16),m[2].split('.')[0],m[3].split(' @')[0].strip()))
assert len(ins)==105, len(ins)
# Parse all instructions, including prologue and epilogue.
reg=lambda x: {'sp':13,'lr':14,'pc':15}.get(x,int(x[1:]) if x.startswith('r') else -1)
imm=lambda x:int(x.lstrip('#'),0)
code=[]
for addr,op,args in ins:
    if op in ('push','pop'): code.append((op,tuple(reg(x.strip()) for x in args[1:-1].split(','))))
    elif op in ('ldr','ldrb','str'):
        m=re.fullmatch(r'(r\d+), \[(r\d+|sp)(?:, (#[\da-fx]+|r\d+)(?:, lsl #(\d+))?)?\]',args); assert m,(op,args)
        dst,base=reg(m[1]),reg(m[2]); offset=m[3] or '#0'; sh=int(m[4] or 0)
        code.append((op,dst,base,offset.startswith('#'),imm(offset) if offset.startswith('#') else reg(offset),sh))
    elif op in ('add','adds','and','orrs','lsrs','mov','cmp'):
        a=args.split(', '); code.append((op,*(imm(x) if x.startswith('#') else reg(x) for x in a)))
    elif op=='bne': code.append((op,next(i for i,x in enumerate(ins) if x[0]==int(args.split()[0],16))))
    else: raise AssertionError((op,args))
assert code[-2]==('bne',4)
# Run one row with unique input/table/output/stack address ranges.
P,R,G,O,H,SP=0x10000,0x20000,0x30000,0x40000,0x50000,0x60000

def run(pixels):
    regs=[P,R,G,O+4*active]+[0xabcdef00+i for i in range(4,13)]+[SP,0x12345678,0]; orig=regs[:]
    stack={SP:H}; out=[None]*(3*stride); hw=[0,0]; wd=None; phase=0; pc=0; equal=False; n=0
    while pc<len(code):
        x=code[pc]; op=x[0]; pc+=1; n+=1
        if op=='push':
            regs[13]-=4*len(x[1]); stack.update({regs[13]+4*i:regs[r] for i,r in enumerate(x[1])})
        elif op=='pop':
            for i,r in enumerate(x[1]): regs[r]=stack[regs[13]+4*i]
            regs[13]+=4*len(x[1]); assert regs[15]==orig[14]
        elif op in ('ldr','ldrb','str'):
            _,dst,base,isimm,k,sh=x; a=regs[base]+(k if isimm else regs[k]<<sh)
            if op=='ldrb': assert P<=a<P+320; regs[dst]=pixels[a-P]
            elif op=='str':
                if a==H+4: assert phase==0; wd=regs[dst]; phase=1
                else:
                    assert O<=a<O+12*stride and a%4==0; i=(a-O)//4; assert active <= i%stride < active+320 and out[i] is None; out[i]=regs[dst]
            elif R<=a<R+1024: regs[dst]=rb[(a-R)//4]
            elif G<=a<G+4608: regs[dst]=g[(a-G)//4]
            elif a==H+16:
                assert phase==1; regs[dst],hw[0]=pair(wd&255,(wd>>16)&255,hw[0]); phase=2
            elif a==H+36:
                assert phase==2; regs[dst],hw[1]=pair((wd>>8)&255,(wd>>24)&255,hw[1]); phase=0
            else: regs[dst]=stack[a]
        elif op=='add': regs[x[1]]=regs[x[2]]+x[3]
        elif op=='adds': regs[x[1]]+=x[2]
        elif op=='mov': regs[x[1]]=x[2]
        elif op=='and': regs[x[1]]=regs[x[2]]&x[3]
        elif op=='orrs': regs[x[1]]|=regs[x[2]]
        elif op=='lsrs': regs[x[1]]=regs[x[2]]>>x[3]
        elif op=='cmp': equal=regs[x[1]]==regs[x[2]]
        elif op=='bne' and not equal: pc=x[1]
    assert n==4005 and phase==0
    assert all((x is not None) == (active <= i%stride < active+320) for i,x in enumerate(out))
    assert regs[4:12]==orig[4:12] and regs[13]==SP
    rd=[0,0,0]
    for i,c in enumerate(pixels):
        for ch,(shift,mask,scale) in enumerate(((0,1,255),(1,3,85),(3,1,255))):
            w,rd[ch]=pair(((c>>shift)&mask)*scale,((c>>(shift+4))&mask)*scale,rd[ch]); assert out[ch*stride+active+i]&0xfffff==w
            if ch==1: assert out[stride+active+i]>>20==(rd[ch]//2+4)*128
rng=random.Random(1)
for y in range(384): run([y]*320 if y<256 else [rng.randrange(256) for _ in range(320)])
print('PASS: assembled instruction model, 384 rows, 368640 lane words, all output slots once, correct SIO read order and saved registers')
