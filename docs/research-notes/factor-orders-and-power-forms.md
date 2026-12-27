<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Factor orders and numbers given by a formula

[Back to the project README](../../README.md)

A formula can tell us where every prime divisor lies before we know any of the divisors.
For example, the formula for 4,033 lets one square test recover 37 and 109.
This note derives that shortcut, gives a test that can also prove a remaining factor prime,
and proposes a way to share factoring work between related numbers.
It accompanies the [prime-factor research report](prime-factor-research.md).

### Evidence that all prime divisors lie in one residue class

Write $C>1$ for the cofactor, the part of an integer that still needs factoring.
The order of $b$ modulo a prime $p$ is the smallest positive $d$ with $b^d\equiv1\pmod p$.
Suppose we have a base $b$, an exponent $d\ge2$, and a complete, proven factorization of $d$.
Check the following using arithmetic modulo $C$.

1. Check that $b^d\equiv1\pmod C$. This also proves that $b$ and $C$ are coprime.
2. For each distinct prime $\ell$ dividing $d$, check that $\gcd(b^{d/\ell}-1,C)=1$.

For every prime $p$ dividing $C$, the first check makes the order a divisor of $d$.
Every proper divisor of $d$ divides $d/\ell$ for at least one prime $\ell$ dividing $d$.
The second check rules all of those out. Thus the order is exactly $d$ at every $p$,
and $d$ divides $p-1$. A greatest common divisor strictly between 1 and $C$ already splits $C$.
A greatest common divisor equal to $C$ leaves that order uncertified.

If several bases pass these checks with orders $d_1,\ldots,d_j$, take their least common
multiple $F$. Every prime divisor, and hence every positive divisor of $C$, is 1 modulo $F$.
One certified order suffices, in which case $F=d$. The base can differ between certificates
because each order independently divides the same $p-1$ for every $p\mid C$.
This uses the same group-order argument as classical tests based on a factorization of $C-1$.
[Brillhart, Lehmer and Selfridge on primality criteria](https://doi.org/10.1090/S0025-5718-1975-0384673-1)

Cyclotomic factors need particular care. The polynomial $\Phi_d(X)$ collects the primitive
$d$-th roots of unity. After evaluating at an integer $b$, a prime dividing $d$ can divide
$\Phi_d(b)$ even when the order at that prime is smaller than $d$.
For example, $\Phi_6(2)=3$ and 2 has order 2 modulo 3. The same 3 also divides
$\Phi_2(2)$, so both copies count in $2^6-1=63$. Remove any such prime with its full
multiplicity, or apply the checks above directly to the cofactor.
The library already uses possible orders to search for small divisors of powers.
[Current power-form search](../../src/power-forms.cpp) · [Apostol on cyclotomic resultants](https://doi.org/10.1090/S0002-9939-1970-0251010-X)

### A step of F squared in Fermat's factor search

Consider an odd cofactor $C$ and any split $C=P Q$ with $P,Q>1$.
Given the certificate above, write $P=1+Fu$ and $Q=1+Fv$.
Expanding the product shows that

$$
C+1-(P+Q)=F^2uv.
$$

Thus the factor sum $s=P+Q$ is at least $2\sqrt C$, is even, and is congruent to
$C+1$ modulo $F^2$. For each possible $s$, test whether $s^2-4C$ is a square.
If it is $t^2$, check the two factors $(s-t)/2$ and $(s+t)/2$ by multiplication.
Fermat's usual search tests $x=s/2$ and looks for a square $x^2-C$.
In that form the step for $x$ is $F^2/\gcd(2,F^2)$.
If the ratio of the two factors is bounded by a fixed constant, the candidate
sums span an interval of width $O(\sqrt C)$. At most $O(1+\sqrt C/F^2)$
sums need square tests in that interval. At $F$ on the order of $C^{1/4}$
this is a constant number of tests. A short search can still miss a pair
of factors that lie far apart.

Take $C=\Phi_{12}(8)=8^4-8^2+1=4033$. The complete factorization $12=2^2\cdot3$
requires two order checks. The residues are $8^6\equiv-1$ and $8^4\equiv63$
modulo 4,033. Squaring the first gives $8^{12}\equiv1$.
Both $\gcd(-2,4033)$ and $\gcd(62,4033)$ equal 1.
Every prime divisor is therefore 1 modulo 12.

Here $F^2=144$ and $C+1=4034\equiv2\pmod{144}$.
The first admissible sum above $2\sqrt{4033}$ is 146.
Since $146^2-4\cdot4033=5184=72^2$, the factors are 37 and 109.
Both pass trial division through their square roots and $37\cdot109=4033$.
Equivalently, the first admissible $x$ is 73 and $73^2-4033=36^2$.
Ordinary Fermat search tests ten values of $x$, from 64 through 73 inclusive.

### Exact decisions below the cube bound

If $C<(F+1)^2$, the order certificate alone proves $C$ prime. Each prime divisor is
at least $F+1$, so a composite would be at least $(F+1)^2$. A larger range admits
a complete test with one square root. Assume $F\ge2$ and $C<F^3$. A composite $C$
must be a product of exactly two primes, counting multiplicity. Three would give
$C\ge(F+1)^3$.

Set $K=(C-1)/F$. For a composite, expand $C=(1+Fu)(1+Fv)$ to get
$K=Fuv+u+v$. The size bound gives $uv\le F-1$, so $1\le u+v\le uv+1\le F$.
Choose $S$ to be the representative of $K$ modulo $F$ in $1,\ldots,F$.
A remainder of zero must give $S=F$. Set $T=(K-S)/F$.

Now test whether $z^2-Sz+T$ has two positive integer roots. This takes one
discriminant test on $S^2-4T$, followed by parity and positivity checks.
If the roots are $u,v$, verify $(1+Fu)(1+Fv)=C$. These are the complete prime
factors because three prime factors cannot fit. If no such roots exist, $C$ is prime.
Above the stated size bound, failing this test gives no primality result.

For a small example of the square bound, 2 has order 11 at every prime
divisor of $2^{11}-1=2047$. Once 23 and 89 have been found, each is below
$(11+1)^2$, so both are prime. The order of a base modulo the whole cofactor
alone can mislead. For 91 it is 12 for base 2, but the order is only 3 at 7.
The required check $\gcd(2^6-1,91)=7$ exposes the split.

For example, $C=\Phi_{28}(2)=(2^{14}+1)/5=3277$ has certified common order 28.
Here $2^{14}\equiv-1\pmod C$, and $\gcd(2^4-1,C)=1$. These check the prime divisors
2 and 7 of 28. We get $K=117$, $S=5$, $T=4$ and discriminant 9.
The roots 1 and 4 yield $29\cdot113=3277$.

There is prior work beyond this elementary calculation. Lenstra studied divisors in
a specified residue class. Coppersmith, Howgrave-Graham and Nagaraj gave a constructive
algorithm that lists them when the modulus is at least $C^{1/4+\epsilon}$ for fixed
$\epsilon>0$ and the residue is coprime to the modulus. With a certified common order
$F$ the relevant residue is 1. The cost depends on $\epsilon$. The result gives no
fourth-root cutoff at equality and no such guarantee for an arbitrary cofactor with a
small or unknown common order.
[Lenstra's residue-class algorithm](https://doi.org/10.1090/S0025-5718-1984-0726007-1) · [Constructive fourth-root result](https://doi.org/10.1090/S0025-5718-07-02007-8)

### Prime factors of Fermat numbers

Fermat numbers $2^{2^j}+1$ give a separate progression for trial factors. If an odd
prime $p$ divides that number, the order of 2 modulo $p$ is exactly $2^{j+1}$.
Indeed, $2^{2^j}\equiv-1\pmod p$, and squaring gives 1.
For $j\ge2$ this already forces $p\equiv1\pmod8$. The supplementary law of
quadratic reciprocity then says that 2 is a square modulo $p$. Its order therefore
divides $(p-1)/2$, giving the stronger restriction $p\equiv1\pmod{2^{j+2}}$.

The code can factor some small forms directly. When the value exceeds that
path, it steps by twice the order for base 2 with an exponent that is a power
of two of at least 4, which is the stronger stride $2^{j+2}$, and it enables
its modulo-8 filter only for an odd exponent. For $j=6$, the step is 256
instead of 128. The factor 274177 of $2^{64}+1$ equals $1071\cdot256+1$, so it
is still reached, and half the old candidates are never formed.
[Search plan for large powers](../../src/power-forms.cpp)

For $j=5$ this gives the step 128. The factors of $2^{32}+1$ are
$641=5\cdot128+1$ and $6700417=52347\cdot128+1$. Trying possible divisors in
this progression saves divisions. A search through only part of the progression can
leave a composite cofactor. [Cunningham factor tables](https://homes.cerias.purdue.edu/~ssw/cun/third/index.html)

### An exact split before expanding a power

The library recognizes $4y^4+1$ and splits it using Sophie Germain's identity.
An Aurifeuillean identity gives another family of integer splits. For any positive
integer $u$, put $x=5u^2$, $A=x^2+3x+1$, and $B=5u(x+1)$. Expansion gives

$$
\Phi_5(x)=x^4+x^3+x^2+x+1=A^2-5x(x+1)^2=(A-B)(A+B).
$$

Both factors exceed 1. For $u=1$ they are 11 and 71. For $u\ge2$, $x>5u$ gives
$A-B=(x+1)(x+2-5u)-1>1$. Both factors are odd because $A$ is odd and $B$ is even.
An odd prime dividing both would divide $A$ and $B$. If it divides $5u$, then
$x\equiv0$ and $A\equiv1$ at that prime. If it divides $x+1$, then $A\equiv-1$.
This proves the factors are coprime. Since $5$ does not divide $\Phi_5(5u^2)$,
every prime dividing either factor has order 5 for the base $x$ and is 1 modulo 5.

For $x=5^{2t+1}$ one can give the exact split as expressions in $u=5^t$, however large
$t$ is. Printing an expanded factor still takes at least as much work as writing all
its digits. The polynomial identity and the coprimality proof allow either part to
have several prime factors. Brent gives algorithms to construct the identity
polynomials for other square-free indices and states their cost in arithmetic operations.
[Current split for structured numbers](../../src/structured-numbers.cpp) · [Brent on factors of cyclotomic polynomials](https://maths-people.anu.edu.au/~brent/pub/pub135.html)

### Proposed experiments with the special number field sieve

The special number field sieve (SNFS) uses two polynomials with a common root modulo
the integer to factor. A number given by a formula may supply a pair with unusually
small coefficients. For any remaining divisor $C>1$ of $2^{1009}-1$, take

$$
f(X)=16X^5-1,\qquad g(X)=X-2^{201}.
$$

Since $1009=5\cdot201+4$, evaluating $f$ at $2^{201}$ gives exactly $2^{1009}-1$.
Thus $2^{201}$ is a common root modulo $C$. Also $2f(X)=(2X)^5-2$, and
$Y^5-2$ is irreducible by Eisenstein's criterion at 2. The pair remains valid after
removing known factors. Its performance on a much smaller remaining cofactor still
needs measurement. In particular, a common root alone supplies no new divisor.
[Lenstra and colleagues on the ninth Fermat number](https://doi.org/10.1090/S0025-5718-1993-1182953-4)

The two parts of the Aurifeuillean split suggest a second experiment. Write

$$
P(T)=25T^4+25T^3+15T^2+5T+1.
$$

Then $A+B=P(u)$ and $A-B=P(-u)$. The same quartic serves both parts.
For any root $z$ of $P$, the number $5z^2$ is a primitive fifth root of unity,
whose degree over the rationals is four. Thus $z$ has degree at least four,
and the quartic is irreducible. Pair $P$ with $T-u$ for the first cofactor and
with $T+u$ for the second. The rational values for a relation $a-bT$ are
$a-bu$ and $a+bu$, while the algebraic norm on the quartic side is unchanged.
The field norm is the product of $a-bz$ over the four roots $z$ of $P$.
Multiplying it by 25 gives an integer for both jobs.

A proposed experiment would build the quartic's factor base and sieve its algebraic
side once, then test both rational values for small prime factors. Each target needs
its own verified relations and final greatest common divisors. Use confirmed composite
parts from the Cunningham tables. Compare total processor time and peak memory for
both factorizations against two independent runs. Count distinct relations surviving
filtering, the size of each final matrix, and nontrivial factors checked by division.
Small coefficients and shared work suggest a saving. Only measured results could
establish one for this family. [CADO-NFS implementation](https://cado-nfs.gitlabpages.inria.fr/)

### What the library now does

The two rules of the first and third sections are in the library. `FactorOptions` takes
a list of certified orders, and the factoring worker re-proves each one against every
part it holds before drawing anything from it: a shared factor strictly between 1 and
the part splits the part, and a part below $(F+1)^2$ is proven prime. The claims are copied
to the parts of every split to say which checks to run there, never as recorded results. The
step of $F^2$ in Fermat's search and the decision below the cube bound, the second and
fourth sections here, are not built. See
[Open research questions on factoring](open-questions-factoring.md) for what each of
those still needs, and the
[factoring guide](../factoring-and-proofs.md) for how a caller uses what exists.

### Conclusion

A certified order can prove a cofactor prime, identify both factors, or restrict a larger
search to one progression. The polynomial split supplies coprime parts even when their
prime factors remain unknown. The shared-quartic sieve is an experiment on those parts.
The [prime-factor research report](prime-factor-research.md) compares these ideas with
the other factoring proposals.

### Additional resources

- [Prime-factor research report](prime-factor-research.md)
- [Prime Capacitor's bounded search for divisors of powers](../../src/power-forms.cpp)
- [Prime Capacitor's recognition of structured numbers](../../src/structured-numbers.cpp)
- [Brillhart, Lehmer and Selfridge on primality criteria](https://doi.org/10.1090/S0025-5718-1975-0384673-1)
- [Apostol on resultants of cyclotomic polynomials](https://doi.org/10.1090/S0002-9939-1970-0251010-X)
- [Lenstra on divisors in residue classes](https://doi.org/10.1090/S0025-5718-1984-0726007-1)
- [Coppersmith, Howgrave-Graham and Nagaraj on finding divisors in a residue class](https://doi.org/10.1090/S0025-5718-07-02007-8)
- [Brent's construction of cyclotomic factor identities](https://maths-people.anu.edu.au/~brent/pub/pub135.html)
- [Cunningham factor tables and methods](https://homes.cerias.purdue.edu/~ssw/cun/third/index.html)
- [Factorization of the ninth Fermat number](https://doi.org/10.1090/S0025-5718-1993-1182953-4)
- [CADO-NFS implementation](https://cado-nfs.gitlabpages.inria.fr/)

[Back to project README](../../README.md)
