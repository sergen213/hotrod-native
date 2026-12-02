# Header-only public-domain stb (image decode/encode, vorbis). Compiled once in hr_stb.
add_library(hr_stb STATIC stb_impl.c)
target_include_directories(hr_stb SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/stb)
target_compile_options(hr_stb PRIVATE -w)
