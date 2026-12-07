from pathlib import Path
from math import log
r=Path(__file__).resolve().parent
s=(r/'live.cpp').read_text()
s=s.replace('bool stock) {','const std::string& which) {').replace('if(stock)return','if(which=="stock")return')
s=s.replace('    for(auto d=f.plus(1);', '''    if(which=="cubic") {
        const auto k=before.divided_by(f), product=k.divided_by(f), sum=k.modulo(f);
        if(product==BigInteger(0) || sum.times(sum)<product.times(4))return true;
        const auto delta=sum.times(sum).minus(product.times(4)), root=integer_square_root(delta);
        return root.times(root)!=delta || root>=sum || sum.minus(root).modulo(BigInteger(2))!=BigInteger(0);
    }
    for(auto d=f.plus(1);''')
s=s.replace('(argc!=5)','(argc!=6)').replace('const bool stock=std::string(argv[1])=="stock", inside=std::string(argv[2])=="inside";','const std::string which=argv[1]; const bool inside=false; const unsigned scale=std::stoul(argv[5]);')
s=s.replace('(inside?5:3)', '(7-(4*scale+6000*s)%6)%6').replace('(inside?BigInteger::power_of_two(m-1):f).plus(shift)','f.times(scale).plus(shift)').replace('(inside?a*((p+1)/2)%p:a)','(a*(scale%p))').replace('classify(candidate,f,stock)','classify(candidate,f,which)')
(r/'extended.cpp').write_text(s)
s=(r/'corpus.py').read_text().replace("('inside','outside')","('nearbound',)").replace("(f//2 if which=='inside' else f)", "(f * int(log(3*f))**2)").replace("'streams.tsv'","'higher.tsv'")
exec(compile(s,'corpus-extra','exec'))
