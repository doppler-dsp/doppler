- **A C++ program on Windows can include doppler and use `std::min` and
    `std::max`.** `buffer.h` and `dp_thread.h` include `<windows.h>`, whose
    macros of the same names broke them. Both headers define `NOMINMAX`
    first. A program that defines `WIN32_LEAN_AND_MEAN` itself no longer gets
    a warning from `dp_thread.h`.
