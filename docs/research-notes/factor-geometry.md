<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## The geometry of a factor pair

[Back to project README](../../README.md)

For a positive integer $N$, a lattice point on the curve $xy=N$ gives two
factors. For example, $(3,5)$ gives the factors of 15. This note examines which
geometric and analytic measurements can recover those points, and what it costs
to compute each measurement. The [prime factor research report](prime-factor-research.md)
puts these results in the context of the library.

### The principal Dirichlet character

The principal character modulo $N$ is the function that returns 1 for integers
coprime to $N$ and 0 otherwise. Write it as $\chi_0$. For complex $s$ with
real part greater than 1, the Euler product gives

$$
L(s,\chi_0)=\zeta(s)\prod_{p\mid N}(1-p^{-s}).
$$

The finite product runs over the distinct prime factors. For $N=15$, its terms
are $1-3^{-s}$ and $1-5^{-s}$. Changing 15 to 45 leaves both terms the same.
On the imaginary axis the factor for $p$ vanishes at every
$s=2\pi i k/\log p$, where $k$ is an integer. Thus a prime gives a spacing
that identifies it if that spacing can be recovered. The displayed product
requires the prime divisors as input. Computing $\chi_0$ at a chosen integer
requires just a greatest common divisor, but getting a complete zero spacing
from such evaluations is a separate numerical and arithmetic problem.
[NIST's Euler product for Dirichlet L-functions](https://dlmf.nist.gov/25.15.E2)

The published Lean statements for the generalized Riemann hypothesis locate
zeros in the *open* strip $0<\operatorname{Re}(s)<1$. The finite-product zeros
above lie on its boundary at real part zero. Inside the strip, every finite
factor is nonzero, so the principal L-function has the same zeros as zeta. The Lean result supplies
a theorem about their location. Extracting a factor would require a method
with a bound on sampling, precision and running time.
[Formal Dirichlet statements](https://github.com/leanprover-community/riemann-hypothesis/blob/40e56bab026552e089d7afcfeff08d2defb9c005/src/Statements.lean#L6-L12)

The pole at 1 gives a precise numerical target. Its residue is
$\prod_{p\mid N}(1-1/p)=\varphi(N)/N$, where $\varphi(N)$ counts the units
modulo $N$. An estimate with certified absolute error less than $1/(2N)$
would give $\varphi(N)$ by multiplying by $N$ and rounding. For distinct
primes $N=pq$, this gives $p+q=N+1-\varphi(N)$ and hence both factors.
The Lean nonvanishing theorem excludes the principal pole. Its zero
locations supply no estimate of this residue to that precision.
In the direct series, the coefficients agree with those of the zeta function
at every integer smaller than the least prime divisor of $N$.

### The cone and its integer slice

Set $u=x+y$ and $v=x-y$. The equation $xy=N$ becomes $u^2-v^2=4N$.
Adding a coordinate $z$ gives the cone $u^2-v^2=4Nz^2$. To recover
positive integer factor pairs from its slice $z=1$, keep $u>|v|$ and require
$u$ and $v$ to have the same parity. The factors are $(u+v)/2$ and
$(u-v)/2$. For $N=15$, the point $(u,v,z)=(8,2,1)$ gives 5 and 3.

The continuous cone already has a rational direction for every positive
rational $r$, from the pair $(r,N/r)$. Scaling such a direction to an
integer point can give $z>1$. Dividing its coordinates by $z$ then returns
a rational pair. An extraction method must enforce integrality on the
original slice or produce a proper divisor by some other exact test.

### Area and lattice points between hyperbolas

Choose integer endpoints $1\le A\le B$ and $N\ge2$. Between the curves
$xy=N-1$ and $xy=N$, the vertical thickness at $x$ is $1/x$.
The area over $A\le x\le B$ is $\log(B/A)$ for every such $N$.
The same value occurs in the continuous shell integral
$\int_A^B\int_0^\infty\delta(xy-N)\,dy\,dx$, where the Dirac delta
selects the level $xy=N$. Integrating over $y$ contributes $1/x$ at each $x$.
The integer count in the region between the two curves, with the lower curve excluded, is

$$
\sum_{d=A}^{B}\left(\left\lfloor\frac{N}{d}\right\rfloor-
                       \left\lfloor\frac{N-1}{d}\right\rfloor\right).
$$

Each term is 1 exactly when $d$ divides $N$. For $A=2$ and $B=4$ the area is
$\log 2$ for both 15 and 17. The integer counts are 1 and 0, respectively.

This distinction matters when replacing a curved region by straight sides.
At $x+h$ the gap between $N/(x+h)$ and its tangent at $x$ is exactly
$Nh^2/[x^2(x+h)]$. Keeping that gap below the shell thickness $1/(x+h)$
requires $|h|<x/\sqrt N$. Near $x=\sqrt N$ this construction covers only
a few integer columns per tangent. Barvinok's fixed-dimension counting
theorem applies to rational polyhedra given by linear inequalities. Converting
a curved shell to such input has its own cost.
[Barvinok's polyhedron counting theorem](https://doi.org/10.1287/moor.19.4.769)

### Vertices that disappear

Let $K_N$ be the convex hull of the positive integer points with $xy\ge N$.
A convex hull is the smallest convex set containing the given points.
If $de=N$, every point used to form $K_N$ satisfies

$$
ex+dy\ge2\sqrt{de\,xy}\ge2N.
$$

Equality occurs only at $(d,e)$. The supporting line therefore touches the
hull at that one vertex. At level $N+1$ the bound rises to
$2\sqrt{N(N+1)}>2N$, so the vertex disappears. Every old vertex with $xy>N$
remains in the smaller hull and remains a vertex. Consequently the vertices
of $K_N$ missing from $K_{N+1}$ are exactly the ordered factor pairs of $N$.
Additional vertices can appear on the new boundary. Comparing the two vertex
counts alone loses the identities of the points.

Alcántara and coauthors give a method to list the vertices in logarithmic
time per vertex. Balog and Bárány show that the full hull has a vertex count
of order $N^{1/3}\log N$. An algorithm that emits the full list incurs at
least this output cost, even when $N$ has only two prime factors. The cost
grows exponentially in the number of bits needed to write $N$.
[Vertex enumeration](https://arxiv.org/abs/2501.19193) ·
[Number of hull vertices](https://arxiv.org/abs/2602.06897)

A research experiment could walk the two hulls together. To skip an angular
interval, it would need a certificate that the two boundaries agree for
*every* supporting direction in that interval. Agreement at two sampled
directions alone leaves open what happens between them. Count the directions
actually certified, the individual vertices visited, and the work spent on
unsuccessful skips. Two independent hull walks give an exact comparison.

### A third coordinate that measures divisor sizes

Let $H(N)$ count positive triples with $xy\le N$ and $1\le z\le x$.
Each lattice point $(x,y)$ contributes exactly $x$ choices of $z$. Thus

$$
H(N)=\sum_{x=1}^{N}x\lfloor N/x\rfloor,\qquad
H(N)-H(N-1)=\sum_{d\mid N}d.
$$

If $N=pq$ with two distinct primes, subtracting $N+1$ from this difference
gives $p+q$. The two roots of $t^2-(p+q)t+N=0$ recover the factors.
For 15 the difference is $1+3+5+15=24$, giving $p+q=8$.
The formula changes for $N=p^2$, whose divisor sum is $1+p+p^2$.

Mark Kim's preprint describes a weighted hull walk for isolated values of
$H(N)$. It reports numerical checks through $10^{18}$ and discusses how the
work grows with the number of edges and their directions. A comparison that
evaluates both levels together must account for the cost of finding shared
edges. For the unweighted count, Richard Sladkey gives a geometric algorithm,
and Darren Li's preprint gives an analytic algorithm with expected time
$N^{9/28+o(1)}$. A first difference of the unweighted count gives only the
number of divisors. [Weighted hull walk](https://doi.org/10.5281/zenodo.23615982) ·
[Sladkey's geometric method](https://arxiv.org/abs/1206.3369) ·
[Li's analytic method](https://arxiv.org/abs/2609.29949)

### Rational slopes over a short interval

For positive coprime weights $u,v$, any divisor $d$ in $[A,B]$ gives an
integer $s=ud+vN/d$. The real function $f(x)=ux+vN/x$ is convex. Its maximum
on the interval occurs at an endpoint. Its minimum occurs at
$\sqrt{vN/u}$ if that lies in the interval, or at the closer endpoint
otherwise. Only integers between those two values need a test.

For each such $s$, check whether $s^2-4uvN$ is a nonnegative square. The
quadratic $ud^2-sd+vN=0$ then gives up to two possible divisors. Check that
each is a positive integer in the interval and divides $N$. Square and
division tests make the result exact. For $N=77$, weights $u=v=1$, and the
interval $[7,9]$, the only possible integer level is 18. Its discriminant is
16, giving roots 7 and 11. Only 7 belongs to the interval.

A possible experiment would compare several small rational approximations
$u/v$ to $N/x^2$ near the center of each interval. Score each by the number
of integer levels left after rejecting discriminants with impossible square
remainders. Include the time to choose each slope and check the endpoints.
Compare with Lehman's method and with Hiary's existing use of rational
approximations and asymmetric intervals. Intervals far from a favorable
tangency are as important as those near one.
[Lehman's factoring method](https://doi.org/10.1090/S0025-5718-1974-0340163-2) ·
[Hiary's interval method](https://arxiv.org/abs/1408.2608)

### Quadratic forms and the topograph

A binary quadratic form assigns the integer $Ax^2+Bxy+Cy^2$ to a pair
$(x,y)$. Conway's topograph arranges values on primitive lattice directions
in a tree, where neighboring directions form lattice bases. A change of
integer basis preserves the discriminant $B^2-4AC$. For the form
$x^2-Ny^2$ this gives $4N$ in every such basis.
Telescoping sums along the tree can yield closed formulas for some series.
An application to factoring must still exhibit an integer that splits $N$.
[Kalinin's topograph identities](https://arxiv.org/abs/2510.02082)

For example, a solution of $x^2-Ny^2=1$ gives a square root of 1 modulo $N$.
For odd $N$, if $x$ differs from both 1 and $-1$ modulo $N$, then
$\gcd(x-1,N)$ is a proper factor. With $N=15$, the solution $(4,1)$ gives
$\gcd(3,15)=3$. With $N=65$, the solution $(129,16)$ gives $x=-1$ modulo
65 and the same gcd test returns 1. Counting steps to a *useful* relation,
including walks that produce a trivial root, measures the relevant cost.
Shanks' square form factorization already uses cycles of quadratic forms to
seek factors and supplies a natural comparison.
[Gower and Wagstaff's analysis of square form factorization](https://doi.org/10.1090/S0025-5718-07-02010-8)

### Fourier sums in several dimensions

Write $e_N(t)=\exp(2\pi i t/N)$. For an integer frequency $t$ the full
two-dimensional sum has an exact value,

$$
\sum_{x,y\bmod N} e_N(txy)=N\gcd(t,N).
$$

Summing over $y$ gives zero unless $N$ divides $tx$, in which case it gives
$N$. Exactly $\gcd(t,N)$ residues $x$ meet the condition. With $k$
independent coordinate pairs and phase $t\sum_j x_jy_j$, the answer becomes
$[N\gcd(t,N)]^k$ because the sum factors into $k$ copies. One gcd already
provides the factor information in all these complete sums. Restricted sums
or nonseparable weights require their own analysis.

### Conclusion

For a proposed measurement, specify the integer it returns and show how to
recover a divisor from that integer. For the paired hull walks, the open cost
is finding the sections that can be skipped with proof. For rational slopes,
it is choosing weights that save more exact tests than they consume.
[Prime factor research report](prime-factor-research.md)

### Additional resources

- [Related factoring experiments](../research-factoring.md)
- [Formal statements for the Riemann and Dirichlet hypotheses](https://github.com/leanprover-community/riemann-hypothesis/blob/40e56bab026552e089d7afcfeff08d2defb9c005/src/Statements.lean#L6-L12) and [Dirichlet Euler products](https://dlmf.nist.gov/25.15.E2)
- [Barvinok on linear inequalities](https://doi.org/10.1287/moor.19.4.769), [hyperbola hull enumeration](https://arxiv.org/abs/2501.19193), and [the hull size bound](https://arxiv.org/abs/2602.06897)
- [Weighted divisor sums](https://doi.org/10.5281/zenodo.23615982), [geometric unweighted divisor sums](https://arxiv.org/abs/1206.3369), and [analytic unweighted divisor sums](https://arxiv.org/abs/2609.29949)
- [Lehman's method](https://doi.org/10.1090/S0025-5718-1974-0340163-2) and [Hiary's short intervals](https://arxiv.org/abs/1408.2608)
- [Topograph identities](https://arxiv.org/abs/2510.02082) and [square form factorization](https://doi.org/10.1090/S0025-5718-07-02010-8)

[Back to project README](../../README.md)
