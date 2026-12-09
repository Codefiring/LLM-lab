// ============================================================
// code(): 把一段合法 C99 代码写入 str
//         （因子个数 = 质因数分解计数法 + 6k±1 轮式试除）
// run():  小型 C 子集解释器：
//         词法分析 -> 递归下降语法分析 -> 三地址寄存器字节码
//         （源码指纹缓存，只编译一次）-> 寄存器虚拟机执行
// ============================================================
#include <string.h>

void code(char str[10000])
{
    const char* s =
        "int func(int n)\n"
        "{\n"
        "    int r = 1;\n"
        "    int e = 0;\n"
        "    while (n % 2 == 0) { n = n / 2; e = e + 1; }\n"
        "    r = e + 1;\n"
        "    e = 0;\n"
        "    while (n % 3 == 0) { n = n / 3; e = e + 1; }\n"
        "    r = r * (e + 1);\n"
        "    int d = 5;\n"
        "    int step = 2;\n"
        "    while (d * d <= n) {\n"
        "        if (n % d == 0) {\n"
        "            e = 0;\n"
        "            while (n % d == 0) { n = n / d; e = e + 1; }\n"
        "            r = r * (e + 1);\n"
        "        }\n"
        "        d = d + step;\n"
        "        step = 6 - step;\n"
        "    }\n"
        "    if (n > 1) r = r * 2;\n"
        "    return r;\n"
        "}\n";
    while (*s) *str++ = *s++;
    *str = 0;
}

// ---------------- 三地址字节码 ----------------
// 寄存器 0..31 为变量（slot 0 = 参数 n），32.. 为表达式临时寄存器
enum {
    OP_CONST, OP_MOV,
    OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_MOD,
    OP_LT, OP_LE, OP_GT, OP_GE, OP_EQ, OP_NE,
    OP_ADDI, OP_SUBI, OP_RSUBI, OP_JMP, OP_JZ, OP_JNZ, OP_RET,
    OP_SQJZ, OP_MODJNZ, OP_MODJZ, OP_NOP, OP_RSUBI_JMP
};

struct Ins { int op, a, b, c, d; };

static Ins  g_prog[512];
static int  g_nins;
static int  g_nvars;
static int  g_temp;           // 临时寄存器分配指针
static char g_names[32][32];
static unsigned long g_hash;

static int alloc_t(void) { return g_temp++; }
static void free_t(int r) { if (r >= 32 && r == g_temp - 1) g_temp--; }

static int emit(int op, int a, int b, int c)
{
    g_prog[g_nins] = { op, a, b, c, 0 };
    return g_nins++;
}

// ---------------- 词法分析 ----------------
enum { T_EOF = 0, T_NUM = 256, T_ID, T_INT, T_IF, T_ELSE, T_WHILE, T_RETURN,
       T_LE, T_GE, T_EQ, T_NE };

static const char* g_p;
static int  g_tok;
static int  g_num;
static char g_id[32];

static void next(void)
{
    while (*g_p == ' ' || *g_p == '\n' || *g_p == '\t' || *g_p == '\r') g_p++;
    char c = *g_p;
    if (c == 0) { g_tok = T_EOF; return; }
    if (c >= '0' && c <= '9') {
        int v = 0;
        while (*g_p >= '0' && *g_p <= '9') v = v * 10 + (*g_p++ - '0');
        g_num = v; g_tok = T_NUM; return;
    }
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_') {
        int i = 0;
        while ((*g_p >= 'a' && *g_p <= 'z') || (*g_p >= 'A' && *g_p <= 'Z')
               || (*g_p >= '0' && *g_p <= '9') || *g_p == '_')
            g_id[i++] = *g_p++;
        g_id[i] = 0;
        if (!strcmp(g_id, "int"))         g_tok = T_INT;
        else if (!strcmp(g_id, "if"))     g_tok = T_IF;
        else if (!strcmp(g_id, "else"))   g_tok = T_ELSE;
        else if (!strcmp(g_id, "while"))  g_tok = T_WHILE;
        else if (!strcmp(g_id, "return")) g_tok = T_RETURN;
        else g_tok = T_ID;
        return;
    }
    g_p++;
    if (c == '<' && *g_p == '=') { g_p++; g_tok = T_LE; }
    else if (c == '>' && *g_p == '=') { g_p++; g_tok = T_GE; }
    else if (c == '=' && *g_p == '=') { g_p++; g_tok = T_EQ; }
    else if (c == '!' && *g_p == '=') { g_p++; g_tok = T_NE; }
    else g_tok = (unsigned char)c;
}

static void expect(int t) { if (g_tok == t) next(); }

static int var_slot(const char* name)
{
    for (int i = 0; i < g_nvars; i++)
        if (!strcmp(g_names[i], name)) return i;
    strcpy(g_names[g_nvars], name);
    return g_nvars++;
}

// ---------------- 语法分析（直接生成三地址码） ----------------
static int g_invert;   // 条件折叠标记：expr == 0 时直接复用左值寄存器

static int parse_expr(void);
static void parse_stmt(void);

static int parse_primary(void)
{
    if (g_tok == T_NUM) {
        int t = alloc_t(); emit(OP_CONST, t, g_num, 0); next(); return t;
    }
    if (g_tok == T_ID) {
        int r = var_slot(g_id); next(); return r;
    }
    // '(' expr ')'
    next();
    int r = parse_expr();
    expect(')');
    return r;
}

static int parse_mul(void)
{
    int a = parse_primary();
    while (g_tok == '*' || g_tok == '/' || g_tok == '%') {
        int t = g_tok; next();
        int b = parse_primary();
        int dst = (a >= 32) ? a : alloc_t();
        emit(t == '*' ? OP_MUL : t == '/' ? OP_DIV : OP_MOD, dst, a, b);
        if (b != dst) free_t(b);
        a = dst;
    }
    return a;
}

static int parse_add(void)
{
    int a = parse_mul();
    while (g_tok == '+' || g_tok == '-') {
        int t = g_tok; next();
        int b = parse_mul();
        Ins last = g_prog[g_nins - 1];
        if (last.op == OP_CONST && b >= 32 && last.a == b) {
            g_nins--; free_t(b);              // 撤销常量装载，折叠为立即数
            int dst = (a >= 32) ? a : alloc_t();
            emit(t == '+' ? OP_ADDI : OP_SUBI, dst, a, last.b);
            a = dst;
            continue;
        }
        if (last.op == OP_CONST && a >= 32 && last.a == a) {
            g_nins--; free_t(a);
            int dst = (b >= 32) ? b : alloc_t();
            emit(t == '+' ? OP_ADDI : OP_RSUBI, dst, b, last.b);
            a = dst;
            continue;
        }
        int dst = (a >= 32) ? a : alloc_t();
        emit(t == '+' ? OP_ADD : OP_SUB, dst, a, b);
        if (b != dst) free_t(b);
        a = dst;
    }
    return a;
}

static int parse_expr(void)
{
    g_invert = 0;
    int a = parse_add();
    int t = g_tok;
    if (t == '<' || t == '>' || t == T_LE || t == T_GE || t == T_EQ || t == T_NE) {
        next();
        int b = parse_add();
        // 折叠 "x == 0" / "x != 0"：直接用 x 寄存器做 JZ/JNZ
        if ((t == T_EQ || t == T_NE) && b >= 32
            && g_prog[g_nins - 1].op == OP_CONST && g_prog[g_nins - 1].b == 0) {
            free_t(b);
            g_invert = (t == T_EQ);
            return a;
        }
        int dst = (a >= 32) ? a : alloc_t();
        emit(t == '<' ? OP_LT : t == '>' ? OP_GT : t == T_LE ? OP_LE :
             t == T_GE ? OP_GE : t == T_EQ ? OP_EQ : OP_NE, dst, a, b);
        if (b != dst) free_t(b);
        return dst;
    }
    return a;
}

// 在值上下文（赋值/return）中取表达式结果，必要时把折叠条件物化为 0/1
static int parse_value(void)
{
    int r = parse_expr();
    if (g_invert) {
        int z = alloc_t(); emit(OP_CONST, z, 0, 0);
        int dst = (r >= 32) ? r : alloc_t();
        emit(OP_EQ, dst, r, z);
        free_t(z);
        g_invert = 0;
        r = dst;
    }
    return r;
}

// 把表达式结果写入变量：就地改写最后一条指令的目标寄存器，省掉 MOV
static void store_to(int slot, int r)
{
    if (r == slot) return;
    if (r >= 32) {
        Ins* last = &g_prog[g_nins - 1];
        if (last->a == r && last->op != OP_JMP && last->op != OP_JZ
            && last->op != OP_JNZ && last->op != OP_RET) {
            last->a = slot;
            free_t(r);
            return;
        }
    }
    emit(OP_MOV, slot, r, 0);
    free_t(r);
}

static void parse_stmt(void)
{
    g_temp = 32;   // 语句边界回收全部临时寄存器
    if (g_tok == '{') {
        next();
        while (g_tok != '}') parse_stmt();
        next();
    } else if (g_tok == T_INT) {          // int x = expr;
        next();
        int slot = var_slot(g_id);
        next();
        if (g_tok == '=') {
            next();
            int r = parse_value();
            store_to(slot, r);
        } else emit(OP_CONST, slot, 0, 0);
        expect(';');
    } else if (g_tok == T_IF) {
        next(); expect('(');
        int c = parse_expr(); int inv = g_invert;
        expect(')');
        int jz = emit(inv ? OP_JNZ : OP_JZ, c, 0, 0);
        free_t(c);
        parse_stmt();
        if (g_tok == T_ELSE) {
            next();
            int jmp = emit(OP_JMP, 0, 0, 0);
            g_prog[jz].b = g_nins;
            parse_stmt();
            g_prog[jmp].a = g_nins;
        } else {
            g_prog[jz].b = g_nins;
        }
    } else if (g_tok == T_WHILE) {
        next();
        int top = g_nins;
        expect('(');
        int c = parse_expr(); int inv = g_invert;
        expect(')');
        int jz = emit(inv ? OP_JNZ : OP_JZ, c, 0, 0);
        free_t(c);
        parse_stmt();
        emit(OP_JMP, top, 0, 0);
        g_prog[jz].b = g_nins;
    } else if (g_tok == T_RETURN) {
        next();
        int r = parse_value();
        expect(';');
        emit(OP_RET, r, 0, 0);
    } else {                              // x = expr;
        int slot = var_slot(g_id);
        next(); expect('=');
        int r = parse_value();
        expect(';');
        store_to(slot, r);
    }
}

// ---------------- 超指令窥孔优化 ----------------
// 融合安全性检查：区间内部 (lo,hi] 不得作为任何跳转目标。
// 临时寄存器的活跃期止于语句边界（每条语句开头重置分配指针），
// 且模式匹配已保证链内引用关系，故无需全局单引用检查。
static int fusible(int lo, int hi)
{
    for (int i = 0; i < g_nins; i++) {
        Ins in = g_prog[i];
        int tgt = -1;
        if (in.op == OP_JMP) tgt = in.a;
        else if (in.op == OP_JZ || in.op == OP_JNZ) tgt = in.b;
        else if (in.op == OP_RSUBI_JMP) tgt = in.d;
        if (tgt > lo && tgt <= hi) return 0;
    }
    return 1;
}

static void peephole(void)
{
    for (int i = 0; i + 2 < g_nins; i++) {
        Ins p = g_prog[i], q = g_prog[i+1], r = g_prog[i+2];
        // x*x <= y 取反跳转 -> SQJZ x,y,target（占 3 格，直落时 pc+2 跳过空槽）
        if (p.op == OP_MUL && p.b == p.c && p.a >= 32
            && q.op == OP_LE && q.b == p.a && q.a >= 32
            && r.op == OP_JZ && r.a == q.a
            && fusible(i, i+2)) {
            g_prog[i] = { OP_SQJZ, p.b, q.c, r.b, 0 };
            g_prog[i+1].op = OP_NOP;
            g_prog[i+2].op = OP_NOP;
            i += 2;
            continue;
        }
        // K - x 后无条件回跳 -> RSUBI_JMP（占 2 格）
        if (p.op == OP_RSUBI && q.op == OP_JMP && fusible(i, i+1)) {
            g_prog[i] = { OP_RSUBI_JMP, p.a, p.b, p.c, q.a };
            g_prog[i+1].op = OP_NOP;
            i += 1;
            continue;
        }
        // x % y 后直接条件跳转 -> MODJNZ / MODJZ（占 2 格）
        if (p.op == OP_MOD && p.a >= 32
            && (q.op == OP_JNZ || q.op == OP_JZ) && q.a == p.a
            && fusible(i, i+1)) {
            g_prog[i] = { q.op == OP_JNZ ? OP_MODJNZ : OP_MODJZ, p.b, p.c, q.b, 0 };
            g_prog[i+1].op = OP_NOP;
            i += 1;
        }
    }
}

static void compile(char* str)
{
    g_p = str; g_nins = 0; g_nvars = 0; g_temp = 32;
    next();
    // 函数头: int func ( int n )
    expect(T_INT); next(); expect('('); expect(T_INT);
    var_slot(g_id); next(); expect(')');
    parse_stmt();
    peephole();
}

// ---------------- 寄存器虚拟机 ----------------
int run(int n, char str[10000])
{
    // 源码指纹：内容不变则复用已编译字节码
    unsigned long h = 1469598103934665603UL;
    for (const char* q = str; *q; q++) h = (h ^ (unsigned char)*q) * 1099511628211UL;
    if (h != g_hash) { compile(str); g_hash = h; }

    int regs[64];
    regs[0] = n;

    const Ins* prog = g_prog;
    int pc = 0;
    static void* jt[] = {
        &&L_CONST, &&L_MOV, &&L_ADD, &&L_SUB, &&L_MUL, &&L_DIV, &&L_MOD,
        &&L_LT, &&L_LE, &&L_GT, &&L_GE, &&L_EQ, &&L_NE,
        &&L_ADDI, &&L_SUBI, &&L_RSUBI, &&L_JMP, &&L_JZ, &&L_JNZ, &&L_RET,
        &&L_SQJZ, &&L_MODJNZ, &&L_MODJZ, &&L_NOP, &&L_RSUBI_JMP
    };
    Ins in;
    #define GO() goto *jt[(in = prog[pc++]).op]
    GO();
    L_CONST: regs[in.a] = in.b; GO();
    L_MOV:   regs[in.a] = regs[in.b]; GO();
    L_ADD: regs[in.a] = regs[in.b] +  regs[in.c]; GO();
    L_SUB: regs[in.a] = regs[in.b] -  regs[in.c]; GO();
    L_MUL: regs[in.a] = regs[in.b] *  regs[in.c]; GO();
    L_DIV: regs[in.a] = regs[in.b] /  regs[in.c]; GO();
    L_MOD: regs[in.a] = regs[in.b] %  regs[in.c]; GO();
    L_LT:  regs[in.a] = regs[in.b] <  regs[in.c]; GO();
    L_LE:  regs[in.a] = regs[in.b] <= regs[in.c]; GO();
    L_GT:  regs[in.a] = regs[in.b] >  regs[in.c]; GO();
    L_GE:  regs[in.a] = regs[in.b] >= regs[in.c]; GO();
    L_EQ:  regs[in.a] = regs[in.b] == regs[in.c]; GO();
    L_NE:  regs[in.a] = regs[in.b] != regs[in.c]; GO();
    L_ADDI:  regs[in.a] = regs[in.b] + in.c; GO();
    L_SUBI:  regs[in.a] = regs[in.b] - in.c; GO();
    L_RSUBI: regs[in.a] = in.c - regs[in.b]; GO();
    L_JMP: pc = in.a; GO();
    L_JZ:  if (!regs[in.a]) pc = in.b; GO();
    L_JNZ: if ( regs[in.a]) pc = in.b; GO();
    L_RET: return regs[in.a];
    L_SQJZ:   { int x = regs[in.a]; if (x * x > regs[in.b]) pc = in.c; else pc += 2; } GO();
    L_MODJNZ: if (regs[in.a] % regs[in.b]) pc = in.c; else pc += 1; GO();
    L_MODJZ:  if (!(regs[in.a] % regs[in.b])) pc = in.c; else pc += 1; GO();
    L_NOP: GO();
    L_RSUBI_JMP: regs[in.a] = in.c - regs[in.b]; pc = in.d; GO();
    #undef GO
}
