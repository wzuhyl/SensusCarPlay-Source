// src/thumb.h: thumb <in.jpg> <out.png>; compared by tests/thumb.py. Without a file: spoilt ones do no harm
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>
#include "../src/thumb.h"
int main(int c,char **v) {
    static unsigned char in[1<<20],out[thumb::Room]; bool known; FILE *f=fopen(v[1],"rb"); const unsigned n=(unsigned)fread(in,1,sizeof in,f); fclose(f);
    const unsigned got=thumb::make(in,n,out,known); printf("%u %d\n",got,(int)known); f=fopen(v[2],"wb"); fwrite(out,1,got,f); fclose(f);
    srand(1); for(int i=0;n && i<300;i++) { std::vector<unsigned char> b(in,in+(i%3 ? n : rand()%n)); for(int k=0;k<20 && !b.empty();k++) b[(size_t)rand()%(k%2 ? b.size() : b.size()<700 ? b.size() : 700)]=(unsigned char)rand(); thumb::make(b.data(),(unsigned)b.size(),out,known); }
}
