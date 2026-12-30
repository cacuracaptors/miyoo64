import re,sys,subprocess,bisect,collections
elf='/mnt/user-data/uploads/pd-perfil/pd.arm'
S=sorted((int(x[0],16),x[2]) for x in (l.split() for l in subprocess.run(['llvm-nm','-n','--defined-only',elf],capture_output=True,text=True).stdout.splitlines()) if len(x)>2 and x[1] in 'tTwW' and x[2][0]!='$');A=[a for a,_ in S]
pcs={}
def rd(f):
    r=collections.defaultdict(collections.Counter)
    for l in open(f):
        p=l.split()
        if p and p[0]=='P':
            pc=int(p[2],16)
            n='[kernel]' if pc>0xbf000000 else '[lib]' if pc>=0x10000000 else S[bisect.bisect_right(A,pc)-1][1]
            r[int(p[1])][n]+=int(p[3])
    return r
src={}
allf=sorted({n for _,n in S})
a2=subprocess.run(['llvm-addr2line','-e',elf],input='\n'.join(hex(a) for a,_ in S),capture_output=True,text=True).stdout.splitlines()
for (a,n),x in zip(S,a2): src[n]=x
def g(n):
    if n in('spin_while_eq.constprop.0','pq_ask','pq_next'): return 'ESPERA'
    if n in('[kernel]','[lib]'): return n
    if n.startswith(('raster_tri','tri_')): return '3D linhas/arestas (raster_tri_body)'
    if n.startswith(('row2d','box_row','gfx_scegu_draw_triangles_2d','gfx_draw_rect','nat_ready')): return '2D'
    if n.startswith('tj_'): return 'frestas (tj)'
    if n.startswith('gfx_soft_scr'): return 'efeitos de tela'
    x=src.get(n,'')
    if n.startswith(('nr_','hot_row','cm_','vk_','qrow','tbqc','quad','span_','srow','lean','_','def_')) and 'gfx_soft' in x: return '3D pixels'
    if 'gfx_soft.c' in x: return 'gfx_soft outros'
    if 'gfx_pc.c' in x or 'gfx_cc' in x: return 'lista/vertices (gfx_pc)'
    if 'mixer' in x or 'audio' in x or 'naudio' in x or n[0]=='a' and n[1:2].isupper(): return 'som'
    if 'present' in n or 'blit' in n: return 'tela'
    return 'logica do jogo'
R=[rd(f) for f in sys.argv[1:4]]; FR=[float(x) for x in sys.argv[4:7]]
for t in(0,1):
    print('thread',t,'ms por quadro')
    C=[collections.Counter() for _ in R]
    for j,r in enumerate(R):
        for n,c in r[t].items(): C[j][g(n)]+=c*300007/1.5e9*1000/FR[j]
    for k in sorted(set().union(*C),key=lambda k:-sum(c[k] for c in C)): print('  %-38s'%k,*['%6.2f'%c[k] for c in C])
    print('  total',*['%6.2f'%sum(c.values()) for c in C])
