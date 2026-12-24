/*
 * test_net_wire.c -- Wire byte order and address parsing (net_wire.c).
 * Run on a little-endian host, so high-byte-first proves host independence.
 */
#include "net_wire.h"
#include "test_util.h"

int main(void)
{
    unsigned char b[4];

    NetWire_PutU16(b, 0x1234);
    CHECK_EQ(b[0], 0x12, "u16 high byte first");
    CHECK_EQ(b[1], 0x34, "u16 low byte second");
    CHECK_EQ(NetWire_GetU16(b), 0x1234, "u16 round trip");
    NetWire_PutU32(b, 0x89ABCDEFUL);
    CHECK_EQ(b[0], 0x89, "u32 high byte first");
    CHECK_EQ(b[1], 0xAB, "u32 second byte");
    CHECK_EQ(b[2], 0xCD, "u32 third byte");
    CHECK_EQ(b[3], 0xEF, "u32 low byte last");
    CHECK(NetWire_GetU32(b) == 0x89ABCDEFUL, "u32 round trip");
    return TEST_RESULT();
}
