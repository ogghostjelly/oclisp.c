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
    gcc {{flags}} oclisp.c main.c -o ./build/main
    chmod +x ./build/main

# Run tests
test:
    mkdir -p ./build
    gcc -g -fsanitize=address -fsanitize=undefined -fsanitize=leak oclisp.c test.c -o ./build/test
    chmod +x ./build/test
    ./build/test
