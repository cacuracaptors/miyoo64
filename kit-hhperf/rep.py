import sys,subprocess,collections,bisect,re
prof,elf=sys.argv[1:3]; top=int(sys.argv[3]) if len(sys.argv)>3 else 40
T={};P=collections.defaultdict(dict);maps=[];L=[]
for l in open(prof):
    p=l.split()
    if not p: continue
    if p[0]=='hhperf': print(l.strip())
    elif p[0]=='T': T[int(p[1])]=(p[2],int(p[3]),float(p[4]),' '.join(p[5:]))
    elif p[0]=='P': P[int(p[1])][int(p[2],16)]=int(p[3])
    elif p[0]=='L': L.append((int(p[1]),int(p[2],16),int(p[3],16),int(p[4])))
    elif p[0]=='map' and len(p)>6: a,b=p[1].split('-'); maps.append((int(a,16),int(b,16),p[6]))
nm=[x.split() for x in subprocess.run(['llvm-nm','-n','--defined-only',elf],capture_output=True,text=True).stdout.splitlines()]
S=sorted((int(x[0],16),x[2]) for x in nm if len(x)>2 and x[1] in 'tTwW' and not x[2].startswith('$')); A=[a for a,_ in S]
def fn(pc):
    if pc>=0x80000000 and not any(a<=pc<b for a,b,_ in maps): return '[kernel]'
    for a,b,n in maps:
        if a<=pc<b and a>=0x10000000: return n.split('/')[-1]
    i=bisect.bisect_right(A,pc)-1
    return S[i][1] if i>=0 else '?'
allpc=sorted({pc for t in P for pc in P[t] if pc<0x10000000})
r=subprocess.run(['llvm-addr2line','-e',elf],input='\n'.join(hex(x) for x in allpc),capture_output=True,text=True).stdout.splitlines()
line={pc:re.sub(r'^.*/work/|^/work/','',x) for pc,x in zip(allpc,r)}
for t in sorted(T,key=lambda t:-T[t][1]):
    n=T[t][1]
    if n<50: continue
    print(f"\n#### thread {t} {T[t][3]} tid {T[t][0]}: {n} amostras, {T[t][2]:.0f} ms de CPU")
    F=collections.Counter();LN=collections.Counter()
    for pc,c in P[t].items():
        f=fn(pc);F[f]+=c
        if pc in line: LN[(f,line[pc])]+=c
    for f,c in F.most_common(top): print(f"  {100*c/n:6.2f}%  {f}")
    print("  -- linhas");
    for (f,x),c in LN.most_common(top): print(f"  {100*c/n:6.2f}%  {x}  ({f})")
