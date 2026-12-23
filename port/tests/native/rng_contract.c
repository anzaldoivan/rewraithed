#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#include "Game/FX.h"
#include "Game/GAMELOOP.h"
#include "Game/MATH3D.h"
#include "Game/MONSTER/MONLIB.h"
#include "Game/PLAN/PLANAPI.h"
#include "Game/STREAM.h"
#include "Overlays/skinbos/skinbos.h"
#include "rng_reference_vectors.h"

void SKINBOS_DoPhaseFade(Instance *instance, int limit);
int rng_peer_next(void);
void rng_peer_seed(unsigned int seed);
int rng_host_next(void);
void rng_host_seed(unsigned int seed);

void FX_StartPassthruFX(Instance *instance, SVector *normal, SVector *point)
{
    (void)instance;
    (void)normal;
    (void)point;
    abort();
}

void FX_EndPassthruFX(Instance *instance)
{
    (void)instance;
    abort();
}

unsigned long MON_GetTime(Instance *instance)
{
    (void)instance;
    abort();
}

StreamUnit *STREAM_GetStreamUnitWithID(long id)
{
    (void)id;
    abort();
}

int PLANAPI_FindNodePositionInUnit(StreamUnit *unit, Position *position, int id, int type)
{
    (void)unit;
    (void)position;
    (void)id;
    (void)type;
    abort();
}

long MATH3D_LengthXYZ(long x, long y, long z)
{
    (void)x;
    (void)y;
    (void)z;
    abort();
}

static int check_value(const char *label, int actual, int expected)
{
    if (actual == expected)
    {
        return 0;
    }
    fprintf(stderr, "%s expected %d, got %d\n", label, expected, actual);
    return 1;
}

static uint64_t digest_value(uint64_t digest, int value)
{
    unsigned int bits = (unsigned int)value;
    digest = (digest ^ (bits & 255u)) * UINT64_C(0x100000001b3);
    return (digest ^ ((bits >> 8) & 255u)) * UINT64_C(0x100000001b3);
}

static int check_vector(const struct RngReferenceVector *reference, int startup)
{
    uint64_t digest = UINT64_C(0xcbf29ce484222325);
    unsigned int first_mismatch = RNG_REFERENCE_PREFIX_LENGTH;
    unsigned int first_out_of_range = RNG_REFERENCE_LENGTH;
    int mismatch_value = 0;
    int out_of_range_value = 0;
    for (unsigned int index = 0; index < RNG_REFERENCE_LENGTH; ++index)
    {
        int value = rand();
        if (index < RNG_REFERENCE_PREFIX_LENGTH && value != reference->prefix[index] &&
            first_mismatch == RNG_REFERENCE_PREFIX_LENGTH)
        {
            first_mismatch = index;
            mismatch_value = value;
        }
        if ((value < 0 || value > 32767) && first_out_of_range == RNG_REFERENCE_LENGTH)
        {
            first_out_of_range = index;
            out_of_range_value = value;
        }
        digest = digest_value(digest, value);
    }

    if (first_mismatch == RNG_REFERENCE_PREFIX_LENGTH && first_out_of_range == RNG_REFERENCE_LENGTH &&
        digest == reference->digest)
    {
        return 0;
    }

    fprintf(stderr, "%s (0x%08" PRIx32 ")\n", startup ? "Unseeded startup" : "Explicit seed", reference->seed);
    if (first_mismatch != RNG_REFERENCE_PREFIX_LENGTH)
    {
        fprintf(stderr, "  Value %u expected %d, got %d\n", first_mismatch, reference->prefix[first_mismatch],
                mismatch_value);
    }
    if (first_out_of_range != RNG_REFERENCE_LENGTH)
    {
        fprintf(stderr, "  Value %u outside 0..32767, got %d\n", first_out_of_range, out_of_range_value);
    }
    fprintf(stderr, "  %u-value digest expected %016" PRIx64 ", got %016" PRIx64 "\n", RNG_REFERENCE_LENGTH,
            reference->digest, digest);
    return 1;
}

static int check_seed_and_shared_state(const struct RngReferenceVector *reference)
{
    srand(reference->seed);
    int failures = check_value("Shared state, caller value 0", rand(), reference->prefix[0]);
    failures += check_value("Shared state, peer value 1", rng_peer_next(), reference->prefix[1]);
    failures += check_value("Shared state, caller value 2", rand(), reference->prefix[2]);
    rng_peer_seed(reference->seed);
    failures += check_value("Reseed from peer, caller value 0", rand(), reference->prefix[0]);
    srand(reference->seed);
    failures += check_value("Reseed from caller, peer value 0", rng_peer_next(), reference->prefix[0]);
    return failures;
}

static int check_overlay_state(const struct RngReferenceVector *reference)
{
    SkinbosAttributes tune = {0};
    SkinbosVars skinbos = {0};
    MonsterAttributes attributes = {.tunData = &tune};
    MonsterVars monster = {.extraVars = &skinbos};
    Instance instance = {.extraData = &monster, .data = &attributes};

    srand(reference->seed);
    int failures = check_value("Before overlay, caller value 0", rand(), reference->prefix[0]);
    SKINBOS_DoPhaseFade(&instance, 7);
    failures += check_value("Overlay phase level after value 1", skinbos.phase_level, 1);
    failures += check_value("After overlay, caller value 2", rand(), reference->prefix[2]);
    return failures;
}

static int check_host_isolation(const struct RngReferenceVector *reference)
{
    const unsigned int host_seed = 0x0badc0deu;
    rng_host_seed(host_seed);
    int host_first = rng_host_next();
    int host_second = rng_host_next();

    rng_host_seed(host_seed);
    srand(reference->seed);
    int failures = check_value("Host value 0 after game seed", rng_host_next(), host_first);
    failures += check_value("Game value 0 after host draw", rand(), reference->prefix[0]);
    failures += check_value("Host value 1 after game draw", rng_host_next(), host_second);
    rng_host_seed(host_seed);
    failures += check_value("Game value 1 after host seed", rand(), reference->prefix[1]);
    return failures;
}

int main(void)
{
    const struct RngReferenceVector *seed_one = &rng_reference_vectors[2];
    int failures = check_vector(&rng_reference_vectors[0], 1);
    for (size_t index = 1; index < sizeof(rng_reference_vectors) / sizeof(rng_reference_vectors[0]); ++index)
    {
        srand(rng_reference_vectors[index].seed);
        failures += check_vector(&rng_reference_vectors[index], 0);
    }
    failures += check_seed_and_shared_state(seed_one);
    failures += check_overlay_state(seed_one);
    failures += check_host_isolation(seed_one);
    return failures != 0 ? EXIT_FAILURE : EXIT_SUCCESS;
}
