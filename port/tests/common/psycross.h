/* The functions of the port that PsyCross's library names. The tests never open its window. */
#ifndef REWRAITHED_TEST_PSYCROSS_H
#define REWRAITHED_TEST_PSYCROSS_H

void port_osd_note(const char *format, ...) { (void)format; }
void PsyX_PortVideoHotkey(int scancode) { (void)scancode; }
void PsyX_PortCycleDisplay(void) {}
int port_feedback_allowed(int y) { (void)y; return 0; }
void port_save_screenshot(const unsigned char *rgba, int width, int height)
{
    (void)rgba; (void)width; (void)height;
}

#endif
