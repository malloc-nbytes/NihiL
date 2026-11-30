extern proc printf(fmt: u8*, ...): void;
extern proc putchar(c: u8): void;

proc msg(s: u8*): void
{
        printf("%s", s);
        putchar(10);
}

proc assert(a: i32): i32
{
        if (a == 0) {
                msg("assertion failed");
                return 0;
        }

        return 1;
}

export proc main(): i32
{
        let ar: i32[3][3] = {
                {1,2,3},
                {4,5,6},
                {7,8,9},
        };

        printf("%d", ar[0][0]);
        putchar(10);

        return 0;
}
