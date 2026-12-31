/*
 * Minimal native-title entry point for the ps5link feasibility probe.
 *
 * This is deliberately C-only. The selected community native-title toolchain
 * has not yet demonstrated C++ STL compatibility for this project.
 *
 * A successful host build of this file is only a syntax check. It does not
 * produce a PS5 ELF, signed title, or prove firmware compatibility.
 */

int main(void)
{
    return 0;
}
