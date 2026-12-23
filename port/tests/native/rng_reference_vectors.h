/* Reference sequences from both original PlayStation executables. */
#ifndef PSX_RNG_REFERENCE_VECTORS_H
#define PSX_RNG_REFERENCE_VECTORS_H

#include <stdint.h>

#define RNG_REFERENCE_LENGTH 65536u
#define RNG_REFERENCE_PREFIX_LENGTH 8u

struct RngReferenceVector
{
    uint32_t seed;
    int prefix[RNG_REFERENCE_PREFIX_LENGTH];
    uint64_t digest;
};

static const struct RngReferenceVector rng_reference_vectors[] = {
    {0u, {0, 21468, 9988, 22117, 3498, 16927, 16045, 19741}, UINT64_C(0x5f01e61f5122de01)}, /* Unseeded startup. */
    {0x00000000u, {0, 21468, 9988, 22117, 3498, 16927, 16045, 19741}, UINT64_C(0x5f01e61f5122de01)},
    {0x00000001u, {16838, 5758, 10113, 17515, 31051, 5627, 23010, 7419}, UINT64_C(0x5885aec542dfc649)},
    {0x7fffffffu, {15929, 4409, 9862, 26718, 8713, 28226, 9080, 32063}, UINT64_C(0x4142093e54ef39a3)},
    {0x80000000u, {0, 21468, 9988, 22117, 3498, 16927, 16045, 19741}, UINT64_C(0x5f01e61f5122de01)},
    {0xffffffffu, {15929, 4409, 9862, 26718, 8713, 28226, 9080, 32063}, UINT64_C(0x4142093e54ef39a3)},
    {0x12345678u, {2929, 28487, 11805, 6548, 9708, 30601, 8339, 27335}, UINT64_C(0x61bb38b7a43a77ff)},
    {0xdeadbeefu, {7169, 7993, 27334, 32065, 29715, 30565, 10612, 28712}, UINT64_C(0x199fbd1fd5704389)},
};

#endif
