/* LD_PRELOAD shim for sanitizer test runs (CMake preset "asan"): dlclose() becomes a no-op so GPU drivers,
 * Vulkan layers and other plugins stay mapped until exit. Otherwise their still-reachable globals turn into
 * "<unknown module>" leaks that LeakSanitizer can neither attribute nor suppress. */
int dlclose(void* handle)
{
    (void)handle;
    return 0;
}
