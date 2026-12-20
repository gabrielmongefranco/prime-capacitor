import csv, pathlib, statistics, collections
root=pathlib.Path(__file__).resolve().parent
for name in ['windows','complete','thresholds']:
    f=root/(name+'.csv')
    if not f.exists(): continue
    rows=list(csv.DictReader(f.open()))
    print(name, 'rows',len(rows))
    for p in sorted({int(r['p']) for r in rows}):
        if name=='windows' and p<9941: continue
        data=[r for r in rows if int(r['p'])==p]
        variants=sorted({int(r['threshold']) for r in data})
        if name=='thresholds':
            print('tune',p,[(t, round(statistics.median(float(r['cpu_s']) / int(r['rounds']) * 1e6 for r in data if int(r['threshold'])==t),2)) for t in variants]);continue
        c={}
        for t in variants:
            group=[r for r in data if int(r['threshold'])==t]
            c[t]=[float(r['cpu_s']) for r in group]
            print(p,t,len(group),f"cpu_ms={statistics.median(c[t])*1000:.4f}",f"wall_ms={statistics.median(float(r['wall_s']) for r in group)*1000:.4f}",'extra_B',group[0]['scratch_bytes'],'rounds',group[0]['rounds'],'rss_kib',max(int(r['rss_kib']) for r in group),'zero',group[0]['zero'])
        if len(c)==2 and len(c[0])==len(c[64]):
            ratios=[a/b for a,b in zip(c[0],c[64])];print('speedup',p,round(min(ratios),3),round(statistics.median(ratios),3),round(max(ratios),3))
