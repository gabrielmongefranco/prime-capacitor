"""Prepare independent truth and deterministic, identically presieved search streams."""
from math import isqrt, log
from pathlib import Path
from collections import Counter
import time
root = Path(__file__).resolve().parent
def sieve(top):
    prime = bytearray(b'\1') * (top + 1)
    prime[:2] = b'\0\0'
    for p in range(2, isqrt(top) + 1):
        if prime[p]:
            count = (top-p*p)//p+1
            prime[p*p::p] = bytes(count)
    return prime
refs=sieve(3_100_000)
counts=Counter()
first=[]
for m in range(2,9):
    f=1<<m
    top=int((f*log(3*f))**2)
    for n in range(1+f,top+1,f):
        if n%12!=5: continue
        passes=pow(3,(n-1)//2,n)==n-1
        exact=passes and all(n%d for d in range(f+1,isqrt(n)+1,f))
        counts['total']+=1
        counts['prime']+=int(exact)
        counts['composite passing power']+=int(passes and not exact)
        if passes and not exact and len(first)<10: first.append((m,n))
        assert exact==bool(refs[n])
        if exact: assert pow(pow(3,(n-1)//f,n),f//2,n)==n-1
print('exhaustive', dict(counts), 'caught composites', first, flush=True)
small_primes=[p for p in range(2,4096) if refs[p]]
elapsed=time.process_time()
with (root/'streams.tsv').open('w') as out:
    for m in (64,128,256):
        f=1<<m
        for which in ('inside','outside'):
            for sample in range(5):
                start = (f//2 if which=='inside' else f) + sample*6000
                k=start + (1-start)%6
                for j in range(12000):
                    n=(k+6*j)*f+1
                    if any(n%p==0 for p in small_primes): continue
                    out.write(f'{which} {m} {sample} {j} {n}\n')
                    if pow(3,(n-1)//2,n)==n-1 and all(n%d for d in range(f+1,isqrt(n)+1,f)):
                        break
                else: raise AssertionError('fixture exhausted')
print('fixture preparation CPU seconds incl expected results', time.process_time()-elapsed)
