#!/bin/sh
set -e
P=x86_64-w64-mingw32
$P-windres app.rc -O coff -o app.o
$P-g++ -std=c++17 -O3 -Wall -municode -mwindows -static -s pasijans.cpp app.o -o Pasijans.exe -lgdiplus -lgdi32 -luser32 -ladvapi32
