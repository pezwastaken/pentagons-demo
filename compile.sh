#!/bin/bash

clang++ -std=c++20 -g -fsanitize=address,undefined -fno-omit-frame-pointer main.cc -o a.out -Wall -Wextra

./a.out

