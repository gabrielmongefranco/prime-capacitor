#include "ecpp.hpp"
#include "big-primality.hpp"
#include <prime-capacitor/prime-capacitor.hpp>
#include <sys/resource.h>
#include <chrono>
#include <ctime>
#include <iostream>
using namespace prime_capacitor;
int main(int argc,char**argv) {
    if(argc != 3) return 2;
    auto n=BigInteger::power_of_two(std::stoull(argv[1])).minus(std::stoull(argv[2]));
    const auto start=std::chrono::steady_clock::now();
    detail::EcppStatistics s;
    detail::EcppTestHooks hooks;
    hooks.statistics=&s;
    ProofResult answer=ProofResult::unknown;
    std::size_t bytes=0;
    if(!detail::passes_strong_test_to_base_2(n.words()))answer=ProofResult::composite;
    else {
        auto result=detail::prove_ecpp_unchecked(n.words(),{},1,&hooks);
        if(result.result==ProofResult::prime){
            auto out=detail::checked_ecpp_certificate(n,result.steps);
            answer=out.result;
            bytes=out.certificate.size();
        } else if(result.result==ProofResult::composite)answer=detail::confirmed_ecpp_composite(n,result).result;
    }
    auto wall=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    struct rusage me,children;
    getrusage(RUSAGE_SELF,&me);getrusage(RUSAGE_CHILDREN,&children);
    auto sec=[](timeval t){return t.tv_sec+1.e-6*t.tv_usec;};
    std::cout<<argv[1]<<" "<<argv[2]<<" "<<(answer==ProofResult::prime?"prime":answer==ProofResult::composite?"composite":"unknown")
             <<" "<<wall<<" "<<sec(me.ru_utime)+sec(me.ru_stime)<<" "<<sec(children.ru_utime)+sec(children.ru_stime)
             <<" "<<me.ru_maxrss<<" "<<children.ru_maxrss<<" "<<s.steps<<" "<<s.backtracks<<" "<<s.discriminants_tried<<" "<<s.square_roots
             <<" "<<s.strong_tests<<" "<<s.work<<" "<<bytes<<"\n";
}
