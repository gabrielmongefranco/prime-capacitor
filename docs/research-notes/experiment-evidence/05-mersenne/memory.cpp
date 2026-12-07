#include "big-number-arithmetic.cpp"
#include "special-forms.hpp"
#include <chrono>
#include <fstream>
#include <sstream>
#include <ctime>
#include <gmp.h>
#include <iostream>
#include <string>
#include <sys/resource.h>
using namespace prime_capacitor::detail;

struct Times { double cpu; double wall; };
Times now() {
    timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    const auto w = std::chrono::steady_clock::now().time_since_epoch();
    return {t.tv_sec + t.tv_nsec * 1e-9, std::chrono::duration<double>(w).count()};
}
struct Engine {
    MersenneModulus modulus;
    Words product;
    Words scratch;
    bool use_adx;
    size_t threshold;
    Engine(unsigned p, size_t t) : modulus(p), product(2 * modulus.size()), scratch(t?karatsuba_scratch_words(modulus.size(), t):0), use_adx(row_kernel_available()), threshold(t) {}
    void step(Words &v) {
        if (threshold) karatsuba_square_into(v.data(), v.size(), product.data(), scratch.data(), threshold, use_adx);
        else square_words(v.data(), v.size(), product.data(), use_adx);
        modulus.reduce(product.data(), v.data());
        modulus.subtract_two(v.data());
    }
};
Words dense_start(unsigned p) {
    Engine e(p, 64);
    Words v(e.modulus.size());
    v[0] = 4;
    unsigned warm = 12;
    for(unsigned b=p;b;b>>=1) ++warm;
    for(unsigned j=0;j<warm;++j) e.step(v);
    return v;
}
Words oracle(const Words& start, unsigned p, unsigned rounds) {
    mpz_t value,mod;
    mpz_inits(value,mod,nullptr);
    mpz_setbit(mod,p); mpz_sub_ui(mod,mod,1);
    mpz_import(value,start.size(),-1,8,0,0,start.data());
    for(unsigned j=0;j<rounds;++j) {
        mpz_mul(value,value,value); mpz_sub_ui(value,value,2); mpz_mod(value,value,mod);
    }
    Words out(start.size(),0);size_t used;
    mpz_export(out.data(),&used,-1,8,0,0,value);
    mpz_clears(value,mod,nullptr);
    return out;
}
int main(int ac, char** av) {
    if (ac!=7) return 2;
    const bool full=std::string(av[1])=="full";
    const unsigned p=std::stoul(av[2]), rounds=full?p-2:std::stoul(av[3]);
    const size_t threshold=std::stoul(av[4]); const int repeat=std::stoi(av[5]); const bool check=std::stoi(av[6]);
    Engine e(p,threshold); Words start(e.modulus.size());
    if (full) start[0]=4; else {
        std::uint64_t x=1907;
        for(auto &word : start){x^=x<<13; x^=x>>7; x^=x<<17; word=x;}
        if (p%64) start.back() &= (std::uint64_t{1}<<(p%64))-1;
    }
    Words expected;
    if (check) expected=oracle(start,p,rounds);
    for(int trial=0;trial<repeat;++trial) {
        Words v=start;
        const Times a=now(); for(unsigned j=0;j<rounds;++j) e.step(v);
        const Times b=now();
        if(check && v!=expected) {std::cerr<<"GMP mismatch\n";return 1;}
        bool zero=std::all_of(v.begin(),v.end(),[](Word x){return x==0;});
        if(full && (p==521||p==4423||p==9941||p==19937||p==44497||p==86243||p==132049||p==216091)&&!zero) {std::cerr<<"known prime mismatch\n";return 1;}
        rusage ru;getrusage(RUSAGE_SELF,&ru);
        std::ifstream status("/proc/self/status"); std::string line,key; long rss_kib=-1;
        while(std::getline(status,line)){ if(line.rfind("VmHWM:",0)==0){ std::istringstream row(line); row>>key>>rss_kib; break; }}
        std::cout<<av[1]<<','<<p<<','<<rounds<<','<<threshold<<','<<trial<<','<<std::fixed<<(b.cpu-a.cpu)<<','<<(b.wall-a.wall)<<','<<rss_kib<<','<<e.scratch.size()*8<<','<<zero<<','<<std::hex<<v[0]<<std::dec<<','<<check<<','<<e.use_adx<<std::endl;
    }
}
