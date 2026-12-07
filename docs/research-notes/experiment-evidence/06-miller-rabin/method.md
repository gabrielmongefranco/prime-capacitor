# Smaller finite witness bound after excluding squares

Research deduction, not reviewed for release. No speed claim applies to APR-CL, ECPP or early rejection at base 2.

## Proper-divisor lemma

Let N be an odd composite, not a square. Write N−1=2^s u with u odd. A unit that passes the strong Miller–Rabin test has a^u=1 modulo N or a^(2^j u)=−1 modulo N for a common j<s. In particular a^(N−1)=1 modulo every divisor of N. The exponent of 2 in the multiplicative order of a modulo each prime factor is the same. In the first case all these exponents are zero. In the second they are all j+1.

There exist a proper divisor d>1 of N and a proper subgroup H of the units modulo d containing the image of every strong liar. These choices only establish existence; the algorithm never has to factor N.

1. If p² divides N, take d=p²<N. The kernel of the power N−1 modulo p² is proper because 1+p has order p modulo p² and p does not divide N−1.
2. If N=pq is squarefree with p<q, take d=q. The multiplicative group modulo q is cyclic and q−1 does not divide N−1, since that integer reduces to p−1 modulo q−1. The same kernel is proper.
3. Otherwise N has at least three distinct prime factors. Choose two, p and q. If the exponents of 2 in p−1 and q−1 differ, take d to be the prime with larger exponent. Every liar is a square modulo d as its order's 2-adic exponent is below the maximum, so the squares give H. If those exponents are equal, a liar is either a square modulo both or a nonsquare modulo both. Take d=pq<N and use the kernel of the product of the two Legendre symbols. That character is nonprincipal by the Chinese remainder theorem.

If every prime base through X passes, N has no prime factor ≤X. Since d is proper, N/d>X, hence d<N/X. For X≥3000 all prime factors of d exceed X and d>3000. Using Lamzouri, Li and Soundararajan, Theorem 1.1(2), any prime outside H at most (ln d)² contradicts the original assumption, provided that (ln d)²≤X. For b-bit N it therefore suffices to choose X≥3000 with sqrt(X)+ln(X)≥b ln(2). Where this is worse, retain the published original bound. One may also choose X≥1500 because every unit of every odd d<3000 is a product of primes at most 1500 modulo d. Indeed, choose signed representatives of magnitude at most (d−1)/2, and represent −1 by 2 times (d−1)/2.

Only Dirichlet GRH enters Theorem 1.1(2). The elementary divisor and group steps use no hypothesis about L-functions. The source of the analytic input is https://arxiv.org/pdf/1309.3595#page=2 . The actual Lean statement is https://github.com/leanprover-community/riemann-hypothesis/blob/original/src/Statements.lean#L6-L12 .

For a purely integer implementation, let B(k)=floor(k²·480453014/10^9) be the library's existing computation. Minimize max(3000,2^j,B(b−j)) over integers j from zero to the bit length of B(b), with b≥65. This ensures d<2^(b−j) and floor((ln d)²)≤B(b−j). Tests are always restricted to prime bases below N. Evaluate the square check only after a successful base-2 test, and check exact square roots only for residues 1 modulo 8. If a deeper sieve independently proves no prime divisor ≤T, one can replace X by max(X,T) in N/X.

## Experiments

Pinned repository b4341a6b8fca82a14298eb451000bf624de26d46. References to added files below apply only to this scratch experiment. Neither test binary is release code.

- proper_divisor.py finds the real-equation cutoffs by integer binary search and validates the sign using mpmath interval arithmetic at 36 decimal digits. proper.tsv lists the sieve range and SymPy exact prime counts.
- subgroup.py tests every unit of every odd composite nonsquare through 5000. subgroup.out records 1,797 moduli, 3,473,606 pairs checked and 17,630 strong liars. For every selected d, at least one unit fell outside H.
- analysis.py tests the first 10,000 base-2 strong pseudoprimes in OEIS A001262, the ten distinct published record values in A014233 and 3,398 distinct labeled odd composites ≥3000 in the repository vector files. These corpora overlap and test only finite behavior. b001262.txt and b014233.txt were retrieved from the corresponding official sequence b-files. analysis.py also reproduces the separate §3.2 bounds in counts.tsv from mpmath interval checks.
- divisor_bench.py builds a source-compatible copy of big-primality.cpp with a runtime cutoff and an optional square check, and links against the existing Release library. Relative to the scratch comparison archive the only differences in the upstream src directory were comments in big-primality.cpp and primality-tests.cpp. Build flags are recorded by the script. divisor-inputs.txt contains all six tested primes, with one 1-mod-8 input at each size to exercise square root. All six passed the existing full bound before inclusion. divisor-bench.tsv was generated with a single library thread and taskset -c 4 on an AMD EPYC 9V74 with AVX-512 IFMA. For each prime each of the six possible orders of baseline, candidate-with-square-check and candidate-without-square-check was timed with std::clock, using repeated calls per sample. Compare each candidate to its same-prime/same-block baseline. This shared CPU produced noisy individual timings. No measurements claim an exhaustive-witness cutoff helps composite inputs already rejected at base 2.
