#include <cstring>

void code(char str[10000]) {
    const int LIM = 46340;
    bool composite[LIM + 1] = {};
    std::strcpy(str,
        "int func(int n){"
        "int r=1;int p=2;int i=0;int e=1;"
        "int b=0;int s=0;int g=0;int j=0;"
        "if(n<1)goto Z;"
        "L:if(p>46340)goto E;"
        "s=p*p;if(s>n)goto E;"
        "b=n%p;if(b!=0)goto N;"
        "e=1;"
        "D:n=n/p;e=e+1;b=n%p;if(b==0)goto D;"
        "r=r*e;"
        "N:if(i>=4000)goto H;g=\n\"");
    char *out = str + std::strlen(str);
    int last = 2, k = 0;
    auto append = [&](int gap) {
        if (k == 4000) {
            std::strcpy(out, "\"[i];goto A;\nH:j=i-4000;g=\n\"");
            out += std::strlen(out);
        }
        *out++ = char(35 + gap);
        ++k;
    };
    for (int p = 2; p <= LIM; ++p) {
        if (composite[p]) continue;
        if (p != 2) { append(p - last); last = p; }
        if (p*p <= LIM)
            for (int j = p*p; j <= LIM; j += p) composite[j] = true;
    }
    append(46341 - last);
    std::strcpy(out,
        "\"[j];\nA:p=p+g;p=p-35;i=i+1;goto L;"
        "E:if(n==1)goto R;r=r*2;"
        "R:return r;Z:return 0;}");
}

namespace {
enum Op { MOV, ADD, SUB, MUL, DIV, MOD, LOAD, JMP,
          JE, JNE, JL, JG, JLE, JGE, RET, MUL_JG, MOD_JE, MOD_JNE, LOAD_JMP, ADD_SUB, ADD_JMP };
struct Ins { int op, a, b, c, d, e; };
struct Compiler {
    Ins ins[128];
    int init[64], label[26], count, nr;
    char source[10000];
    const char *p;
    bool ready;

    void ws() { while (*p && *p <= ' ') ++p; }
    bool take(const char *s) {
        ws();
        int len = (int)std::strlen(s);
        if (std::strncmp(p,s,len)) return false;
        p += len; return true;
    }
    int name(char base) {
        ws(); int k = *p - base;
        if (k < 0 || k >= 26) return -1;
        ++p; return k;
    }
    int operand() {
        ws();
        if (*p < '0' || *p > '9') return name('a');
        int v=0;
        while (*p >= '0' && *p <= '9') v=v*10+*p++-'0';
        for (int i=26; i<nr; ++i) if (init[i]==v) return i;
        if (nr==64) return -1;
        init[nr]=v; return nr++;
    }
    bool emit(int op,int a=0,int b=0,int c=0) {
        if(count==128) return false;
        Ins t = {op,a,b,c,0,0}; ins[count++]=t; return true;
    }
    bool assign(int a) {
        if(a<0 || !take("=")) return false;
        if(take("\"")) {
            int offset=(int)(p-source);
            while(*p && *p!='"') ++p;
            if(!take("\"") || !take("[")) return false;
            int k=operand();
            return k>=0 && take("]") && take(";") && emit(LOAD,a,offset,k);
        }
        int b=operand(); if(b<0) return false;
        if(take(";")) return emit(MOV,a,b);
        int op;
        if(take("+")) op=ADD; else if(take("-")) op=SUB;
        else if(take("*")) op=MUL; else if(take("/")) op=DIV;
        else if(take("%")) op=MOD; else return false;
        int c=operand();
        return c>=0 && take(";") && emit(op,a,b,c);
    }
    bool compile(const char *s) {
        std::strcpy(source,s); p=source; count=0; nr=26;
        std::memset(init,0,sizeof(init));
        for(int i=0;i<26;++i) label[i]=-1;
        if(!take("int") || !take("func") || !take("(") || !take("int") || !take("n") || !take(")") || !take("{")) return false;
        while(!take("}")) {
            ws();
            if(take("int")) { if(!assign(name('a'))) return false; }
            else if(take("return")) {
                int a=operand(); if(a<0 || !take(";") || !emit(RET,a)) return false;
            } else if(take("if")) {
                if(!take("(")) return false;
                int a=operand(),op;
                if(take("==")) op=JE; else if(take("!=")) op=JNE;
                else if(take("<=")) op=JLE; else if(take(">=")) op=JGE;
                else if(take("<")) op=JL; else if(take(">")) op=JG; else return false;
                int b=operand();
                if(a<0 || b<0 || !take(")") || !take("goto")) return false;
                int c=name('A'); if(c<0 || !take(";") || !emit(op,a,b,c)) return false;
            } else if(take("goto")) {
                int c=name('A'); if(c<0 || !take(";") || !emit(JMP,0,0,c)) return false;
            } else if(*p>='A' && *p<='Z') {
                int k=name('A'); if(!take(":")) return false; label[k]=count;
            } else if(!assign(name('a'))) return false;
        }
        for(int i=0;i<count;++i) if(ins[i].op>=JMP && ins[i].op<=JGE) {
            int target=label[ins[i].c]; if(target<0 || target>=count) return false;
            ins[i].c=target;
        }
        // Generic two-instruction fusion. Keep the original second
        // instruction so that jumps directly to it still work.
        for(int i=0;i+1<count;++i) {
            Ins &x=ins[i]; const Ins &y=ins[i+1];
            if(y.a==x.a && x.op==MUL && y.op==JG) {
                x.op=MUL_JG; x.d=y.b; x.e=y.c;
            } else if(y.a==x.a && x.op==MOD && (y.op==JE || y.op==JNE)) {
                x.op=(y.op==JE?MOD_JE:MOD_JNE); x.d=y.b; x.e=y.c;
            } else if(x.op==LOAD && y.op==JMP) {
                x.op=LOAD_JMP; x.d=y.c;
            } else if(x.op==ADD && y.op==SUB && y.a==x.a && y.b==x.a) {
                x.op=ADD_SUB; x.d=y.c;
            } else if(x.op==ADD && y.op==JMP) {
                x.op=ADD_JMP; x.d=y.c;
            }
        }
        return count>0;
    }
    int execute(int n) const {
        int v[64]; std::memcpy(v,init,nr*sizeof(int)); v['n'-'a']=n;
        int pc=0;
        for(;;) {
            const Ins &t=ins[pc++];
            switch(t.op) {
                case MOV:v[t.a]=v[t.b];break;
                case ADD:v[t.a]=v[t.b]+v[t.c];break;
                case SUB:v[t.a]=v[t.b]-v[t.c];break;
                case MUL:v[t.a]=v[t.b]*v[t.c];break;
                case DIV:v[t.a]=v[t.b]/v[t.c];break;
                case MOD:v[t.a]=v[t.b]%v[t.c];break;
                case LOAD:v[t.a]=(unsigned char)source[t.b+v[t.c]];break;
                case JMP:pc=t.c;break;
                case JE:if(v[t.a]==v[t.b])pc=t.c;break;
                case JNE:if(v[t.a]!=v[t.b])pc=t.c;break;
                case JL:if(v[t.a]<v[t.b])pc=t.c;break;
                case JG:if(v[t.a]>v[t.b])pc=t.c;break;
                case JLE:if(v[t.a]<=v[t.b])pc=t.c;break;
                case JGE:if(v[t.a]>=v[t.b])pc=t.c;break;
                case MUL_JG:v[t.a]=v[t.b]*v[t.c];pc=v[t.a]>v[t.d]?t.e:pc+1;break;
                case MOD_JE:v[t.a]=v[t.b]%v[t.c];pc=v[t.a]==v[t.d]?t.e:pc+1;break;
                case MOD_JNE:v[t.a]=v[t.b]%v[t.c];pc=v[t.a]!=v[t.d]?t.e:pc+1;break;
                case LOAD_JMP:v[t.a]=(unsigned char)source[t.b+v[t.c]];pc=t.d;break;
                case ADD_SUB:v[t.a]=v[t.b]+v[t.c];v[t.a]-=v[t.d];++pc;break;
                case ADD_JMP:v[t.a]=v[t.b]+v[t.c];pc=t.d;break;
                case RET:return v[t.a];
                default:return 0;
            }
        }
    }
};
static Compiler vm;
}
int run(int n,char str[10000]) {
    if(!vm.ready || std::strcmp(vm.source,str)!=0) vm.ready=vm.compile(str);
    return vm.ready ? vm.execute(n) : 0;
}
