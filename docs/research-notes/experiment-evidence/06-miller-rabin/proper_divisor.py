from math import log,sqrt
from sympy import primepi
from mpmath import iv
iv.dps=36
def cutoff(b):
    lo,hi=1,b*b
    while lo<hi:
        m=(lo+hi)//2
        if sqrt(m)+log(m)>b*log(2):
            hi=m
        else:
            lo=m+1
    assert (iv.sqrt(lo)+iv.ln(lo)-b*iv.ln(2)).a>0
    return lo
if __name__=='__main__':
    for b in (64,65,128,256,384,512,768,1024,2048,4096,8192,16384,131072):
        x=cutoff(b); old=b*b*480453014//1000000000
        a,c=map(int,map(primepi,(old,x)))
        print(b,old,x,a,c,round(100*(a-c)/a,3))
