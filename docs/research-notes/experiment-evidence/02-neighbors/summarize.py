from collections import defaultdict
from csv import reader
from math import prod
from pathlib import Path
from statistics import median
import sys

source = Path(sys.argv[1] if len(sys.argv) > 1 else 'samples-cpu.csv')
samples = defaultdict(list)
for row in reader(source.open()):
    if len(row) not in (6, 7) or not all(value.isdecimal() for value in row[3:]):
        continue
    variant, group, label, size, iteration, *times = row
    samples[group, label, int(size), variant].append(tuple(map(int, times)))
ordinary = defaultdict(list)
for group, label, bits in sorted(set((group, label, bits) for group, label, bits, variant in samples)):
    baseline = samples[group, label, bits, 'baseline']
    prototype = samples[group, label, bits, 'prototype']
    if not baseline or not prototype:
        continue
    baseline_median = tuple(median(values) for values in zip(*baseline))
    prototype_median = tuple(median(values) for values in zip(*prototype))
    if group == 'ordinary':
        ordinary[bits].append((baseline_median, prototype_median))
        continue
    ratio = tuple(a / b for a, b in zip(baseline_median, prototype_median))
    print(group, label, len(baseline), len(prototype), baseline_median, prototype_median,
          tuple(round(value, 2) for value in ratio))
for bits, pairs in sorted(ordinary.items()):
    ratios = list(zip(*(tuple(a / b for a, b in zip(base, proto)) for base, proto in pairs)))
    print('ordinary', bits, len(pairs), 'baseline/prototype median, range',
          [(round(median(values), 3), round(min(values), 3), round(max(values), 3)) for values in ratios])
    print('geomeans', [round(prod(values)**(1/len(values)), 3) for values in ratios])
