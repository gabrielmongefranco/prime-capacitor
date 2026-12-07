#define main benchmark_main
#include "experiment.cpp"
#undef main
int main() {
    auto psp=BigInteger::from_decimal("318665857834031151167461");
    auto p=BigInteger::power_of_two(89).minus(1);
    std::vector<BigInteger> v{psp,p};
    for (auto threads:{1,2,4}){
        U calls=0; auto first=first_passing(v,0,threads,calls);auto second=first_passing(v,first+1,threads,calls);
        if(first!=0||second!=1 || is_prime(v[first])||!is_prime(v[second]))return 1;
        std::cout<<threads<<" validated composite first survivor then prime\n";
    }
}
