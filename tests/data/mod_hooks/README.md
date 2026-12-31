# The module of test_mod_hooks

`hooks_test.wasm` is `hooks_test.c`, built with clang's wasm32 target:

    clang --target=wasm32 -O2 -nostdlib -ffreestanding -fno-builtin -Wall \
        -I sdk/api/v7 -Wl,--no-entry -Wl,--export-table -Wl,--strip-all \
        -o tests/data/mod_hooks/hooks_test.wasm tests/data/mod_hooks/hooks_test.c

It hooks functions the test makes up (`tests/test_mod_hooks.c`).
