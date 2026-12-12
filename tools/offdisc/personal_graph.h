/* Optional, private revision of MP_GRAPHS. Older compact readers retain it
 * as opaque bytes. No other graph version or mandatory section is editable. */
#ifndef MEGAMIX_PERSONAL_GRAPH_H
#define MEGAMIX_PERSONAL_GRAPH_H
#include "profile_format.h"
#define PERSONAL_GRAPH_VERSION 0x3147424du /* MBG1 */
typedef struct {
    mp_u8 id[16], style, reserved, score[2], delta[60];
} personal_graph;
_Static_assert(sizeof(personal_graph)==80,"personal graph wire record");
static int personal_section(const mp_section *s)
{
    return s->type==MP_GRAPHS && s->version==PERSONAL_GRAPH_VERSION &&
           !s->flags && s->stride==sizeof(personal_graph);
}
#endif
