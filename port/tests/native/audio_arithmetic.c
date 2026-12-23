#include <assert.h>
#include <limits.h>
#include <stddef.h>

#include "Game/PSX/AADLIB.h"
#include "Game/PSX/AADSQCMD.h"

static const unsigned long updateRates[] = {0x411AAAAB, 0x208D5555, 0x4E200000, 0x27100000};

static void check_tempo(const AadSequenceSlot *slot, unsigned int mode, unsigned long duration, unsigned short ppqn,
                        unsigned long tickTime)
{
    assert(slot->tempo.quarterNoteTime == duration);
    assert(slot->tempo.ppqn == ppqn);
    assert(slot->tempo.tickTimeFixed == tickTime);
    if (tickTime == 0)
    {
        assert(slot->tempo.ticksPerUpdate == USHRT_MAX);
        assert(slot->tempo.errorPerUpdate == updateRates[mode]);
    }
    else
    {
        assert(slot->tempo.ticksPerUpdate == (unsigned short)(updateRates[mode] / tickTime));
        assert(slot->tempo.errorPerUpdate == updateRates[mode] % tickTime);
    }
}

static void check_slot_tempo(unsigned int mode)
{
    /* Expected 16.16 durations from the original PS-X EXEs in both versions. */
    static const struct
    {
        unsigned long duration;
        int ppqn;
        unsigned long tickTime;
    } cases[] = {
        {500000, 480, 0x0411AAAA},
        {500000, 0, 0xFFFEFFFF},
        {0, 480, 0},
        {32768000, 1, 0},
        {1, 1, 0x00010000},
        {0xFFFFFFFF, 8192, 0xFFFFFFF8},
        {0xFFFFFFFF, 0x40000000, 0x00030003},
        {1, 65536, 1},
        {480000, -1, 0},
        {0xFFFFFFFF, 3, 0x55550000},
    };
    AadSequenceSlot slot = {0};
    AadMemoryStruct memory = {.updateMode = (int)(mode | 0x10)};

    memory.sequenceSlots[1] = &slot;
    aadMem = &memory;

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
    {
        AadTempo tempo = {cases[i].duration, cases[i].ppqn};

        aadSetSlotTempo(1, &tempo);
        check_tempo(&slot, mode, tempo.quarterNoteTime, (unsigned short)tempo.ppqn, cases[i].tickTime);
    }
}

static void check_tempo_commands(unsigned int mode)
{
    AadSequenceSlot controller = {0};
    AadSequenceSlot selected = {0};
    AadMemoryStruct memory = {.updateMode = (int)mode, .numSlots = 2};
    AadSeqEvent event = {.dataByte = {0x01, 0x02, 0x03}};

    memory.sequenceSlots[0] = &controller;
    memory.sequenceSlots[1] = &selected;
    controller.selectedSlotPtr = &selected;
    controller.selectedSlotNum = 1;
    aadMem = &memory;

    selected.tempo.ppqn = 100;
    metaCmdSetTempo(&event, &controller);
#ifdef VERSION_RETAIL
    check_tempo(&selected, mode, 0x010203, 480, 0x00899B33);
#else
    check_tempo(&selected, mode, 0x010203, 100, 0x0294828F);
#endif

    event = (AadSeqEvent){.dataByte = {(char)0x80, 0, 8}};
    selected.tempo.ticksPerUpdate = 1;
    selected.tempo.ppqn = 384;
    metaCmdSetTempo(&event, &controller);
    check_tempo(&selected, mode, 0x800008, 384, 0x55555AAA);

    event = (AadSeqEvent){.dataByte = {(char)0xFF, (char)0xFF, (char)0xFF}};
    selected.tempo.ticksPerUpdate = 1;
    selected.tempo.ppqn = 0;
    metaCmdSetTempo(&event, &controller);
    check_tempo(&selected, mode, 0xFFFFFF, 0, 0xFFFEFFFF);

    event = (AadSeqEvent){.dataByte = {(char)0xDC}};
    selected.tempo.quarterNoteTime = ULONG_MAX;
    selected.tempo.ppqn = 8192;
    metaCmdChangeTempo(&event, &controller);
    check_tempo(&selected, mode, 0x0129E412, 8192, 0x094F2090);

    event.dataByte[0] = 0;
    selected.tempo.quarterNoteTime = 480000;
    selected.tempo.ppqn = 480;
    metaCmdChangeTempo(&event, &controller);
    check_tempo(&selected, mode, ULONG_MAX, 480, 0x88888800);

    assert(controller.tempo.tickTimeFixed == 0);
}

static void record_end(long data, int slotNumber, int status)
{
    unsigned int *calls = (unsigned int *)data;

    assert(slotNumber == 0 && status == 0);
    ++*calls;
}

static void check_sequence(unsigned int mode)
{
    /* Meta events at ticks 1 through 4. The first three fill the queue. */
    unsigned char track[] = {
        1, 0xFF, 1, 1, 1,
        1, 0xFF, 5, 3, 0x07, 0xA1, 0x20,
        1, 0xFF, 7, 1, 0,
        1, 0xFF, 68, 0,
    };
    AadSequenceSlot controller = {.status = 1};
    AadSequenceSlot selected = {0};
    AadSequenceHdr header = {0};
    unsigned char *sequences[] = {(unsigned char *)&header};
    AadMemoryStruct memory = {.updateMode = (int)mode, .numSlots = 2};
    unsigned int endCalls = 0;

    memory.sequenceSlots[0] = &controller;
    memory.sequenceSlots[1] = &selected;
    memory.dynamicSequenceAddressTbl[0] = sequences;
    memory.endSequenceCallback = record_end;
    memory.endSequenceCallbackData = (long)&endCalls;
    controller.selectedSlotPtr = &controller;
    controller.sequencePosition[0] = track;
    controller.tempo.tickTimeFixed = 2;
    controller.tempo.errorPerUpdate = 1;
    selected.tempo.ppqn = 480;
    aadMem = &memory;

    aadSlotUpdate();
    assert(controller.tempo.currentTick == 0 && controller.eventsInQueue[0] == 3);
    aadSlotUpdate();
    assert(controller.selectedSlotPtr == &selected && controller.selectedSlotNum == 1);

    aadSlotUpdate();
    assert(selected.tempo.quarterNoteTime == 0);
    aadSlotUpdate();
    check_tempo(&selected, mode, 500000, 480, 0x0411AAAA);

    aadSlotUpdate();
    assert(selected.tempo.quarterNoteTime == 500000);
    aadSlotUpdate();
    check_tempo(&selected, mode, ULONG_MAX, 480, 0x88888800);

    aadSlotUpdate();
    assert(endCalls == 0);
    aadSlotUpdate();
    assert(endCalls == 1 && controller.sequencePosition[0] == NULL);
    assert(memory.updateCounter == 8);
}

int main(void)
{
    for (unsigned int mode = 0; mode < sizeof(updateRates) / sizeof(updateRates[0]); mode++)
    {
        check_slot_tempo(mode);
        check_tempo_commands(mode);
        check_sequence(mode);
    }
    aadMem = NULL;
    return 0;
}
