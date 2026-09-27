# vntlib

A C++ library.

## Requirements

- CMake 3.14 or later
- C++14 compatible compiler

## Building

```
mkdir build
cd build
cmake ..
cmake --build .
```

### Build options

| Option | Default | Description |
|---|---|---|
| BUILD_SHARED_LIBS | OFF | Build as shared library (DLL) |
| VNTLIB_BUILD_TESTS | ON | Build test executables |
| VNTLIB_BUILD_EXAMPLES | ON | Build example programs |

### Run tests

```
cd build
ctest --output-on-failure
```

### Install

```
cmake --install . --prefix <install-path>
```

## Usage in another CMake project

After installing:

```cmake
find_package(vntlib REQUIRED)
target_link_libraries(your_target PRIVATE vntlib::vntlib)
```

Or via add_subdirectory:

```cmake
add_subdirectory(vntlib)
target_link_libraries(your_target PRIVATE vntlib::vntlib)
```
