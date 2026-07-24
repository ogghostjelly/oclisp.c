# Build and run
run: build
    ./build/main

# Build with sanitizers
run-san: build (build "-g -fsanitize=address -fsanitize=undefined -fsanitize=leak")
    ./build/main

# Build with debug symbols and run with gdb
run-gdb: (build "-g")
    gdb ./build/main

# Build and put binary in ./build/main
build flags="":
    mkdir -p ./build
    gcc {{flags}} common.c symbol_table.c codegen.c intern.c parse.c bump.c tokenize.c main.c -o ./build/main
    chmod +x ./build/main