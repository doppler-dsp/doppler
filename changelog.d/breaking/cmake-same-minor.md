- **`find_package(doppler 0.95)` refuses an installed 0.96.** CMake accepted
    every later 0.x, and the build then failed on a function whose arguments
    had changed. From 0.96 on it takes only the minor version you ask for, with
    any later patch, and the refusal names both versions. Raise the number in
    your `CMakeLists.txt` when you upgrade
    ([#4242](https://github.com/doppler-dsp/doppler/issues/4242)).
