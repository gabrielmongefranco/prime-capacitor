#include <prime-capacitor/prime-capacitor.hpp>
#include "big-primality.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <ctime>
#include <iostream>
#include <vector>
#include <string>
#include <sys/resource.h>
#include <omp.h>
using U=std::uint64_t;
using namespace prime_capacitor;
constexpr int inputs=5;
U sm(U& s){U z=(s+=0x9e3779b97f4a7c15ULL);z=(z^(z>>30))*0xbf58476d1ce4e5b9ULL;z=(z^(z>>27))*0x94d049bb133111ebULL;return z^(z>>31);}
struct Query { BigInteger start;std::vector<BigInteger> survivors; std::size_t index; };
std::vector<Query> make_queries(int bits){
  std::vector<Query> rows;
  for(int id=0;id<inputs;++id){
    U seed=17+256*bits+id;std::vector<U>w(bits/64);
    for(auto&v:w)v=sm(seed);w.back()|=U(1)<<63;w[0]&=~U(1);
    Query row{BigInteger::from_words(w),{},0}; std::vector<bool> composite(5000);
    for(unsigned p=3;p<4096;p+=2) if(is_prime(p)){
      U rem=0;for(auto i=w.rbegin();i!=w.rend();++i)rem=((__uint128_t(rem)<<64)+*i)%p;
      rem=(rem+1)%p;
      for(size_t j=(p-rem)*(p+1)/2%p;j<composite.size();j+=p)composite[j]=true;
    }
    for(size_t i=0;i<composite.size();++i)if(!composite[i])row.survivors.push_back(row.start.plus(2*i+1));
    auto first=next_prime(row.start,Mode::standard,1);
    auto match=std::find(row.survivors.begin(),row.survivors.end(),first);
    if(match==row.survivors.end())throw std::logic_error("short window");
    row.index=match-row.survivors.begin();
    rows.push_back(std::move(row));
  }
  return rows;
}
size_t first_passing(const std::vector<BigInteger>& v,size_t from,int threads,U& tested) {
  if(threads==1){
     for(size_t j=from;j<v.size();++j){++tested;if(detail::passes_strong_test_to_base_2(v[j].words()))return j;}
     return v.size();
  }
  std::atomic<size_t> idx{from}, best{v.size()};U cnt=0;
  #pragma omp parallel num_threads(threads) reduction(+:cnt)
  {
     while(true){auto j=idx.fetch_add(1,std::memory_order_relaxed);
       auto b=best.load(std::memory_order_relaxed);
       if(j>=b)break;
       ++cnt;
       if(detail::passes_strong_test_to_base_2(v[j].words())){
         while(j<b&&!best.compare_exchange_weak(b,j,std::memory_order_relaxed)){}
       }
     }
  }
  tested+=cnt;return best.load();
}
int main(int argc,char**argv){
  if(argc!=5)return 1;
  int bits=std::stoi(argv[1]),th=std::stoi(argv[2]),reps=std::stoi(argv[3]);std::string mode=argv[4];
  auto rows=make_queries(bits);
  U discarded=0;
  for(auto const&r:rows){auto ip=first_passing(r.survivors,0,th,discarded);if(ip!=r.index)throw std::runtime_error("corpus unexpected first pass");}
  auto t0=std::chrono::steady_clock::now();auto c0=std::clock();U tested=0,matches=0;
  for(int rep=0;rep<reps;++rep)for(auto const&r:rows){
    if(mode=="baseline"){if(next_prime(r.start,Mode::standard,1)!=r.survivors[r.index]) return 4;}
    else {
       size_t offset=0;
       while(true){
          auto j=first_passing(r.survivors,offset,th,tested);
          if(j==r.survivors.size())return 2;
          if(mode=="filter" || is_prime(r.survivors[j],Mode::standard,1)){
             if(j!=r.index)return 3;break;
          }
          offset=j+1;
       }
    }
    ++matches;
  }
  double wall=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count();double cpu=double(std::clock()-c0)/CLOCKS_PER_SEC;
  std::cout<<mode<<" "<<bits<<" "<<th<<" "<<matches<<" "<<tested<<" "<<wall<<" "<<cpu<<" ";for(auto const&r:rows)std::cout<<r.index+1<<",";std::cout<<"\n";
}
