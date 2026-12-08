// MCEmulator Stage 1 - test Android ELF shared object.
// Built as: x86_64 Linux ELF .so (clang -target x86_64-unknown-linux-gnu
// -nostdlib) and loaded by the mcpelauncher ELF linker running on Windows.
// No libc references: must be fully self-contained (no undefined symbols).

int add3(int a, int b, int c) { return a + b + c; }

int mul2(int a) { return a * 2; }

// .data segment exercise: proves writable segments land correctly
static int counter = 7;
int bump(void) { counter += 3; return counter; }

// .bss exercise: zero-initialized page
static int zeroes[4096];
int check_zeroes(void) {
    for (int i = 0; i < 4096; i++)
        if (zeroes[i] != 0) return 0;
    return 1;
}
