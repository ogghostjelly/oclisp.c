# oclisp.c

a super simple lisp->C transpiler with comptime execution.

oclisp is a single polyglot that compiles and runs itself.
in bash call `./oclisp.c help`. in BATCH call `.\oclisp.bat help`. in pwsh call `.\oclisp.ps1 help`.
you need tcc, see [#installing-tcc](#installing-tcc).

oclisp compiles this.
```lisp
(fn (int main) ()
  (return (comptime "%i" (+ 1 2))))
```
into this.
```c
int main() {
  printf("int main() {");
  printf("return "); printf("%i", 1 + 2); printf(";");
  printf("}");
}
```
into this.
```c
int main() {
  return 3;
}
```
if its in a comptime context, oclisp emits the code as-is.
if its in a runtime context, oclisp wraps the code in a printf statement.
super simple right!

btw.
`$ fmt expr` is shorthand for `(comptime fmt expr)`.
`@ expr` is shorthand for `(runtime expr)`.

# Examples

comptime expressions.
```lisp
(define (int x) $"%i"(+ 1 2))
```
into this.
```c
int x = 3;
```

comptime statements.
```lisp
$_(define (int x) (+ 1 2))
```
into this.
```c
// nothing.
```

for-loop unrolling.
```lisp
$_(for (define (int i) 0) (< i 3) (++ i)
  @(printf "Hi!\n"))
```
into this.
```c
printf("Hi!\n");
printf("Hi!\n");
printf("Hi!\n");
```

conditional compilation.
```c
$_(if (& (rand) 1)
  @(printf "Secret message!\n"))
```
sometimes into this.
```c
printf("Secret message!\n");
```

# Installing TCC

oclisp uses TCC as a dependency.
You'll need to have both the `tcc` compiler and `libtcc.h` on your system.

The only tested tcc version is `0.9.27`.
See your installed version with `tcc --version`.

> [!TIP]
> You can use `tcc -vv` to see what include paths tcc tries to use.
> You can use `C_INCLUDE_PATH`, `CPATH`, and `LIBRARY_PATH` env vars to add an include/lib directory.

## Linux

Check if your distribution vendors tcc.
Debian has `tcc` and `libtcc-dev` packages.
If not you can compile from source.

```sh
git clone https://repo.or.cz/tinycc.git
cd tinycc
git switch --detach d348a9a5 # version 0.9.27

./configure
make
make install
```

If you still have errors for `tcc` or `libtcc.h` not found after installing.
Make sure that `tcc` is in your PATH and `libtcc.h`/`libtcc.a`/`libtcc.dll` files are in the correct include/lib directories.

## Windows

Windows is kind of russian roulette. I haven't managed to get it working.
Either it fails to compile or when it does compile it segfaults.
I suspect the segfaulting is because TCC tries to create executable memory pages and windows doesn't like that.

You can download a release file from their savannah project, [here](https://download.savannah.gnu.org/releases/tinycc/).
Then add `tcc` to your PATH, `libtcc/libtcc.h` to an include dir, and `libtcc.dll` to a lib dir.

Alternatively, you can use WSL or [msys2](https://www.msys2.org/),
then follow the instructions for installing on Linux above.

For compiling from source without a unix environment, see [`tinycc/win32/tcc-win32.txt`](https://repo.or.cz/tinycc.git/blob/refs/tags/release_0_9_27:/win32/tcc-win32.txt).
Remember to add `tcc` to your PATH and `libtcc.h`/`libtcc.dll` to an include/lib directory.

With MSVC.
```sh
git clone https://repo.or.cz/tinycc.git
cd ./tinycc/win32
git switch --detach d348a9a5 # version 0.9.27

./build-tcc.bat -c cl
```
