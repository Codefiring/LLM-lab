/* ========================= solution.cpp ========================= */

void code(char str[10000])
{
    const char *s =
        "int func(int n)\n"
        "{\n"
        "    static int p[5000];\n"
        "    static int m = 0;\n"
        "    int r = 1, i, d, e;\n"
        "    if (m == 0) {\n"
        "        p[0] = 2; m = 1; d = 3;\n"
        "        while (d < 46000) {\n"
        "            i = 0; e = 1;\n"
        "            while (e && p[i] * p[i] <= d) {\n"
        "                if (d % p[i] == 0) e = 0;\n"
        "                ++i;\n"
        "            }\n"
        "            if (e) { p[m] = d; ++m; }\n"
        "            d += 2;\n"
        "        }\n"
        "    }\n"
        "    i = 0; d = 2;\n"
        "    while (d * d <= n) {\n"
        "        if (n % d == 0) {\n"
        "            e = 1;\n"
        "            while (n % d == 0) { n /= d; ++e; }\n"
        "            r *= e;\n"
        "        }\n"
        "        ++i; d = p[i];\n"
        "    }\n"
        "    if (n > 1) r *= 2;\n"
        "    return r;\n"
        "}\n";
    int i = 0;
    while (*s != 0) str[i++] = *(s++);
    str[i] = 0;
}

namespace {

/* ---------------- 字节码 ---------------- */
enum {
    OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_MOD,
    OP_LT, OP_LE, OP_GT, OP_GE, OP_EQ, OP_NE,
    OP_MOV, OP_LOAD,                 /* 以上指令: a 为目标槽位, 且无副作用 */
    OP_STORE,
    OP_JLT, OP_JLE, OP_JGT, OP_JGE, OP_JEQ, OP_JNE,
    OP_JZ, OP_JNZ, OP_JMP, OP_RET
};

struct Ins { int op, a, b, c; };

const int MEMSZ   = 1 << 20;
const int MAXCODE = 20000;
const int MAXSYM  = 5000;
const int MAXCST  = 1024;

int mem[MEMSZ];          /* 变量/数组/常量从低地址分配, 临时量从高地址分配 */
Ins prog[MAXCODE];
int pc;
int lastLabel;           /* 最近一次绑定标号的位置, 用于窥孔优化的安全判断 */
int vtop, ttop = MEMSZ;
int paramSlot;
bool err;

/* ---------------- 词法 ---------------- */
enum {
    T_EOF = 0,
    T_NUM = 256, T_ID, T_INT, T_STATIC, T_IF, T_ELSE, T_WHILE, T_RETURN,
    T_EQ, T_NE, T_LE, T_GE, T_AND, T_OR, T_INC, T_DEC,
    T_ADDA, T_SUBA, T_MULA, T_DIVA, T_MODA
};

const char *src;
const char *tkStart;
int tk, tkVal, tkLen;
const char *tkName;

bool isAlpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isKw(const char *a, int n, const char *kw)
{
    int i = 0;
    while (i < n && kw[i] != 0 && kw[i] == a[i]) i++;
    return i == n && kw[i] == 0;
}

void next()
{
    for (;;) {
        char c = *src;
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') { src++; continue; }
        if (c == '/' && src[1] == '/') { while (*src != 0 && *src != '\n') src++; continue; }
        if (c == '/' && src[1] == '*') {
            src += 2;
            while (*src != 0 && !(*src == '*' && src[1] == '/')) src++;
            if (*src != 0) src += 2;
            continue;
        }
        break;
    }
    tkStart = src;
    char c = *src;
    if (c == 0) { tk = T_EOF; return; }
    if (isDigit(c)) {
        int v = 0;
        while (isDigit(*src)) { v = v * 10 + (*src - '0'); src++; }
        tkVal = v; tk = T_NUM; return;
    }
    if (isAlpha(c)) {
        const char *b = src;
        while (isAlpha(*src) || isDigit(*src)) src++;
        tkName = b; tkLen = (int)(src - b);
        if      (isKw(b, tkLen, "int"))    tk = T_INT;
        else if (isKw(b, tkLen, "static")) tk = T_STATIC;
        else if (isKw(b, tkLen, "if"))     tk = T_IF;
        else if (isKw(b, tkLen, "else"))   tk = T_ELSE;
        else if (isKw(b, tkLen, "while"))  tk = T_WHILE;
        else if (isKw(b, tkLen, "return")) tk = T_RETURN;
        else tk = T_ID;
        return;
    }
    src++;
    char d = *src;
    switch (c) {
    case '=': if (d == '=') { src++; tk = T_EQ; } else tk = '='; return;
    case '!': if (d == '=') { src++; tk = T_NE; } else tk = '!'; return;
    case '<': if (d == '=') { src++; tk = T_LE; } else tk = '<'; return;
    case '>': if (d == '=') { src++; tk = T_GE; } else tk = '>'; return;
    case '&': if (d == '&') { src++; tk = T_AND; } else tk = '&'; return;
    case '|': if (d == '|') { src++; tk = T_OR; } else tk = '|'; return;
    case '+': if (d == '+') { src++; tk = T_INC; } else if (d == '=') { src++; tk = T_ADDA; } else tk = '+'; return;
    case '-': if (d == '-') { src++; tk = T_DEC; } else if (d == '=') { src++; tk = T_SUBA; } else tk = '-'; return;
    case '*': if (d == '=') { src++; tk = T_MULA; } else tk = '*'; return;
    case '/': if (d == '=') { src++; tk = T_DIVA; } else tk = '/'; return;
    case '%': if (d == '=') { src++; tk = T_MODA; } else tk = '%'; return;
    default:  tk = (unsigned char)c; return;
    }
}

void expect(int t) { if (tk == t) next(); else err = true; }

/* ---------------- 符号 / 存储分配 ---------------- */
struct Sym { const char *name; int len, slot, isArr; };
Sym syms[MAXSYM];
int nsym;

int findSym(const char *s, int n)
{
    for (int i = nsym - 1; i >= 0; i--) {
        if (syms[i].len != n) continue;
        int k = 0;
        while (k < n && syms[i].name[k] == s[k]) k++;
        if (k == n) return i;
    }
    return -1;
}

void addSym(const char *s, int n, int slot, int isArr)
{
    if (nsym >= MAXSYM) { err = true; return; }
    syms[nsym].name = s; syms[nsym].len = n;
    syms[nsym].slot = slot; syms[nsym].isArr = isArr;
    nsym++;
}

int allocVar(int n)
{
    if (vtop + n >= ttop) { err = true; return 0; }
    int s = vtop; vtop += n; return s;
}
int newTemp()
{
    if (ttop - 1 <= vtop) { err = true; return ttop < MEMSZ ? ttop : MEMSZ - 1; }
    return --ttop;
}
bool isTemp(int s) { return s >= ttop; }

int cstVal[MAXCST], cstSlot[MAXCST], ncst;
int constSlot(int v)
{
    for (int i = 0; i < ncst; i++) if (cstVal[i] == v) return cstSlot[i];
    int s = allocVar(1);
    mem[s] = v;
    if (ncst < MAXCST) { cstVal[ncst] = v; cstSlot[ncst] = s; ncst++; }
    return s;
}

/* ---------------- 代码生成 ---------------- */
int emit(int op, int a, int b, int c)
{
    if (pc >= MAXCODE - 1) { err = true; return 0; }
    prog[pc].op = op; prog[pc].a = a; prog[pc].b = b; prog[pc].c = c;
    return pc++;
}
void label() { lastLabel = pc; }

/* 上一条指令是否"刚刚把结果算进临时量 s", 且中间没有标号 */
bool lastWrites(int s)
{
    return pc > 0 && lastLabel < pc && isTemp(s) &&
           prog[pc - 1].op <= OP_LOAD && prog[pc - 1].a == s;
}

/* 条件为假时跳转; 返回待回填指令下标(目标填在 .a) */
int emitJF(int s)
{
    if (lastWrites(s) && prog[pc - 1].op >= OP_LT && prog[pc - 1].op <= OP_NE) {
        static const int inv[6] = { OP_JGE, OP_JGT, OP_JLE, OP_JLT, OP_JNE, OP_JEQ };
        prog[pc - 1].op = inv[prog[pc - 1].op - OP_LT];
        prog[pc - 1].a = 0;
        return pc - 1;
    }
    return emit(OP_JZ, 0, s, 0);
}
/* 条件为真时跳转 */
int emitJT(int s)
{
    if (lastWrites(s) && prog[pc - 1].op >= OP_LT && prog[pc - 1].op <= OP_NE) {
        prog[pc - 1].op = OP_JLT + (prog[pc - 1].op - OP_LT);
        prog[pc - 1].a = 0;
        return pc - 1;
    }
    return emit(OP_JNZ, 0, s, 0);
}
/* dst = s */
void moveTo(int dst, int s)
{
    if (lastWrites(s)) prog[pc - 1].a = dst;
    else emit(OP_MOV, dst, s, 0);
}

/* kind: 0 右值(slot)  1 变量(slot)  2 数组元素(slot=基址, idx=下标槽位) */
struct Operand { int kind, slot, idx; };

Operand mk(int s) { Operand o; o.kind = 0; o.slot = s; o.idx = 0; return o; }

int rv(const Operand &o)
{
    if (o.kind == 2) {
        int t = newTemp();
        emit(OP_LOAD, t, o.slot, o.idx);
        return t;
    }
    return o.slot;
}

Operand assign();
void statement();

Operand primary()
{
    if (tk == T_NUM) { int s = constSlot(tkVal); next(); return mk(s); }
    if (tk == '(') { next(); Operand o = assign(); expect(')'); return o; }
    if (tk == T_ID) {
        int k = findSym(tkName, tkLen);
        next();
        if (k < 0) { err = true; return mk(constSlot(0)); }
        Operand o;
        o.slot = syms[k].slot; o.idx = 0;
        if (syms[k].isArr) {
            expect('[');
            Operand ix = assign();
            o.idx = rv(ix);
            expect(']');
            o.kind = 2;
        } else {
            o.kind = 1;
        }
        return o;
    }
    err = true;
    return mk(constSlot(0));
}

/* ++ / --   (op 为 OP_ADD 或 OP_SUB) */
Operand incdec(const Operand &o, int op, bool post)
{
    int one = constSlot(1);
    if (o.kind == 1) {
        emit(op, o.slot, o.slot, one);
        if (!post) return mk(o.slot);
        int t = newTemp();
        emit(op == OP_ADD ? OP_SUB : OP_ADD, t, o.slot, one);   /* 旧值 */
        return mk(t);
    }
    if (o.kind == 2) {
        int t = newTemp();
        emit(OP_LOAD, t, o.slot, o.idx);
        int t2 = newTemp();
        emit(op, t2, t, one);
        emit(OP_STORE, o.slot, o.idx, t2);
        return mk(post ? t : t2);
    }
    err = true;
    return mk(o.slot);
}

Operand postfix()
{
    Operand o = primary();
    while (tk == T_INC || tk == T_DEC) {
        int op = (tk == T_INC) ? OP_ADD : OP_SUB;
        next();
        o = incdec(o, op, true);
    }
    return o;
}

Operand unary()
{
    if (tk == '-') {
        next();
        if (tk == T_NUM) { int s = constSlot(-tkVal); next(); return mk(s); }
        Operand o = unary();
        int s = rv(o), z = constSlot(0), t = newTemp();
        emit(OP_SUB, t, z, s);
        return mk(t);
    }
    if (tk == '+') { next(); Operand o = unary(); return mk(rv(o)); }
    if (tk == '!') {
        next();
        Operand o = unary();
        int s = rv(o), z = constSlot(0), t = newTemp();
        emit(OP_EQ, t, s, z);
        return mk(t);
    }
    if (tk == T_INC || tk == T_DEC) {
        int op = (tk == T_INC) ? OP_ADD : OP_SUB;
        next();
        Operand o = unary();
        return incdec(o, op, false);
    }
    return postfix();
}

int binInfo(int t, int *op)
{
    switch (t) {
    case '*':  *op = OP_MUL; return 5;
    case '/':  *op = OP_DIV; return 5;
    case '%':  *op = OP_MOD; return 5;
    case '+':  *op = OP_ADD; return 4;
    case '-':  *op = OP_SUB; return 4;
    case '<':  *op = OP_LT;  return 3;
    case '>':  *op = OP_GT;  return 3;
    case T_LE: *op = OP_LE;  return 3;
    case T_GE: *op = OP_GE;  return 3;
    case T_EQ: *op = OP_EQ;  return 2;
    case T_NE: *op = OP_NE;  return 2;
    }
    return 0;
}

Operand binary(int minPrec)
{
    Operand l = unary();
    for (;;) {
        int op = 0;
        int p = binInfo(tk, &op);
        if (p == 0 || p < minPrec) break;
        next();
        int ls = rv(l);
        Operand r = binary(p + 1);
        int rs = rv(r);
        int t = newTemp();
        emit(op, t, ls, rs);
        l = mk(t);
    }
    return l;
}

Operand logAnd()
{
    Operand l = binary(2);
    while (tk == T_AND) {
        next();
        int ls = rv(l);
        int z = constSlot(0);
        int t = newTemp();
        int j1 = emitJF(ls);
        Operand r = binary(2);
        int rs = rv(r);
        emit(OP_NE, t, rs, z);
        int j2 = emit(OP_JMP, 0, 0, 0);
        prog[j1].a = pc; label();
        emit(OP_MOV, t, z, 0);
        prog[j2].a = pc; label();
        l = mk(t);
    }
    return l;
}

Operand logOr()
{
    Operand l = logAnd();
    while (tk == T_OR) {
        next();
        int ls = rv(l);
        int z = constSlot(0), one = constSlot(1);
        int t = newTemp();
        int j1 = emitJT(ls);
        Operand r = logAnd();
        int rs = rv(r);
        emit(OP_NE, t, rs, z);
        int j2 = emit(OP_JMP, 0, 0, 0);
        prog[j1].a = pc; label();
        emit(OP_MOV, t, one, 0);
        prog[j2].a = pc; label();
        l = mk(t);
    }
    return l;
}

Operand assign()
{
    Operand l = logOr();
    int op;
    switch (tk) {
    case '=':    op = OP_MOV; break;
    case T_ADDA: op = OP_ADD; break;
    case T_SUBA: op = OP_SUB; break;
    case T_MULA: op = OP_MUL; break;
    case T_DIVA: op = OP_DIV; break;
    case T_MODA: op = OP_MOD; break;
    default: return l;
    }
    next();
    if (l.kind == 0) { err = true; return l; }
    Operand r = assign();
    int rs = rv(r);
    if (l.kind == 1) {
        if (op == OP_MOV) moveTo(l.slot, rs);
        else emit(op, l.slot, l.slot, rs);
        return mk(l.slot);
    }
    if (op == OP_MOV) {
        emit(OP_STORE, l.slot, l.idx, rs);
        return mk(rs);
    }
    int t = newTemp();
    emit(OP_LOAD, t, l.slot, l.idx);
    emit(op, t, t, rs);
    emit(OP_STORE, l.slot, l.idx, t);
    return mk(t);
}

void declaration()
{
    bool st = false;
    if (tk == T_STATIC) { st = true; next(); }
    expect(T_INT);
    for (;;) {
        if (err || tk != T_ID) { err = true; return; }
        const char *nm = tkName; int ln = tkLen;
        next();
        int size = 1, isArr = 0;
        if (tk == '[') {
            next();
            if (tk != T_NUM || tkVal <= 0) { err = true; return; }
            size = tkVal; isArr = 1;
            next();
            expect(']');
        }
        int slot = allocVar(size);
        if (err) return;
        if (st) for (int i = 0; i < size; i++) mem[slot + i] = 0;
        addSym(nm, ln, slot, isArr);
        if (tk == '=') {
            next();
            if (isArr) { err = true; return; }
            if (st) {                       /* static: 编译期常量初始化, 只做一次 */
                int sign = 1;
                if (tk == '-') { sign = -1; next(); }
                if (tk != T_NUM) { err = true; return; }
                mem[slot] = sign * tkVal;
                next();
            } else {
                Operand v = assign();
                moveTo(slot, rv(v));
            }
        }
        if (tk == ',') { next(); continue; }
        break;
    }
    expect(';');
}

void block()
{
    expect('{');
    int save = nsym;
    while (tk != '}' && tk != T_EOF && !err) statement();
    expect('}');
    nsym = save;
}

void statement()
{
    if (err) return;
    switch (tk) {
    case '{': block(); return;
    case ';': next(); return;
    case T_STATIC:
    case T_INT: declaration(); return;
    case T_IF: {
        next();
        expect('(');
        Operand c = assign();
        int cs = rv(c);
        expect(')');
        int j1 = emitJF(cs);
        statement();
        if (tk == T_ELSE) {
            next();
            int j2 = emit(OP_JMP, 0, 0, 0);
            prog[j1].a = pc; label();
            statement();
            prog[j2].a = pc; label();
        } else {
            prog[j1].a = pc; label();
        }
        return;
    }
    case T_WHILE: {
        /* 生成:  JMP cond; body: ...; cond: 条件; 为真跳 body
           条件先跳过, 等循环体生成完再回头解析, 这样每轮只有一次跳转 */
        next();
        if (tk != '(') { err = true; return; }
        const char *condPos = tkStart;
        int depth = 0;
        do {
            if (tk == T_EOF) { err = true; return; }
            if (tk == '(') depth++;
            else if (tk == ')') depth--;
            next();
        } while (depth > 0);
        int j = emit(OP_JMP, 0, 0, 0);
        int body = pc; label();
        statement();
        const char *after = tkStart;
        prog[j].a = pc; label();
        src = condPos; next();
        expect('(');
        Operand c = assign();
        int cs = rv(c);
        expect(')');
        int jt = emitJT(cs);
        prog[jt].a = body;
        src = after; next();
        return;
    }
    case T_RETURN: {
        next();
        Operand v = assign();
        int s = rv(v);
        expect(';');
        emit(OP_RET, 0, s, 0);
        return;
    }
    default: {
        Operand v = assign();
        if (v.kind == 0 && lastWrites(v.slot)) pc--;   /* 结果没人用, 删掉这条纯计算 */
        expect(';');
        return;
    }
    }
}

bool compile(const char *text)
{
    for (int i = 0; i < vtop; i++) mem[i] = 0;      /* 重新编译时清掉旧的 static 数据 */
    pc = 0; lastLabel = 0; nsym = 0; ncst = 0;
    vtop = 0; ttop = MEMSZ; paramSlot = -1; err = false;

    src = text;
    next();
    expect(T_INT);
    expect(T_ID);                                   /* 函数名 */
    expect('(');
    if (tk == T_INT) {
        next();
        if (tk == T_ID) {
            paramSlot = allocVar(1);
            addSym(tkName, tkLen, paramSlot, 0);
            next();
        }
    }
    expect(')');
    if (tk != '{') err = true;
    if (!err) block();
    emit(OP_RET, 0, constSlot(0), 0);
    return !err;
}

int execute(int n)
{
    int *m = mem;
    if (paramSlot >= 0) m[paramSlot] = n;
    const Ins *ip = prog;
    for (;;) {
        switch (ip->op) {
        case OP_ADD:  m[ip->a] = m[ip->b] + m[ip->c];  ip++; break;
        case OP_SUB:  m[ip->a] = m[ip->b] - m[ip->c];  ip++; break;
        case OP_MUL:  m[ip->a] = m[ip->b] * m[ip->c];  ip++; break;
        case OP_DIV:  m[ip->a] = m[ip->b] / m[ip->c];  ip++; break;
        case OP_MOD:  m[ip->a] = m[ip->b] % m[ip->c];  ip++; break;
        case OP_LT:   m[ip->a] = m[ip->b] <  m[ip->c]; ip++; break;
        case OP_LE:   m[ip->a] = m[ip->b] <= m[ip->c]; ip++; break;
        case OP_GT:   m[ip->a] = m[ip->b] >  m[ip->c]; ip++; break;
        case OP_GE:   m[ip->a] = m[ip->b] >= m[ip->c]; ip++; break;
        case OP_EQ:   m[ip->a] = m[ip->b] == m[ip->c]; ip++; break;
        case OP_NE:   m[ip->a] = m[ip->b] != m[ip->c]; ip++; break;
        case OP_MOV:  m[ip->a] = m[ip->b];             ip++; break;
        case OP_LOAD: m[ip->a] = m[ip->b + m[ip->c]];  ip++; break;
        case OP_STORE: m[ip->a + m[ip->b]] = m[ip->c]; ip++; break;
        case OP_JLT:  ip = (m[ip->b] <  m[ip->c]) ? prog + ip->a : ip + 1; break;
        case OP_JLE:  ip = (m[ip->b] <= m[ip->c]) ? prog + ip->a : ip + 1; break;
        case OP_JGT:  ip = (m[ip->b] >  m[ip->c]) ? prog + ip->a : ip + 1; break;
        case OP_JGE:  ip = (m[ip->b] >= m[ip->c]) ? prog + ip->a : ip + 1; break;
        case OP_JEQ:  ip = (m[ip->b] == m[ip->c]) ? prog + ip->a : ip + 1; break;
        case OP_JNE:  ip = (m[ip->b] != m[ip->c]) ? prog + ip->a : ip + 1; break;
        case OP_JZ:   ip = (m[ip->b] == 0) ? prog + ip->a : ip + 1; break;
        case OP_JNZ:  ip = (m[ip->b] != 0) ? prog + ip->a : ip + 1; break;
        case OP_JMP:  ip = prog + ip->a; break;
        case OP_RET:  return m[ip->b];
        default:      return 0;
        }
    }
}

} /* namespace */

int run(int n, char str[10000])
{
    static char cached[10001];
    static bool have = false, ok = false;

    bool same = have;
    if (same) {
        int i = 0;
        while (str[i] != 0 && str[i] == cached[i]) i++;
        same = (str[i] == cached[i]);
    }
    if (!same) {
        int i = 0;
        while (i < 10000 && str[i] != 0) { cached[i] = str[i]; i++; }
        cached[i] = 0;
        have = true;
        ok = compile(cached);
    }
    if (!ok) return -1;
    return execute(n);
}