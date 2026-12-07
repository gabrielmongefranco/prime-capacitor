<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Derivations behind the structured-number results

[Back to project README](../README.md)

Three functions in the library rest on a short mathematical argument rather than on a
measurement. This page writes those arguments out in full, so a reader can check them without
trusting the code. It covers the bound that makes `combinatorial_factor_bound` complete, the
formulas that let the q-factorial and q-binomial exponents be found without building the
number, and the identity that splits numbers of the form 4y^4 + 1. The
[research on factoring](research-factoring.md) page reports what was tried; this page proves
the parts the library depends on.

The arguments use ordinary algebra and one standard result about factorials. If you only want
to use the functions, read the [usage page](usage.md) instead.

### Bound on the prime factors of the combinatorial families

The library recognizes three families of numbers: the central binomial coefficients
C(2n, n), the Catalan numbers C_n, and the ternary Fuss-Catalan numbers F_n. For any member of
any of the three, every prime factor is at most twice the bit length of the number itself.
That is what `combinatorial_factor_bound` returns, and it is why running `factor_with_bound`
with that bound factors such a member completely.

Write b for the bit length of the value, so b = floor(log2 N) + 1.

**Central binomial coefficients and Catalan numbers.** The Catalan numbers are
C_n = C(2n, n) / (n + 1). From C_1 = 1 and the ratio

    C_(n+1) / C_n = (4n + 2) / (n + 2)

the ratio is at least 2 for every n of at least 1, because 4n + 2 >= 2n + 4 reduces to n >= 1.
So C_n >= 2^(n - 1), which means C_n has at least n bits, and C(2n, n) is larger still, so it
has at least n bits too. In both cases b >= n. Both numbers divide (2n)!, so every prime factor
is at most 2n, and 2n <= 2b.

**Ternary Fuss-Catalan numbers.** These are F_n = C(3n, n) / (2n + 1). From the factorials,

    F_(n+1) / F_n = 3(3n + 1)(3n + 2) / [(2n + 2)(2n + 3)]

This ratio is at least 4 for every n of at least 2. Clearing the denominator turns that
statement into 27n^2 + 27n + 6 >= 16n^2 + 40n + 24, which is 11n^2 - 13n - 18 >= 0, which
factors as (n - 2)(11n + 9) >= 0. Both factors are at least 0 when n is at least 2.

Since F_2 = 3, it follows that F_n >= 3 * 4^(n - 2), so b >= 2n - 2. Every prime factor of F_n
is at most 3n, because F_n divides (3n)!. For n of at least 4 that gives
3n <= 4n - 4 <= 2b, which is the bound. Only F_2 = 3 and F_3 = 12 are left, and the largest
prime factor of each is 3, which is below twice their bit lengths.

**The family has to be named.** The bound holds for these three families and not for
Fuss-Catalan numbers of unrestricted arity. For arity a, the value at index 2 is

    C(2a, 2) / (2a - 1) = [a(2a - 1)] / (2a - 1) = a

so every integer of at least 2 is a Fuss-Catalan number of some arity. The value 7 has 3 bits,
and 7 is greater than 6, so a bound of twice the bit length would miss its only prime factor.
This is why the library fixes the arity at 3 rather than searching over arities.

**What the bound does not say.** A number can have every prime factor below twice its bit
length without belonging to any of the three families; 10 = 2 * 5 is one. The bound decides
nothing about membership. It only guarantees that bounded factoring finishes the job for a
member.

### Prime exponents of q-factorials and q-binomials

The q-factorial is [n]_q! = R_1(q) R_2(q) ... R_n(q), where
R_j(q) = (q^j - 1) / (q - 1) is the number written as j ones in base q. These numbers grow far
too fast to build: [10^12]_3! has about 7.9 * 10^23 bits. The library still returns the exact
exponent of any prime in one, in about a microsecond, because the exponent follows a closed
formula.

**Which blocks a prime divides.** Fix a prime p. If p divides q, then every R_j leaves a
remainder of 1 when divided by p, so the exponent is 0. Otherwise p divides R_j exactly when j
is a multiple of a block length r, where

| Case | Block length r |
| --- | --- |
| p = 2 and q odd | 2 |
| p odd and p divides q - 1 | 1 |
| any other odd p | the multiplicative order of q modulo p |

**How much it divides by.** The lifting-the-exponent lemma gives the exponent for a multiple of
r directly. Let e be the exponent of p in R_r(q). For j = r t, the exponent of p in R_j is
e plus the exponent of p in t. Summing over the multiples of r up to n, and writing
m = floor(n / r), the exponent of p in [n]_q! is

    m * e + (the exponent of p in m!)

The second term is Legendre's formula, which is the sum of floor(m / p^i) over i = 1, 2, 3 and
so on. So the whole answer needs one multiplicative order, one small exponent e, and a short
sum. None of it touches the full number.

For q-binomial coefficients, [n choose k]_q = [n]_q! / ([k]_q! [n - k]_q!).
Use the same block length r for all three q-factorials. Let a = floor(n / r),
b = floor(k / r), and c = floor((n - k) / r). If v_p(x) is the exponent of p
in x, the exponent in the coefficient is

    (a - b - c) * e + v_p(a!) - v_p(b!) - v_p(c!)

Because n = k + (n - k), the difference a - b - c is either 0 or 1. When it
is 0, the factorial terms count the carries in b + c in base p, as in
Kummer's theorem. When it is 1, the factorial terms also include v_p(a),
since a! = a * (b + c)!. The extra block contributes e = v_p(R_r(q)).

For example, with n = 2, k = 1, and p = 2, both q = 3 and q = 7 give r = 2
and block counts 1, 0, and 0. The factorial terms all vanish. For q = 3 the
extra block is R_2(3) = 4, giving exponent 2. For q = 7 it is R_2(7) = 8,
giving exponent 3.

**A worked example.** [10^12]_3! has exponent 1,499,999,999,987 at the prime 2 and
312,499,999,997 at the prime 5. Written in decimal, it therefore ends in exactly
312,499,999,997 zeros, since the number of trailing zeros is the smaller of the two. The
library returns both in microseconds, and the same formulas were checked against direct
integer arithmetic on 6,897 q-factorial and 117,249 q-binomial cases.

### The two parts of 4y^4 + 1

Numbers of the form 4y^4 + 1 split with no search at all, because

    4y^4 + 1 = (2y^2 + 1)^2 - (2y)^2 = (2y^2 - 2y + 1)(2y^2 + 2y + 1)

The middle step is the difference of two squares, and expanding (2y^2 + 1)^2 gives
4y^4 + 4y^2 + 1, from which subtracting 4y^2 leaves 4y^4 + 1. This is Sophie Germain's
identity. Recognizing the form needs only an exact integer fourth root of (N - 1) / 4.

The split is fast but it is not a factorization. Each part can be composite. With
y = 2^1024 + 1, the value has 4,099 bits and the two parts have 2,050 bits each, and the
smaller part is divisible by 5. This is why `split_sophie_germain` labels each part with its
proven status, prime or composite or unknown, rather than reporting the two parts as prime
factors. A caller who needs the full factorization has to carry on from the parts.

### Conclusion

You can now check the three arguments the library leans on, and see where each one stops. The
bound is complete only for the three named families, the exponent formulas need the expression
parameters rather than the number, and the identity gives two cofactors rather than primes. The
[usage page](usage.md) shows the functions that implement them, and
[factoring, modular tools, and proofs](factoring-and-proofs.md) places them among the other
factoring methods.

### Additional resources

- [Catalan numbers and lattice paths, NIST Digital Library of Mathematical Functions](https://dlmf.nist.gov/26.5)
- [Gessel, "Lagrange inversion", section 3.3 on Fuss-Catalan numbers](https://peeps.unet.brandeis.edu/~gessel/homepage/papers/Lagrange.pdf)
- [Granville, "Binomial coefficients modulo prime powers", with Kummer's carry theorem](https://www.math.mcgill.ca/darmon/courses/10-11/nt/Granville-appendices.pdf)
- [Chen and Hou, "Factors of the Gaussian coefficients"](https://doi.org/10.1016/j.disc.2006.03.031)
- [Research on factoring](research-factoring.md)
- [Usage of the C++ library](usage.md)

[Back to project README](../README.md)
