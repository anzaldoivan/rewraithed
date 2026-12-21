# Spirit Glyph regression

The Linux baseline is `build/linux` at `d08026b136ff3c108711e34d16becc6e0455f75f` with `soul-re` at `fb77fce8b3ab1ff8ec1c05c6ada97f069475edc5`. The historical account describes automatic soul extraction and health recovery. It also describes an expanding ring in early builds. This change retains the fork's existing contracting ring. [The Lost Worlds, quoting PSM 19](https://www.thelostworlds.net/SR1/The_Spirit_Glyph.html)

## Engine contracts

| Path | Behavior and integration |
| --- | --- |
| Raziel cast → `GlyphTrigger` → `Glyph_DoSpell` → `Glyph_Broadcast` | Both variants use string animation 4 for Spirit. The animation effect starts the ring, and the ring queues `0x80008` with a cast serial through the existing realm, elevation, matrix, and type filters. The first sweep includes the outer boundary. |
| `MON_DefaultMessageHandler` → `port_uncut_spirit_hit` → `MON_BirthSoul` | The monster queue handles impact and starts `GENERALDEATH`. For an unlinked victim with energy, the native allocator creates the linked soul on that same simulation pass. Allocation failures and preassigned soul IDs follow the normal death path. |
| `SOUL_SoulSuck` → `port_uncut_spirit_soul` | The regular suction messages have a 7,000-unit range, require renewed contact, and can change Raziel's animation. Spirit uses the same soul instance and segment 15 destination, with timed movement and direct `GainHealth` receipt. The normal health debug flag and player history apply. The cast plays the original absorption sound and rumble once. |
| Arrival → `MON_SoulSucked` / `HUMAN_DeadEntry` | The reciprocal body link is checked before credit. Spending the body's energy blocks a second birth. Nonhuman corpse cleanup waits for the base dead flag and performs the normal mana roll. Humans contribute the original quarter-energy amount, capped at 4096, and their dead entry performs their mana roll. The spent entitlement survives save/load during GeneralDeath. |

A stale queued hit is ignored on cast exit or recast. A living link interrupted by cast exit, toggle, or plane change releases to ordinary free-soul behavior. If the originating body disappears during flight, the transfer grants no health. A stall that skips all remaining animation samples can end the cast before its pending transfers settle. Real stream transitions and scripted boss behavior still need gameplay checks.

## Timing

Reading the local Retail and July 14 discs' `raziel.drm` tables gave the same data in both variants. String animation 4 contains one mode-1 stage at speed 4096. Its three sections use keylist 179, which lasts 6000 animation units. Section 0 plays effect 8 at keyframe 32, or 3840 units. The authored cast has 2160 units (720 ms) left at the trigger. The old ring would need about 2.4 seconds from that point.

The new ring fits its inward profile to the animation's remaining time. Nominal ring closure at 5600 leaves room for queued impact and soul updates before the 5800 absorption target and the 6000 completion event. The animation clock drives Spirit only. The FX update still handles the effect's color and lifetime.

These are deterministic fixture samples in animation units for both variants. Birth is observed when the monster handles its queued hit. The 30 and 60 FPS runs agree within one 30 Hz simulation tick. Mixed steps include a 200-unit sample. A separate 600-unit step tests that the ring crosses multiple targets even beyond the ordinary four-tick FX catch-up limit.

| Schedule | Outer birth | Far birth | Human birth | Center birth | All arrivals |
| --- | ---: | ---: | ---: | ---: | ---: |
| 30 FPS | 3940 | 4140 | 4840 | 5740 | 5840 |
| 60 FPS | 3890 | 4090 | 4740 | 5690 | 5840 |
| Mixed | 3890 | 4240 | 4740 | 5740 | 5840 |

## Running the suite

```sh
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build/debug --target test_spirit_glyph_retail test_spirit_glyph_jly14
ctest --test-dir build/debug -R '^spirit_glyph_' --output-on-failure
cmake --build build/debug
ctest --test-dir build/debug --output-on-failure --no-tests=error
```

The 32-bit C fixtures link the generated GLYPH, FX, SOUL and monster handlers. They use the original animation advancement and health code with in-memory keylists, world data, and queue fixtures. The baseline fixture failed at early birth. With the feature in place, independently moving the deadline past animation completion or doubling the health receipt failed in both variants. Both mutations were reverted and all 12 Linux Debug tests passed.

Manual play remains the check for animation and presentation on actual enemies. Try both builds at 30 and 60 FPS with a near/far group and a human, then repeat with a plane or stream transition and ordinary soul devouring. Observe impact, simultaneous soul flight and death, health gain before cast completion, body fade, and mana. Windows build and gameplay were outside this run.
