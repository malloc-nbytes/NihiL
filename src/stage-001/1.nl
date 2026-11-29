extern proc printf(fmt: u8*, ...): void;

export proc main(): i32
{
        for (let i: i32 = 0; i < 10; i += 1) {
                printf("%d", i);
        }

        return 0;
}
