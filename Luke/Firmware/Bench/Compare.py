"""qemu.txt against the same Strict code on the PC (pc.txt) and the recorded C++ values."""
import struct,math,sys
kinds={'Forward','Solve','Accept','Follow'}
rows=[r for r in (l.strip().split(',') for l in open('Luke/Reference/Reference.csv')) if r[0] in kinds]
pc=open('obj/firmware/pc.txt').read().split('\n'); q=[l for l in open('obj/firmware/qemu.txt').read().split('\n')]
g=(85.765,122.429,277.458,212.994,222.55)
val=lambda h: struct.unpack('>d',bytes.fromhex(h))[0]
def ulp(a,b):
    f=lambda v:(lambda i:i if i>=0 else -(i&0x7fffffffffffffff))(struct.unpack('<q',struct.pack('<d',v))[0]); return abs(f(a)-f(b))
def hand(b,a,c):
    b,a,t=math.radians(b),math.radians(a),math.radians(20); one=g[2]-(g[1]+c)*math.sin(t)
    return (one*math.cos(b)+g[3]*math.cos(a+b),one*math.sin(b)+g[3]*math.sin(a+b),g[0]+(g[1]+c)*math.cos(t)-g[4])
out={}
for i,r in enumerate(rows):
    f=q[i].split(' '); assert int(f[0])==i
    s=out.setdefault(r[0],dict(n=0,error=0,decide_pc=0,decide_cpp=0,equal=0,ulp=0,pc=0,cpp=0,steps=[],stack=0,oom=0,block=0))
    s['n']+=1; s['steps'].append(int(f[2])); s['stack']=max(s['stack'],int(f[3])); s['block']=max(s['block'],int(f[4])); bad=f[5]=='!'
    if 'OutOfMemory' in q[i]: s['oom']+=1; continue
    s['error']+=bad; s['decide_pc']+=bad!=(pc[i]=='error')
    valid={'Forward':1,'Solve':r[5],'Accept':r[8] if len(r)>8 else 0,'Follow':r[8] if len(r)>8 else 0}[r[0]]
    s['decide_cpp']+=bad!=(int(valid)==0)
    if bad or pc[i]=='error' or not int(valid): continue
    v=[val(h) for h in f[5:8]]; p=[float(x) for x in pc[i].split()]
    s['equal']+=v==p; s['ulp']=max(s['ulp'],*map(ulp,v,p)); s['pc']=max(s['pc'],*(abs(a-b) for a,b in zip(v,p)))
    want=[float(x) for x in (r[4:7] if r[0]=='Forward' else r[6:9] if r[0]=='Solve' else r[9:12])]
    s['cpp']=max(s['cpp'],math.dist(v,want) if r[0]=='Forward' else math.dist(hand(*v),hand(*want)))
for k,s in out.items():
    t=sorted(s.pop('steps')); ok=s['n']-s['error']
    print(f"{k}: {s['n']} rows, refused {s['error']}, out of memory {s['oom']}, other decision than PC {s['decide_pc']} / C++ {s['decide_cpp']}, "
     f"bit equal to PC {s['equal']} of {ok} (largest {s['ulp']} steps of a double, {s['pc']:.1e}), to C++ {s['cpp']:.2e} mm, instructions {t[0]}..{t[-1]} average {sum(t)//len(t)}, stack {s['stack']}, block {s['block']}")
print(q[-2])
