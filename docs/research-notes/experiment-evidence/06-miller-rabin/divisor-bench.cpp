#include <algorithm>
#include <array>
#include <cstdint>
#include <ctime>
#include <iostream>
#include <string>
#include <vector>
#include <prime-capacitor/prime-capacitor.hpp>
unsigned long long study_cutoff = 0;
bool study_square=false;
int main() {
  unsigned bits, cut;
  std::string value;
  while(std::cin >> bits >> cut >> value) {
    const auto n = prime_capacitor::BigInteger::from_decimal(value);
    const unsigned old = static_cast<unsigned>(std::uint64_t(bits)*bits*480453014/1000000000);
    const std::array<unsigned,3> cap = {old, cut, cut};
    auto samples=[&](unsigned capval, unsigned repeats) {
      study_cutoff=capval;
      const std::clock_t begin=std::clock();
      for(unsigned i=0;i<repeats;++i)
        if (!prime_capacitor::is_prime_bounded_base(n,1)) std::abort();
      return double(std::clock()-begin)/CLOCKS_PER_SEC;
    };
    const unsigned repeats=std::max(1u,static_cast<unsigned>(.10/samples(old,1)));
    std::array<unsigned,3> order = {0,1,2};
    unsigned block=0;
    do {
      ++block;
      for(unsigned c: order) {
        study_square=(c==1);
        std::cout << bits << ' ' << value << ' ' << block << ' ' << cap[c] << ' '
                  << c << ' ' << repeats << ' ' << samples(cap[c],repeats)/repeats << std::endl;
      }
    } while (std::next_permutation(order.begin(),order.end()));
  }
}
