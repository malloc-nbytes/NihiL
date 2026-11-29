extern proc printf(fmt: u8*, ...): void;
extern proc putchar(c: u8): void;

proc msg(s: u8*): void
{
        printf("%s", s);
        putchar(10);
}

export proc main(): i32
{
        msg("foo");

        printf("fdjksfjdsl");
        putchar(10);

        return 0;
}
