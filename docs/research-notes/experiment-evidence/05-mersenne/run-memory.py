from pathlib import Path
import subprocess
root = Path(__file__).resolve().parent
header = (root/'windows.csv').read_text().splitlines()[0].replace('rss_kib', 'vmhwm_kib')
with (root/'memory.csv').open('w') as out:
    print(header, file=out)
    for p in [86243,132049,216091,1000003]:
        for rep in range(5):
            ends = []
            for t in [0,64]:
                row = subprocess.check_output(['taskset','-c','3',str(root/'memory'),'window',str(p),'2',str(t),'1','0'],text=True).strip().split(',')
                row[4] = str(rep)
                ends.append(row[10])
                print(','.join(row), file=out)
            assert ends[0]==ends[1]
