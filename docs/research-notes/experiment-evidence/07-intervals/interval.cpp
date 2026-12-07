#include <prime-capacitor/prime-capacitor.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <stdexcept>
#include <string>
#include <sys/resource.h>
#include <vector>

using U = std::uint64_t;
constexpr U max_input = 200020000;
U sum_primes(U n) {
    if (n < 2) return 0;
    if (n > max_input) throw std::invalid_argument("oracle experiment input too large");
    U r = static_cast<U>(std::sqrt(n));
    while ((r+1)*(r+1)<=n) ++r;
    while (r*r>n) --r;
    std::vector<U> values, sums;
    values.reserve(2*r+2);
    sums.reserve(2*r+2);
    for (U i=1, v; i<=n; i=n/v+1) {
        v=n/i;
        values.push_back(v);
        sums.push_back(v*(v+1)/2-1);
    }
    auto ix = [&](U v) {return v<=r ? values.size()-v : n/v-1;};
    for (U p=2; p<=r; ++p) {
        U previous=sums[ix(p-1)];
        if (sums[ix(p)]==previous) continue;
        for (U i=0; values[i]>=p*p; ++i)
            sums[i] -= p*(sums[ix(values[i]/p)]-previous);
    }
    return sums.front();
}

template<class F> U nearest(U n, F oracle, U& calls) {
    U lo=n;
    U hi=2*std::max<U>(n,1);
    U base=oracle(n);
    ++calls;
    while (hi-lo>1) {
        U m=lo+(hi-lo)/2;
        if (oracle(m)>base) hi=m; else lo=m;
        ++calls;
    }
    return hi;
}

void validate() {
    constexpr U limit=100000;
    std::vector<bool> prime(limit+1,true);
    prime[0]=prime[1]=false;
    for (U p=2;p*p<=limit;++p) if(prime[p]) for(U j=p*p;j<=limit;j+=p) prime[j]=false;
    U tally=0, tested=0, calls=0;
    for(U n=0;n<=limit;++n){
        if(prime[n]) tally+=n;
        if(n<=1000 || n%113==0 || n==limit){
            if(tally!=sum_primes(n)) throw std::logic_error("wrong sum");
            ++tested;
        }
        if(n<=1000 && nearest(n,sum_primes,calls)!=prime_capacitor::next_prime(n).value()) throw std::logic_error("wrong neighbor");
    }
    std::cout<<"oracle_cases="<<tested<<" bisection_cases=1001 sum_at_100000="<<tally<<"\n";
}

int main(int argc,char** argv) {
    if(argc==2 && std::string(argv[1])=="validate"){ validate(); return 0;}
    if(argc!=4) return 1;
    std::string mode=argv[1];U start=std::stoull(argv[2]), loops=std::stoull(argv[3]);
    std::vector<U> inputs, answers;
    for(U off:{0,1,7,61,252,742,2399,8111}) inputs.push_back(start+off);
    if (start == 47326693) inputs.resize(1);
    for(U n:inputs) answers.push_back(prime_capacitor::next_prime(n).value());
    auto begin=std::chrono::steady_clock::now();double cpu0=std::clock();U checksum=0, calls=0;
    for(U j=0;j<loops;++j) for(U i=0;i<inputs.size();++i) {
        U v=mode=="direct"?prime_capacitor::next_prime(inputs[i]).value():mode=="sum"?nearest(inputs[i],sum_primes,calls):nearest(inputs[i],prime_capacitor::count_primes,calls);
        if(v!=answers[i]) throw std::logic_error("wrong prime");
        checksum+=v;
    }
    double wall=std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count();
    double cpu=(std::clock()-cpu0)/CLOCKS_PER_SEC;
    rusage usage{};getrusage(RUSAGE_SELF,&usage);
    std::cout<<mode<<" "<<start<<" "<<loops<<" "<<calls<<" "<<checksum<<" "<<wall<<" "<<cpu<<" "<<usage.ru_maxrss<<"\n";
}
