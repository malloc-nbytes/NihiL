extern proc printf(fmt: u8*, ...): void;

proc sum(a: i32, b: i32): i32
{
        let s: i32 = a + b;
        return s;
}

export proc _start(): i32
{
        let a: i32 = 1 + 2 + 3 * 4 * 5 / 6;
        let x: i32 = sum(1, 2);

        for (let i: i32 = 0; i < 10; i += 1) {
                if i == 5 {
                        break;
                }
                printf("%d", i);
        }

        return 9999;
}
