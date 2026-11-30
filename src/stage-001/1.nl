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

        return 0;
}
