/*
 * net_wire.h -- Wire byte order: every multi-byte field is big-endian, read
 * and written a byte at a time (no unaligned access on a 68000).
 */
#ifndef NET_WIRE_H
#define NET_WIRE_H

void NetWire_PutU16(unsigned char *p, unsigned short v);
unsigned short NetWire_GetU16(const unsigned char *p);
void NetWire_PutU32(unsigned char *p, unsigned long v);
unsigned long NetWire_GetU32(const unsigned char *p);
/* "a.b.c.d" to a u32; 0 if it is not an IPv4 address. */
unsigned long NetWire_ParseIp(const char *s);

#endif /* NET_WIRE_H */
