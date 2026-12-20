#include <prime-capacitor/prime-capacitor.hpp>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
int main(int argc, char** argv){
    for(int i=1;i<argc;i++){
        std::string path=argv[i],root=path.substr(0,path.size()-3)+"n";
        std::ifstream certificate(path), number(root);
        std::string text((std::istreambuf_iterator<char>(certificate)),{}),decimal;
        if(!(number>>decimal))return 1;
        auto n=prime_capacitor::BigInteger::from_decimal(decimal,16384);
        const auto start=std::clock();
        if(!prime_capacitor::check_primality_certificate(text,n).valid)return 2;
        std::cout<<path<<" "<<n.bit_length()<<" "<<text.size()<<" "<<1000.*(std::clock()-start)/CLOCKS_PER_SEC<<"\n";
    }
}
