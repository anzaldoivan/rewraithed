#ifndef PORT_UNCUT_SPIRIT_H
#define PORT_UNCUT_SPIRIT_H

#include "common.h"

#define PORT_SPIRIT_RADIUS 10752

void port_uncut_spirit_begin(void);
void port_uncut_spirit_end(void);
long port_uncut_spirit_cast_id(void);
int port_uncut_spirit_radius(void);
void port_uncut_spirit_hit(Instance *instance, long cast_id);
int port_uncut_spirit_soul(Instance *instance);
void port_uncut_spirit_body_cleanup(Instance *instance);
int port_uncut_spirit_body_collected(Instance *instance);

#endif
