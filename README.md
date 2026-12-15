# oclisp.c

a super simple lisp->C transpiler with comptime execution.

oclisp is a single polyglot file that compiles and runs itself.
in bash call `./oclisp.c help`. in BATCH call `.\oclisp.bat help`. in pwsh call `.\oclisp.ps1 help`.

you need zig installed and in your `PATH`, if you have nix just call `nix-shell`.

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

[accompanying blog post](https://ogghostjelly.github.io/slog/oclisp.html)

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
```lisp
$_(if (& (rand) 1)
  @(printf "Secret message!\n"))
```
sometimes into this.
```c
printf("Secret message!\n");
```

# Contribution

have fun! this is a stupid project anyway.
make the code fun not practial.
comma operators are fun. and no auto-formatters!

cool! makes me think (good)! beautiful!
```c
void strcpy(char *to, char *from) {
  while (*to++ = *from++)
    ;
}
```

boring, dull, obvious
```c
void strcpy(char *to, char *from) {
  for (int i = 0; from[i] != '\0'; i++) {
    to[i] = from[i]
  }
}
```
