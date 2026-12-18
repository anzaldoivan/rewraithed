#include <assert.h>

_Static_assert(sizeof(void *) == 4 && sizeof(long) == 4 && sizeof(int) == 4 && sizeof(short) == 2,
               "PSX game ABI");

long SOUL_CalcAccel(long delta, long vel, long magnitude);

int main(void)
{
    assert(SOUL_CalcAccel(7, -1, 3) == 37);
    assert(SOUL_CalcAccel(7, 0, 3) == 11);
    assert(SOUL_CalcAccel(-7, 1, 3) == -37);
    assert(SOUL_CalcAccel(-7, 0, 3) == -11);
    assert(SOUL_CalcAccel(0, 0, 3) == 0);
    assert(SOUL_CalcAccel(0, 0, 0) == -1);
    assert(SOUL_CalcAccel(7, -1, 0) == -1);
    assert(SOUL_CalcAccel(7, 0, 0) == -1);
    assert(SOUL_CalcAccel(-7, 1, 0) == 1);
    assert(SOUL_CalcAccel(-7, 0, 0) == 1);

    /* DIV uses the sign of the wrapped 32-bit product. */
    assert(SOUL_CalcAccel(0x08000000L, -1, 0) == 1);
    assert(SOUL_CalcAccel(0x10000000L, -1, 0) == -1);
    return 0;
}
