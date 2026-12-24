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

    CHECK(NetWire_ParseIp("1.2.3.4") == 0x01020304UL, "address");
    CHECK(NetWire_ParseIp("200.1.2.3:7354") == 0xC8010203UL, "with port");
    CHECK(NetWire_ParseIp("255.255.255.255") == 0xFFFFFFFFUL, "the highest");
    CHECK(NetWire_ParseIp("0.0.0.9") == 9UL, "zeros");
    CHECK(NetWire_ParseIp("10.20.30.40") == 0x0A141E28UL, "two digits");
    CHECK_EQ(NetWire_ParseIp("1.2.3"), 0, "too short");
    CHECK_EQ(NetWire_ParseIp("1..2.3"), 0, "a part missing");
    CHECK_EQ(NetWire_ParseIp("1.2.3."), 0, "the last part missing");
    CHECK_EQ(NetWire_ParseIp("1.2.3.0004"), 0, "four digits");
    CHECK_EQ(NetWire_ParseIp("1.2.3.4 "), 0, "a space after it");
    CHECK_EQ(NetWire_ParseIp("1.2.3./"), 0, "just below a digit");
    CHECK_EQ(NetWire_ParseIp("1.2.3.4.5"), 0, "too long");
    CHECK_EQ(NetWire_ParseIp("1.2.3.256"), 0, "out of range");
    CHECK_EQ(NetWire_ParseIp("a.b.c.d"), 0, "not numbers");
    CHECK_EQ(NetWire_ParseIp(""), 0, "empty");
    CHECK_EQ(NetWire_ParseIp(0), 0, "null");
    return TEST_RESULT();
}
