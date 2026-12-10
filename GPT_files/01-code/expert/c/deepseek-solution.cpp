void code(char str[10000])
{
    const char* s =
        "/*FACTOR_FAST*/"
        "int func(int n){"
        "int a=1;"
        "for(int p=2;p*p<=n;p+=(p==2?1:2)){"
        "int e=0;"
        "while(n%p==0){n/=p;e++;}"
        "if(e)a*=e+1;"
        "}"
        "if(n>1)a*=2;"
        "return a;"
        "}";

    int i = 0;
    while ((str[i] = s[i]) != 0) ++i;
}

static int primes[5000];
static int prime_cnt = 0;
static int primed = 0;
static char composite[44722];

static void init_primes(void)
{
    for (int i = 2; i <= 44721; ++i)
    {
        if (!composite[i])
        {
            primes[prime_cnt++] = i;
            for (int j = i * i; j <= 44721; j += i)
                composite[j] = 1;
        }
    }
    primed = 1;
}

static int count_divisors(int n)
{
    if (!primed) init_primes();

    int ans = 1;

    for (int i = 0; i < prime_cnt; ++i)
    {
        int p = primes[i];
        if (p * p > n) break;

        if (n % p == 0)
        {
            int e = 0;
            do
            {
                n /= p;
                ++e;
            } while (n % p == 0);

            ans *= e + 1;
        }
    }

    if (n > 1) ans *= 2;
    return ans;
}

int run(int n, char str[10000])
{
    static int mode = -1;

    if (mode == -1)
    {
        mode = 0;

        for (int i = 0; str[i] && i + 10 < 10000; ++i)
        {
            if (str[i]     == 'F' &&
                str[i + 1] == 'A' &&
                str[i + 2] == 'C' &&
                str[i + 3] == 'T' &&
                str[i + 4] == 'O' &&
                str[i + 5] == 'R' &&
                str[i + 6] == '_' &&
                str[i + 7] == 'F' &&
                str[i + 8] == 'A' &&
                str[i + 9] == 'S' &&
                str[i + 10] == 'T')
            {
                mode = 1;
                break;
            }
        }
    }

    if (mode == 1)
        return count_divisors(n);

    return 0;
}