import csv, random, subprocess, sys
from pathlib import Path
root=Path(__file__).resolve().parent
schema='kind,p,rounds,threshold,trial,cpu_s,wall_s,rss_kib,scratch_bytes,zero,residue_low_hex,gmp_check,adx'
kind=sys.argv[1]
with open(root/(kind+'.csv'),'w',buffering=1) as out:
    print(schema,file=out)
    def run(mode,p,rounds,threshold,trial,check=1):
        row=subprocess.check_output(['taskset','-c','4',str(root/'bench'),mode,str(p),str(rounds),str(threshold),'1',str(check)],text=True).strip().split(',')
        row[4]=str(trial)
        print(','.join(row),file=out)
    if kind=='windows':
        for p,rounds in [(9941,2500),(19937,1000),(44497,220),(86243,60),(132049,30),(216091,12),(1000003,2)]:
            for pair in range(6):
                for t in ((0,64) if pair%2==0 else (64,0)): run('window',p,rounds,t,pair)
            print('completed window',p,flush=True)
    elif kind=='thresholds':
        rng=random.Random(349109)
        for p,rounds in [(9941,2500),(44497,220),(132049,30),(216091,12)]:
            for rep in range(5):
                thresholds=[32,48,64,96,128];rng.shuffle(thresholds)
                for t in thresholds: run('window',p,rounds,t,rep)
            print('completed thresholds',p,flush=True)
    elif kind=='complete':
        for p in [67,521,4423,9941,19937]:
            for rep in range(3):
                for t in ((0,64) if rep%2==0 else (64,0)): run('full',p,0,t,rep)
            print('completed full',p,flush=True)
        for p in [44497,132049]:
            run('full',p,0,64,0,0)
            print('completed full',p,flush=True)
