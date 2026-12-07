<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Elliptic curves for finding and proving factors

[Back to project README](../../README.md)

The elliptic curve method (ECM) searches for a factor using arithmetic on a curve.
This note describes two experiments for maintainers. One would share work across
the library's existing curves. The other would use a genus-two curve to compute on
two elliptic curves at once. A separate worked example proves that a recovered
factor is prime. [Prime factor research](prime-factor-research.md)

### Point orders and factor discovery

Let `p` be a prime factor of the input `N`. The first stage multiplies a point by
the least common multiple of the integers from 1 through the bound `B1`. The
result is the identity modulo `p` when the order of the point divides that
multiple. The order is the smallest positive multiplier that gives the identity.
It can be smaller than the number of points on the curve. The second stage can
also succeed when one prime between `B1` and `B2` remains in the point order.
A greatest common divisor reveals a factor when the computation distinguishes
divisors of `N`. The existing Suyama curve family already favors small divisors
of the group order, including a factor of 12 at primes of good reduction
away from 2 and 3. [Current method and bounds](../../src/factor-finding.hpp)

### Planned experiment with shared work

For each curve, the first stage lists the prime powers again and groups them
into 64-bit multipliers. The polynomial second stage builds tables for a
number-theoretic transform, a method for multiplying polynomials exactly.
The transform roots, scales and inverses repeat across curves with the same
plan. The final reconstruction constants also match when the modulus is the
same. Each curve needs its own point coordinates and the product tree formed
from its points. The standard second stage used in the 20-digit target row
has no transform tables to share. [First and second stages](../../src/factor-finding.cpp)
· [Transform setup](../../src/polynomial-arithmetic.cpp)

Measure the time and bytes spent on those tables before retaining them across
curves. Compare one curve with a fixed batch at the same bounds. For parallel
batches, count total CPU time as well as elapsed time. A worker that finishes
a later curve first may have found a different divisor than an earlier curve.
Collecting results in seed order preserves the existing repeatable answer.
Limit simultaneous second stages by their combined memory estimate. The
current planner allows up to 256 MiB per polynomial second stage. The gain
from sharing or scheduling has yet to be measured in this library.
[Factor search order](../../src/big-number-theory.cpp) · [Stage limits](../../src/factor-finding.hpp)

### Planned experiment with genus-two curves

A genus-two curve has an associated group called its Jacobian. Over a field
with `p` elements, that group has roughly `p²` elements. An ordinary elliptic
curve has roughly `p`. Romain Cosset chose Jacobians with a map to a product
of two elliptic curves. His first stage uses a Kummer surface, where a point
and its negative share coordinates. He maps the result back to both elliptic
curves and can run a second stage on each. Either component may reveal a
factor. The starting point must have infinite order on both components before
reduction. After reduction, the orders can be correlated. Cosset gives an
example in which the presence of points of order four on one curve constrains
the other. [Cosset, sections 2 and 3](https://arxiv.org/abs/0905.2325)

The choice of the two elliptic curves matters. Elliptic curves related by an
isogeny defined over the field with `p` elements have the same group order.
An isogeny is a map of groups with a finite kernel. Moving a point through
such a map may simplify the arithmetic, but the two group orders have
identical prime factors. In Cosset's construction, the isogeny connects the
Jacobian to the product of the two elliptic curves. [Tate's theorem on abelian varieties over finite fields](https://doi.org/10.1007/BF01404549)

Cosset's Table 4 compares one genus-two first stage with two GMP-ECM first
stages at `B1 = 10,000,000` on a 2.4 GHz Core 2. His time ratios were 1.15
at 100 decimal digits, 1.00 at 250 digits and 0.89 at 1,000 digits. These
sizes describe the integer being factored. The library's ECM schedule labels
its rows by the digits in the factor sought. The historical timings cover stage one.
A comparison on current hardware also needs curve construction, conversion
of the points and the cost of both second stages. [Cosset, Table 4](https://arxiv.org/abs/0905.2325)
· [Library ECM schedule](../../src/factor-finding.hpp)

Use the same synthetic composites with known factors to compare two ordinary
Suyama curves, two Suyama curves evaluated in parallel, and Cosset's pair. Vary input size and target-factor size separately. For each
target prime, record each component's hits and how often both hit. The pair's
hit rate equals the sum of the individual rates minus the observed joint
rate. Check every reported factor by division. Compare CPU seconds per
verified split, elapsed time and peak memory under the same stopping rule.
Also count trials that return no factor. This comparison tests whether the
genus-two arithmetic earns its extra cost over current elliptic-curve methods.
[ECM using Edwards curves](https://doi.org/10.1090/S0025-5718-2012-02633-0)

### Proving a recovered factor

The previous experiment on elliptic curve primality proving (ECPP) widened
the search for a proof of a *given* integer. It produced a checked certificate
for an input the original table could not prove. It measured neither ECM
factor searches nor the construction below. [ECPP measurements](experiment-evidence/03-elliptic-curves/study-notes.md)

Here is a small proof using two independent points. Take `N = 113` and the
curve `y² = x³ + 5x`. The curve has good reduction at every prime divisor
of `N`, since its discriminant is −8,000 and is coprime to 113. The value
`i = 15` satisfies `i² ≡ −1 (mod 113)`. Thus the map
`J(x,y) = (−x, i y)` preserves the curve, and applying it twice negates
the point. This map is an example of complex multiplication.

The point `P = (2,40)` lies on the curve. The addition formulas modulo 113
give `2P = (11,16)`, `3P = (82,98)` and `4P = (82,15) = −3P`. For example,
doubling `P`, adding `P` to `2P`, and doubling `2P` use denominators
80, 9 up to sign, and 32. Each is coprime to 113, so these calculations
remain valid modulo every prime divisor `p` of 113. Consequently `7P = 0`
and the affine point `P` has order exactly 7 modulo every such `p`.

If `J(P)` were a multiple `aP` modulo `p`, applying `J` again would give
`a² ≡ −1 (mod 7)`. The squares modulo 7 are 0, 1, 2 and 4. Thus `P` and
`J(P)` generate a subgroup of 49 points. Hasse's bound gives at most
`(√p + 1)²` points on the curve, so `p ≥ 36`. A composite 113 would have a
prime divisor at most `√113 < 11`. This proves 113 prime.

The same argument needs a proven prime `q ≡ 3 (mod 4)`, a suitable square
root of −1 modulo the candidate, good reduction and a point of exact order
`q` at every prime divisor. The size test is `(q − 1)² > √N`. Finding these
data for a general candidate could cost more than its existing primality
proof. The example establishes the proof rule. Its construction cost and
success rate for large inputs are open experimental questions. The present
certificate checker has no step for this rule. [Primality certificate format](../certificate-format.md)
· [Primality proving with complex multiplication](https://arxiv.org/abs/1404.0107)

### Conclusion

Measure repeated setup in the existing curve search first. A genus-two comparison
can then show whether sharing the point arithmetic saves more than simply
running ordinary curves together. For the worked primality proof, measure how
long it takes to find the curve and the point that let a checker finish.

### Additional resources

- [Prime factor research](prime-factor-research.md)
- [First and second stages of factor finding](../../src/factor-finding.cpp)
- [Curve families, schedule and limits](../../src/factor-finding.hpp)
- [Factor search order](../../src/big-number-theory.cpp)
- [Transform and reconstruction tables](../../src/polynomial-arithmetic.cpp)
- [Previous ECPP measurements](experiment-evidence/03-elliptic-curves/study-notes.md)
- [Primality certificate format](../certificate-format.md)
- [Factorization with genus 2 curves, by Cosset](https://arxiv.org/abs/0905.2325)
- [Endomorphisms of abelian varieties over finite fields, by Tate](https://doi.org/10.1007/BF01404549)
- [ECM using Edwards curves, by Bernstein, Birkner, Lange and Peters](https://doi.org/10.1090/S0025-5718-2012-02633-0)
- [A framework for deterministic primality proving using elliptic curves with complex multiplication](https://arxiv.org/abs/1404.0107)

[Back to project README](../../README.md)
