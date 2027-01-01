/*
 * Minimal native-title entry point for the ps5link feasibility probe.
 *
 * This is deliberately C-only. The candidate community native-title
 * toolchain documents C examples and has not demonstrated C++ STL support
 * for this project. A host syntax test does not create a PS5 binary.
 */

int ps5tc_native_entry_probe(void)
{
    return 0;
}

#ifndef PS5TC_NATIVE_ENTRY_TEST
int main(void)
{
    return ps5tc_native_entry_probe();
}
#endif
