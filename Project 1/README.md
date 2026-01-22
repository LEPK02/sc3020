## Run application

### Using `cl`

#### Installing `cl`

1. Download and run installer from [Microsoft C++ Build Tools](https://visualstudio.microsoft.com/visual-cpp-build-tools/)
2. Select `Desktop development with C++` in the installer
3. Upon install, run `x86 Native Tools Command Prompt` (32-bit) or `x64 Native Tools Command Prompt for VS 2022` (64-bit) application to open the terminal

#### Compiling and Running the Program

1. Navigate to `build` folder using `x86 Native Tools Command Prompt` or `x64 Native Tools Command Prompt for VS 2022`
```bash
cd project_1
mkdir build
cd build
```

2. Build using `cl`
```bash
cl /std:c++17 /EHsc /I ..\include ..\src\*.cpp /Fe:heapdb.exe
```

3. Run the program (from `project_1\build`)
```bash
heapdb.exe task1 ..\games.txt ..\heapfile.bin
heapdb.exe task2 ..\heapfile.bin ..\index.bin
heapdb.exe task3 ..\heapfile.bin ..\index.bin
```

Task 2 and 3 can be ran with printing the tree using a `true` argument:
```bash
heapdb.exe task2 ..\heapfile.bin ..\index.bin true
heapdb.exe task3 ..\heapfile.bin ..\index.bin true
```

### Using `cmake`
1. [Download and install CMake](https://cmake.org/download/)

2. Navigate to `build` folder
```bash
cd project_1
mkdir build
cd build
```

3. Build using `cmake`
```bash
cmake ..
cmake --build . --config Debug
```

4. Run the program
```bash
.\Debug\heapdb.exe task1 ..\games.txt ..\heapfile.bin
.\Debug\heapdb.exe task2 ..\heapfile.bin ..\index.bin
.\Debug\heapdb.exe task3 ..\heapfile.bin ..\index.bin
```

Task 2 and 3 can be ran with printing the tree using a `true` argument:
```bash
.\Debug\heapdb.exe task2 ..\heapfile.bin ..\index.bin true
```
