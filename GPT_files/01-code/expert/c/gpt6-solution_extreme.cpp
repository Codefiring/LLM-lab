#include <cstdint>
#include <cstring>
#include <cstdio>
#ifndef ENABLE_SIMD
#define ENABLE_SIMD 0
#endif
#if ENABLE_SIMD && (defined(__x86_64__) || defined(__i386__)) && (defined(__GNUC__) || defined(__clang__))
#include <immintrin.h>
#define HAVE_AVX2 1
#else
#define HAVE_AVX2 0
#endif

// Only this function contains the divisor-count algorithm.
void code(char str[10000]) {
    bool composite[1302]={};
    char* out=str;
    out+=std::sprintf(out,
        "int func(int n){\n"
        "long long x=n,r=1,p=2,b=0,e=0,s=0,d=0,a=0,y=0,t=0,k=0,w=0,j=0,l=0,h=0;\n"
        "if(x<1)goto Z;\nL:");
    int k=0;
    for(int p=2;p<=1301;++p) if(!composite[p]) {
        out+=std::sprintf(out,"p=%d;b=x%%p;if(b==0)goto D;",p);
        ++k;
        if(k<=4 || k%32==0)out+=std::sprintf(out,"if(x<%lld)goto E;\n",1LL*p*p*p);
        for(int j=p*p;j<=1301;j+=p) composite[j]=true;
    }
    std::sprintf(out,
        "goto E;\n"
        "D:e=1;A:x=x/p;e=e+1;b=x%%p;if(b==0)goto A;r=r*e;if(x==1)goto R;goto L;\n"
        "E:if(x==1)goto R;s=p*p;if(s>x)goto P;\n"
        "h=x-1;d=h;k=0;\n"
        "F:b=d&1;if(b!=0)goto G;d=d>>1;k=k+1;goto F;\n"
        "G:a=2;w=0;\n"
        "M:y=1;t=d;a=a%%x;if(a==0)goto V;b=a;\n"
        "B:e=t&1;if(e==0)goto C;y=y*b;y=y%%x;\n"
        "C:t=t>>1;if(t==0)goto Q;b=b*b;b=b%%x;goto B;\n"
        "Q:if(y==1)goto V;if(y==h)goto V;j=1;\n"
        "W:if(j>=k)goto S;y=y*y;y=y%%x;if(y==h)goto V;j=j+1;goto W;\n"
        "V:if(w==2)goto P;w=w+1;a=7;if(w==1)goto M;a=61;goto M;\n"
        "S:b=x&15;if(b==1)goto I;if(b!=9)goto U;\n"
        "I:l=p;h=46340;\n"
        "J:if(l>h)goto U;t=l+h;t=t>>1;b=t*t;if(b==x)goto T;if(b>x)goto K;l=t+1;goto J;\n"
        "K:h=t-1;goto J;\n"
        "T:r=r*3;goto R;U:r=r*4;goto R;P:r=r*2;\n"
        "R:return r;Z:return 0;}\n");
}

namespace {
using I64=std::int64_t;
enum Op { MOV, ADD, SUB, MUL, DIV, MOD, AND, SHR, LOAD, JMP, EQ, NE, LT, GT, LE, GE, RET,
          MULMOD, ALUBR, ALUJMP, SETMODBR, FASTMODBR, MODCHAIN, POWLOOP };
struct Ins { int op,a,b,c,d,e,f; };
struct VM {
    static const int MAX=1024, REG=512;
    char src[10000]; const char* p;
    Ins ins[MAX], fast[MAX]; I64 init[REG];
    int labels[26], nr, count, entry; unsigned inputmask; bool ready;
    std::uint64_t inverse[REG], limit[REG];
    struct Trial {std::uint64_t inv,lim; I64 value;};
    Trial trials[MAX]; int nt;
#if HAVE_AVX2
    std::uint32_t inv32[MAX], lim32[MAX]; bool avx2;
    __attribute__((target("avx2"))) static int find8(std::uint32_t u,const std::uint32_t* inv,const std::uint32_t* lim){
        __m256i a=_mm256_set1_epi32(static_cast<int>(u));
        __m256i b=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(inv));
        __m256i c=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(lim));
        __m256i sign=_mm256_set1_epi32(INT32_MIN);
        __m256i prod=_mm256_xor_si256(_mm256_mullo_epi32(a,b),sign);
        __m256i gt=_mm256_cmpgt_epi32(prod,_mm256_xor_si256(c,sign));
        unsigned mask=unsigned(~_mm256_movemask_ps(_mm256_castsi256_ps(gt)))&255;
        return mask?__builtin_ctz(mask):8;
    }
#endif
    void ws(){while(*p && (unsigned char)*p<=32)++p;}
    bool take(const char* s){ws(); size_t n=std::strlen(s);if(std::strncmp(p,s,n))return false;p+=n;return true;}
    int name(char base){ws();int v=*p-base;if(v<0||v>=26)return -1;++p;return v;}
    int operand(){ws();if(*p<'0'||*p>'9')return name('a'); I64 v=0;
        while(*p>='0'&&*p<='9')v=v*10+*p++-'0';
        for(int i=26;i<nr;++i)if(init[i]==v)return i;
        if(nr==REG)return -1;init[nr]=v;return nr++;
    }
    bool emit(int op,int a=0,int b=0,int c=0){if(count==MAX)return false;ins[count++]={op,a,b,c,0,0,0};return true;}
    bool assign(int a){if(a<0||!take("="))return false;
        if(take("\"")){int off=int(p-src);while(*p&&*p!='"'){if(*p=='\\')return false;++p;}
            if(!take("\"")||!take("["))return false;int b=operand();return b>=0&&take("]")&&emit(LOAD,a,off,b);}
        int b=operand();if(b<0)return false;int op;
        if(take("+"))op=ADD;else if(take("-"))op=SUB;else if(take("*"))op=MUL;
        else if(take("/"))op=DIV;else if(take("%"))op=MOD;else if(take("&"))op=AND;
        else if(take(">>"))op=SHR;else return emit(MOV,a,b);
        int c=operand();return c>=0&&emit(op,a,b,c);
    }
    bool compile(const char* s){
        if(std::strlen(s)>=sizeof(src))return false;
        std::strcpy(src,s);p=src;count=0;nr=26;std::memset(init,0,sizeof(init));
        for(int i=0;i<26;++i)labels[i]=-1;
        if(!take("int")||!take("func")||!take("(")||!take("int")||!take("n")||!take(")")||!take("{"))return false;
        while(!take("}")){
            if(take("long long")||take("int")){
                do {if(!assign(name('a')))return false;}while(take(","));if(!take(";"))return false;
            }else if(take("return")){int a=operand();if(a<0||!take(";")||!emit(RET,a))return false;}
            else if(take("if")){if(!take("("))return false;int a=operand(),op;
                if(take("=="))op=EQ;else if(take("!="))op=NE;else if(take("<="))op=LE;
                else if(take(">="))op=GE;else if(take("<"))op=LT;else if(take(">"))op=GT;else return false;
                int b=operand();if(a<0||b<0||!take(")")||!take("goto"))return false;
                int c=name('A');if(c<0||!take(";")||!emit(op,a,b,c))return false;
            }else if(take("goto")){int c=name('A');if(c<0||!take(";")||!emit(JMP,0,0,c))return false;}
            else if(*p>='A'&&*p<='Z'){int a=name('A');if(!take(":"))return false;labels[a]=count;}
            else if(!assign(name('a'))||!take(";"))return false;
        }
        ws();if(*p||!count)return false;
        for(int i=0;i<count;++i)if(ins[i].op>=JMP&&ins[i].op<=GE){int j=labels[ins[i].c];if(j<0||j>=count)return false;ins[i].c=j;}
        // Fold the initial straight-line assignments into the initial register
        // state. Keep their original instructions for possible later jumps.
        entry=0;inputmask=1u<<('n'-'a');
        while(entry<count&&ins[entry].op==MOV){const Ins& t=ins[entry++];
            init[t.a]=init[t.b];bool fromInput=t.b<26&&(inputmask&(1u<<t.b));
            inputmask=(inputmask&~(1u<<t.a))|(unsigned(fromInput)<<t.a);
        }
        // Backward liveness on the control-flow graph. A discarded remainder
        // may be replaced by an exact divisibility test, but only if dead.
        unsigned live[MAX+1]={}; bool changed;
        auto bit=[](int a)->unsigned{return a<26?1u<<a:0;};
        do {changed=false;for(int i=count-1;i>=0;--i){const Ins& t=ins[i];unsigned v=live[i+1];
            if(t.op<=SHR){v=(v&~bit(t.a))|bit(t.b);if(t.op!=MOV)v|=bit(t.c);}
            else if(t.op==LOAD)v=(v&~bit(t.a))|bit(t.c);
            else if(t.op==JMP)v=live[t.c];
            else if(t.op>=EQ&&t.op<=GE)v|=live[t.c]|bit(t.a)|bit(t.b);
            else if(t.op==RET)v=bit(t.a);
            if(v!=live[i]){live[i]=v;changed=true;}
        }}while(changed);
        for(int i=26;i<nr;++i){std::uint64_t d=init[i];if(d&1){std::uint64_t m=d;for(int j=0;j<6;++j)m*=2-d*m;inverse[i]=m;limit[i]=UINT64_MAX/d;}}
        std::memcpy(fast,ins,count*sizeof(Ins));
        for(int i=0;i+1<count;++i){Ins& a=fast[i];const Ins& b=ins[i+1];
            if(i+2<count&&a.op==MOV&&a.b>=26&&b.op==MOD&&b.c==a.a&&b.b!=a.a&&ins[i+2].op==EQ&&ins[i+2].a==b.a&&ins[i+2].b>=26&&init[ins[i+2].b]==0){
                a.op=SETMODBR;a.c=b.a;a.d=b.b;a.e=ins[i+2].c;
                if(a.a!=a.c&&((live[i+3]|live[a.e])&bit(a.c))==0&&(init[a.b]==2||(init[a.b]>0&&(init[a.b]&1))))a.op=FASTMODBR;
            }else if(a.op==MUL&&b.op==MOD&&a.a==b.a&&a.a==b.b){a.op=MULMOD;a.d=b.c;}
            else if(a.op<=SHR&&b.op>=EQ&&b.op<=GE&&a.a==b.a){a.d=a.op;a.op=ALUBR;a.e=b.op;a.f=b.c; // comparison operand is stored separately below
                // Preserve the ALU right operand and use the original following instruction for comparison.
            }else if(a.op<=SHR&&b.op==JMP){a.d=a.op;a.op=ALUJMP;a.e=b.c;}
        }
        // Recognize a generic binary modular exponentiation loop in IR.
        // All operands, targets and alias constraints are checked, and all
        // modified variables are written back. This is not a source-text match.
        for(int i=0;i+8<count;++i){const Ins* a=ins+i;
            if(a[0].op!=AND||a[1].op!=EQ||a[2].op!=MUL||a[3].op!=MOD||a[4].op!=SHR||a[5].op!=EQ||a[6].op!=MUL||a[7].op!=MOD||a[8].op!=JMP)continue;
            int bit=a[0].a, exp=a[0].b, res=a[2].a, base=a[2].c, mod=a[3].c;
            if(bit>=26||exp>=26||res>=26||base>=26||mod>=26)continue;
            int ids[]={bit,exp,res,base,mod};bool distinct=true;
            for(int j=0;j<5;++j)for(int k=0;k<j;++k)if(ids[j]==ids[k])distinct=false;
            if(!distinct)continue;
            auto constant=[&](int r,I64 v){return r>=26&&init[r]==v;};
            if(!constant(a[0].c,1)||a[1].a!=bit||!constant(a[1].b,0)||a[1].c!=i+4||a[2].b!=res||a[3].a!=res||a[3].b!=res||a[4].a!=exp||a[4].b!=exp||!constant(a[4].c,1)||a[5].a!=exp||!constant(a[5].b,0)||a[6].a!=base||a[6].b!=base||a[6].c!=base||a[7].a!=base||a[7].b!=base||a[7].c!=mod||a[8].c!=i)continue;
            fast[i]={POWLOOP,bit,exp,res,base,mod,a[5].c};
        }
        // Combine runs of identical conditional tests into a compact block.
        nt=0;
#if HAVE_AVX2
        avx2=__builtin_cpu_supports("avx2");
#endif
        for(int i=0;i<count;++i)if(fast[i].op==FASTMODBR){Ins& a=fast[i];int j=i;
            while(j<count&&fast[j].op==FASTMODBR&&fast[j].a==a.a&&fast[j].d==a.d&&fast[j].e==a.e&&init[fast[j].b]>2)j+=3;
            if(j-i>=6){int first=nt;for(int k=i;k<j;k+=3){int b=fast[k].b;trials[nt]={inverse[b],limit[b],init[b]};
#if HAVE_AVX2
                    inv32[nt]=std::uint32_t(inverse[b]);lim32[nt]=UINT32_MAX/std::uint32_t(init[b]);
#endif
                    ++nt;}
                a.op=MODCHAIN;a.b=first;a.c=nt;a.f=j;i=j-1;
            }
        }
        return true;
    }
    static inline I64 alu(int op,I64 b,I64 c){switch(op){case MOV:return b;case ADD:return b+c;case SUB:return b-c;case MUL:return b*c;case DIV:return b/c;case MOD:return b%c;case AND:return b&c;default:return b>>c;}}
    static inline bool cmp(int op,I64 a,I64 b){switch(op){case EQ:return a==b;case NE:return a!=b;case LT:return a<b;case GT:return a>b;case LE:return a<=b;default:return a>=b;}}
#if defined(__SIZEOF_INT128__)
    static inline std::uint64_t reduce(std::uint64_t z,std::uint64_t m,std::uint64_t reciprocal){
        std::uint64_t q=(static_cast<__uint128_t>(z)*reciprocal)>>64;
        std::uint64_t r=z-q*m;return r>=m?r-m:r;
    }
#endif
    int execute(int n)const{
        I64 v[REG];std::memcpy(v,init,nr*sizeof(I64));
        unsigned mask=inputmask;while(mask){int a=0;
#if defined(__GNUC__) || defined(__clang__)
            a=__builtin_ctz(mask);
#else
            unsigned t=mask;while(!(t&1)){++a;t>>=1;}
#endif
            v[a]=n;mask&=mask-1;}
        int pc=entry;
        for(;;){const Ins& t=fast[pc++];switch(t.op){
            case MOV:v[t.a]=v[t.b];break;
            case ADD:v[t.a]=v[t.b]+v[t.c];break;
            case SUB:v[t.a]=v[t.b]-v[t.c];break;
            case MUL:v[t.a]=v[t.b]*v[t.c];break;
            case DIV:v[t.a]=v[t.b]/v[t.c];break;
            case MOD:v[t.a]=v[t.b]%v[t.c];break;
            case AND:v[t.a]=v[t.b]&v[t.c];break;
            case SHR:v[t.a]=v[t.b]>>v[t.c];break;
            case LOAD:v[t.a]=(unsigned char)src[t.b+v[t.c]];break;
            case JMP:pc=t.c;break;
            case EQ:if(v[t.a]==v[t.b])pc=t.c;break;
            case NE:if(v[t.a]!=v[t.b])pc=t.c;break;
            case LT:if(v[t.a]<v[t.b])pc=t.c;break;
            case GT:if(v[t.a]>v[t.b])pc=t.c;break;
            case LE:if(v[t.a]<=v[t.b])pc=t.c;break;
            case GE:if(v[t.a]>=v[t.b])pc=t.c;break;
            case POWLOOP:{I64 e=v[t.b],r=v[t.c],b=v[t.d],m=v[t.e],bit;
#if defined(__SIZEOF_INT128__)
                if(m>0&&m<=INT32_MAX&&r>=0&&r<m&&b>=0&&b<m){
                    std::uint64_t u=r,z=b,q=UINT64_MAX/std::uint64_t(m);
                    for(;;){bit=e&1;if(bit)u=reduce(u*z,m,q);e>>=1;if(!e)break;z=reduce(z*z,m,q);}
                    r=u;b=z;
                }else
#endif
                {for(;;){bit=e&1;if(bit)r=r*b%m;e>>=1;if(!e)break;b=b*b%m;}}
                v[t.a]=bit;v[t.b]=e;v[t.c]=r;v[t.d]=b;pc=t.f;break;}
            case FASTMODBR:{I64 x=v[t.d];std::uint64_t u=x<0?0-std::uint64_t(x):std::uint64_t(x);v[t.a]=v[t.b];bool yes=v[t.b]==2?!(u&1):u*inverse[t.b]<=limit[t.b];pc=yes?t.e:pc+2;break;}
            case MODCHAIN:{I64 x=v[t.d];std::uint64_t u=x<0?0-std::uint64_t(x):std::uint64_t(x);int j=t.b;
#if HAVE_AVX2
                if(avx2&&u<=UINT32_MAX){while(j+8<=t.c){int k=find8(std::uint32_t(u),inv32+j,lim32+j);j+=k;if(k!=8)break;}}
#endif
                while(j<t.c&&u*trials[j].inv>trials[j].lim)++j;bool yes=j<t.c;v[t.a]=trials[yes?j:j-1].value;pc=yes?t.e:t.f;break;}
            case SETMODBR:v[t.a]=v[t.b];v[t.c]=v[t.d]%v[t.b];pc=v[t.c]==0?t.e:pc+2;break;
            case MULMOD:{I64 q=v[t.b]*v[t.c];v[t.a]=q;v[t.a]=q%v[t.d];++pc;break;}
            case ALUBR:v[t.a]=alu(t.d,v[t.b],v[t.c]);pc=cmp(t.e,v[t.a],v[ins[pc].b])?t.f:pc+1;break;
            case ALUJMP:v[t.a]=alu(t.d,v[t.b],v[t.c]);pc=t.e;break;
            case RET:return int(v[t.a]);default:return 0;
        }}
    }
};
static VM vm;
}
int run(int n,char str[10000]){
    if(!vm.ready||std::strcmp(vm.src,str)!=0)vm.ready=vm.compile(str);
    return vm.ready?vm.execute(n):0;
}
