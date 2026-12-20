from math import gcd,isqrt
from collections import Counter
from sympy import factorint
def v2(e): return (e&-e).bit_length()-1
def strong(n,a):
    v=v2(n-1)
    z=pow(a,(n-1)>>v,n)
    if z==1 or z==n-1: return True
    for _ in range(v-1):
        z=z*z%n
        if z==n-1:return True
    return False
def subgroup(n,factors):
    squared=next((p for p,e in factors.items() if e>=2),None)
    if squared:
        d=squared*squared
        return 'repeated',d,lambda a:pow(a,n-1,d)==1
    primes=sorted(factors)
    if len(primes)==2:
        q=primes[1]
        return 'semiprime',q,lambda a:pow(a,n-1,q)==1
    p,q=primes[:2]
    if v2(p-1)==v2(q-1):
        return 'equal',p*q,lambda a:(pow(a,(p-1)//2,p)==1)==(pow(a,(q-1)//2,q)==1)
    d=max((p,q),key=lambda r:v2(r-1))
    return 'unequal',d,lambda a:pow(a,(d-1)//2,d)==1
totals=Counter(); checks=Counter()
for n in range(9,5001,2):
    factors=factorint(n)
    if isqrt(n)**2==n or factors=={n:1}: continue
    typ,d,h=subgroup(n,factors)
    assert 1<d<n and n%d==0,(n,d)
    assert any(gcd(d,a)==1 and not h(a) for a in range(1,d))
    totals[typ]+=1
    for a in range(1,n):
        if gcd(a,n)!=1: continue
        checks['all tested units']+=1
        if strong(n,a):
            checks[typ]+=1
            assert h(a),(n,a,d)
print(totals,checks)
