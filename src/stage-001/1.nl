struct Inner {
        z: i32,
}

struct Point {
        x: i32,
        y: i32,
        inner: Inner,
}

export proc _start(): i32
{
        for (let i: i32 = 0; i < 10; i += 1) {
                i += 1;
        }

        let p: Point = Point {
                .x = 1,
                .y = 2,
                .inner = Inner {
                        .z = 3,
                },
        };

        let ar: Inner[2] = {Inner { .z = 1 }, Inner { .z = 2 }};

        p.inner.z = p.inner.z + (Inner { .z = 3 }).z;

        p.x = 3;

        let ptr: u8*;

        let ptr2: u8* = ptr + 1;

        let one: u8 = 1;
        let two: i32 = cast<i32>(one);

        let size_test: i32 = cast<size_t>(sizeof *ptr);

        let x: i32 = 0;
        x += 1;

        while 1 {
                break;
        }

        return 0;
}
