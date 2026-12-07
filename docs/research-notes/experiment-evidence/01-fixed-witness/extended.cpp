#include <prime-capacitor/prime-capacitor.hpp>
#include <array>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iostream>
#include <string>
#include <sys/resource.h>
#include <vector>
using namespace prime_capacitor;
struct SievePrime {unsigned prime,power,inverse;};
unsigned power(unsigned a,unsigned b,unsigned p) {
    unsigned value=1;
    while(b) { if(b&1) value=value*a%p; a=a*a%p; b>>=1; }
    return value;
}
bool classify(const BigInteger& n, const BigInteger& f, const std::string& which) {
    if(which=="stock")return is_prime(n,Mode::standard,1);
    const auto before=n.minus(1);
    if(power_modulo(BigInteger(3),before.divided_by(BigInteger(2)),n)!=before)return false;
    if(which=="cubic") {
        const auto k=before.divided_by(f), product=k.divided_by(f), sum=k.modulo(f);
        if(product==BigInteger(0) || sum.times(sum)<product.times(4))return true;
        const auto delta=sum.times(sum).minus(product.times(4)), root=integer_square_root(delta);
        return root.times(root)!=delta || root>=sum || sum.minus(root).modulo(BigInteger(2))!=BigInteger(0);
    }
    for(auto d=f.plus(1); d.times(d)<=n;d=d.plus(f))
        if(n.modulo(d)==BigInteger(0))return false;
    return true;
}
int main(int argc,char** argv) {
    if(argc!=6)return 2;
    const std::string which=argv[1]; const bool inside=false; const unsigned scale=std::stoul(argv[5]);
    const unsigned m=std::stoul(argv[3]); const BigInteger f=BigInteger::power_of_two(m);
    std::ifstream stream(argv[4]);std::string g,n;unsigned bits,seed,j;
    std::array<BigInteger,5> expected;
    while(stream>>g>>bits>>seed>>j>>n)if(g==argv[2]&&bits==m)expected[seed]=BigInteger::from_decimal(n);
    const auto start=std::chrono::steady_clock::now();const auto cpu=std::clock();
    std::vector<SievePrime> sieve;
    for(unsigned p=5;p<4096;p+=2)if(is_prime(p)){
        const unsigned a=power(2,m,p);
        sieve.push_back({p,a,power(6*a%p,p-2,p)});
    }
    unsigned candidates=0,blocks=0;
    for(unsigned s=0;s<5;s++) {
        const unsigned shift=6000*s+(7-(4*scale+6000*s)%6)%6;
        // m even: 2^(m-1) = 2 (mod 6), 2^m = 4 (mod 6).
        auto first=f.times(scale).plus(shift);
        for(unsigned block=0;;block++) {
            std::array<bool,128> marked{};blocks++;
            for(auto [p,a,inv]:sieve) {
                unsigned k=((a*(scale%p))+shift+(block*768))%p;
                unsigned rem=(a*k+1)%p;
                for(unsigned pos=((p-rem)*inv)%p;pos<128;pos+=p)marked[pos]=true;
            }
            bool found=false;
            for(unsigned pos=0;pos<128;pos++)if(!marked[pos]){
                auto candidate=first.plus(6*(block*128+pos)).times(f).plus(1);
                candidates++;
                if(classify(candidate,f,which)) {
                    if(candidate!=expected[s])return 3;
                    found=true;break;
                }
            }
            if(found)break;
        }
    }
    rusage mem;getrusage(RUSAGE_SELF,&mem);
    std::cout<<argv[1]<<" "<<argv[2]<<" "<<m<<" "<<blocks<<" "<<candidates<<" "<<1000.*(std::clock()-cpu)/CLOCKS_PER_SEC<<" "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<" "<<mem.ru_maxrss<<"\n";
}
