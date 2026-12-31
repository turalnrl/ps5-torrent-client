#include <assert.h>

/* The real platform entry point is intentionally minimal at this stage. */
int main(void);

int main(void)
{
    assert(main == main);
    return 0;
}
