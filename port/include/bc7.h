#ifndef PORT_BC7_H
#define PORT_BC7_H

/* The first level of a .dds picture in the format BC7 (port/src/bc7.c), as RGBA with 4 bytes
 * for each pixel. NULL when it has another format or size, or is too short. The caller frees it. */
unsigned char *port_bc7_read(const char *path, int width, int height);

/* one block of 16 bytes: 4 x 4 pixels, RGBA */
void port_bc7_block(const unsigned char *in, unsigned char out[16][4]);

#endif
