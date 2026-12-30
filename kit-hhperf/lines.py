import sys,subprocess,collections,bisect,re
elf='/mnt/user-data/uploads/pd-perfil/pd.arm'; func=sys.argv[1]; files=sys.argv[2:]
nm=[x.split() for x in subprocess.run(['llvm-nm','-n','--defined-only',elf],capture_output=True,text=True).stdout.splitlines()]
S=sorted((int(x[0],16),x[2]) for x in nm if len(x)>2 and x[1] in 'tTwW' and not x[2].startswith('$'))
i=[k for k,(a,n) in enumerate(S) if n==func][0]; lo=S[i][0]; hi=next(a for a,_ in S[i+1:] if a>lo)
H=[collections.Counter() for _ in files]; tot=[0]*len(files)
for j,f in enumerate(files):
    for l in open(f):
        p=l.split()
        if p and p[0]=='P' and p[1] in('0','1'):
            pc=int(p[2],16); tot[j]+=int(p[3])
            if lo<=pc<hi: H[j][pc]+=int(p[3])
pcs=sorted(set().union(*H))
out=subprocess.run(['llvm-symbolizer','--obj='+elf,'--inlines','--functions=short','--output-style=GNU','--no-demangle'],input='\n'.join(hex(x) for x in pcs),capture_output=True,text=True).stdout
# GNU style: blocks per address are contiguous pairs; use -a style instead
out=subprocess.run(['llvm-addr2line','-a','-i','-f','-e',elf],input='\n'.join(hex(x) for x in pcs),capture_output=True,text=True).stdout.splitlines()
info={};cur=None
for l in out:
    if re.match(r'0x[0-9a-f]+$',l): cur=int(l,16);info[cur]=[]
    else: info[cur].append(l)
A=[collections.Counter() for _ in files]
for pc in pcs:
    v=info[pc]; ln=[x.split('/')[-1].split(' ')[0] for x in v[1::2]]
    key=(ln[-1], ln[0] if len(ln)>1 else '', v[0] if len(ln)>1 else '')
    for j in range(len(files)): A[j][key]+=H[j][pc]
print(func,hex(lo),hex(hi),['%.2f%%'%(100*sum(h.values())/t) for h,t in zip(H,tot)])
for k in sorted(set().union(*A),key=lambda k:-A[0][k]*1.0/tot[0]-sum(A[j][k]/tot[j] for j in range(1,len(files))))[:int(60)]:
    print(' '.join('%5.2f'%(100*A[j][k]/tot[j]) for j in range(len(files))),k)
print('--- por bloco de 1 linha externa (soma > 0.12)')
O=[collections.Counter() for _ in files]
for j in range(len(files)):
    for k,c in A[j].items(): O[j][k[0]]+=c
def ln(k):
    m=re.search(r':(\d+)',k); return int(m[1]) if m else 0
for k in sorted(set().union(*O),key=ln):
    v=[100*O[j][k]/tot[j] for j in range(len(files))]
    if max(v)>.12: print(' '.join('%5.2f'%x for x in v),k)
