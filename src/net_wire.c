/*
 * net_wire.c -- Big-endian byte order for network messages. See net_wire.h.
 */
#include "net_wire.h"

void NetWire_PutU16(unsigned char *p, unsigned short v)
{
    p[0] = (unsigned char)((v >> 8) & 0xFF);
    p[1] = (unsigned char)(v & 0xFF);
}

unsigned short NetWire_GetU16(const unsigned char *p)
{
    return (unsigned short)(((unsigned short)p[0] << 8) | (unsigned short)p[1]);
}

void NetWire_PutU32(unsigned char *p, unsigned long v)
{
    NetWire_PutU16(p, (unsigned short)((v >> 16) & 0xFFFF));
    NetWire_PutU16(p + 2, (unsigned short)(v & 0xFFFF));
}

unsigned long NetWire_GetU32(const unsigned char *p)
{
    return ((unsigned long)NetWire_GetU16(p) << 16) | NetWire_GetU16(p + 2);
}

unsigned long NetWire_ParseIp(const char *s)
{
    unsigned long ip = 0, part = 0;
    int dots = 0, digits = 0;

    if (!s) return 0;
    for (;; s++) {
        if (*s >= '0' && *s <= '9') {
            part = part * 10 + (unsigned long)(*s - '0');
            if (++digits > 3 || part > 255) return 0;
        } else if (*s == '.' || *s == '\0' || *s == ':') {
            if (!digits) return 0;
            ip = (ip << 8) | part;
            part = 0;
            digits = 0;
            if (*s == '.') {
                if (++dots > 3) return 0;
            } else {
                break;
            }
        } else {
            return 0;
        }
    }
    return dots == 3 ? ip & 0xFFFFFFFFUL : 0;
}
