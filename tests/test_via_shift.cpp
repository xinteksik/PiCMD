// Tests for the 6522 shift register in the mode the CMD HD uses to receive
// C128 fast serial (011, shift in under the external CB1 clock).
//
// Each case is one of the faults behind "62, FILE NOT FOUND" in C128 mode:
// the host's fast serial bytes - the filename among them - arrived mangled.

#include "harness.h"
#include "m6522.h"

namespace
{
	const unsigned char ACR_SHIFT_IN_EXT = 0x0c;	// 011 in bits 4-2
	const unsigned char IR_SR_FLAG = 0x04;

	// register numbers (the enum in m6522.h is private)
	const unsigned REG_SR = 10, REG_ACR = 11, REG_PCR = 12, REG_IFR = 13;

	struct Via
	{
		m6522 via;
		Interrupt irq;

		Via(unsigned char pcr = 0x00)
		{
			via.ConnectIRQ(&irq);
			via.Reset();
			via.Write(REG_PCR, pcr);
			via.Write(REG_ACR, ACR_SHIFT_IN_EXT);
			via.InputCB1(false);
			via.Execute();
			via.Read(REG_SR);	// start a fresh count
		}

		// One bit the way a CIA sends it: data set up while the clock is low,
		// the receiver samples on the rising edge, and the sender changes the
		// data again on the falling edge.
		void ClockBit(bool bit)
		{
			via.InputCB2(bit);
			via.Execute();
			via.InputCB1(true);		// rising edge - the sample point
			via.Execute();
			via.Execute();
			via.InputCB2(!bit);		// data changes with the falling edge
			via.InputCB1(false);
			via.Execute();
			via.Execute();
		}

		void ClockByte(unsigned char value)
		{
			for (int i = 7; i >= 0; --i)
				ClockBit(((value >> i) & 1) != 0);
		}

		bool SRFlag() { return (via.Peek(REG_IFR) & IR_SR_FLAG) != 0; }
	};
}

static void ShiftsInOnRisingEdge()
{
	TEST_CASE("shift in (011) samples CB2 on the rising edge of CB1");
	Via v;
	v.ClockByte(0xA5);
	CHECK(v.SRFlag());
	CHECK_EQ(v.via.Read(REG_SR), 0xA5);

	v.ClockByte(0x3C);
	CHECK(v.SRFlag());
	CHECK_EQ(v.via.Read(REG_SR), 0x3C);
}

static void SRReadRestartsCountWithoutFlag()
{
	TEST_CASE("reading SR restarts the bit count even when the flag is clear");
	Via v;
	// A few stray clocks - the C128's fast serial announcement, say.
	v.ClockBit(true);
	v.ClockBit(false);
	v.ClockBit(true);
	CHECK(!v.SRFlag());
	v.via.Read(REG_SR);

	for (int i = 7; i >= 1; --i)
		v.ClockBit(((0x96 >> i) & 1) != 0);
	CHECK_MSG(!v.SRFlag(), "flag after 7 bits - the stray bits were still counted");
	v.ClockBit((0x96 & 1) != 0);
	CHECK(v.SRFlag());
	CHECK_EQ(v.via.Read(REG_SR), 0x96);
}

static void CountDoesNotStickAfterIFRClear()
{
	TEST_CASE("clearing the SR flag through the IFR does not stop shifting");
	Via v;
	v.ClockByte(0xFF);
	CHECK(v.SRFlag());
	v.via.Write(REG_IFR, IR_SR_FLAG);	// clear through the IFR...
	CHECK(!v.SRFlag());
	v.via.Read(REG_SR);					// ...then read the byte

	v.ClockByte(0x5A);
	CHECK(v.SRFlag());
	CHECK_EQ(v.via.Read(REG_SR), 0x5A);
}

static void CB2IsInputInShiftInModeWhateverThePCR()
{
	TEST_CASE("CB2 is shift data in mode 011 even with the PCR set to output");
	Via v(0xe0);	// PCR: CB2 manual output, high
	v.ClockByte(0x81);
	CHECK(v.SRFlag());
	CHECK_EQ(v.via.Read(REG_SR), 0x81);
}

static void CB1HandshakeDoesNotClobberShiftData()
{
	TEST_CASE("a CB2 handshake PCR does not zero shift data on CB1 edges");
	Via v(0x81);	// PCR: CB2 handshake output, CB1 positive edge
	v.ClockByte(0xF0);
	CHECK(v.SRFlag());
	CHECK_EQ(v.via.Read(REG_SR), 0xF0);
}

// Shift out under timer 2 (101), the mode HDOS sends fast serial bytes in
// (seen in picmd-diag.txt). Run it the way the drive does and watch CB1.
struct ShiftOutTrace
{
	int clockEdges;
	int risingEdges;
	unsigned char sampled;	// CB2 as a receiver sees it on each rising edge
	bool clockEndsHigh;
	bool srFlag;
};

static ShiftOutTrace ShiftOutByT2(unsigned char value, unsigned char latch, int cycles)
{
	m6522 via;
	Interrupt irq;
	via.ConnectIRQ(&irq);
	via.Reset();
	via.Write(8, latch);	// T2 latch low
	via.Write(9, 0);		// T2 high - starts the counter
	via.Write(REG_ACR, 0x14);	// 101 shift out by T2
	via.Write(REG_SR, value);

	ShiftOutTrace t = { 0, 0, 0, false, false };
	bool clk = via.GetShiftClockOut();
	for (int i = 0; i < cycles; ++i)
	{
		via.Execute();
		bool now = via.GetShiftClockOut();
		if (now != clk)
		{
			t.clockEdges++;
			if (now)
			{
				t.risingEdges++;
				t.sampled = (unsigned char)((t.sampled << 1) | (via.GetShiftDataOut() ? 1 : 0));
			}
			clk = now;
		}
	}
	t.clockEndsHigh = via.GetShiftClockOut();
	t.srFlag = (via.Peek(REG_IFR) & IR_SR_FLAG) != 0;
	return t;
}

static void T2ShiftOutClockStopsAfterEightBits()
{
	TEST_CASE("shift out by T2 (101) clocks 8 bits and then stops");
	// Long enough for the byte many times over at this latch.
	ShiftOutTrace t = ShiftOutByT2(0xA5, 4, 2000);
	CHECK(t.srFlag);
	CHECK_EQ(t.risingEdges, 8);
	CHECK_EQ(t.clockEdges, 16);
	CHECK_MSG(t.clockEndsHigh, "shift clock must idle high after the byte");
	CHECK_EQ(t.sampled, 0xA5);
}

static void T2ShiftClockHalfPeriodIsLatchPlusTwo()
{
	TEST_CASE("shift by T2: the clock changes every N+2 cycles");
	const unsigned char latch = 5;	// what HDOS uses for fast serial
	m6522 via;
	Interrupt irq;
	via.ConnectIRQ(&irq);
	via.Reset();
	via.Write(8, latch);
	via.Write(9, 0);
	via.Write(REG_ACR, 0x14);
	via.Write(REG_SR, 0x55);

	bool clk = via.GetShiftClockOut();
	int lastEdge = -1, edges = 0, wrong = 0;
	for (int i = 0; i < 1000; ++i)
	{
		via.Execute();
		bool now = via.GetShiftClockOut();
		if (now != clk)
		{
			if (lastEdge >= 0 && i - lastEdge != latch + 2)
				wrong++;
			lastEdge = i;
			edges++;
			clk = now;
		}
	}
	CHECK_EQ(edges, 16);
	CHECK_EQ(wrong, 0);
}

void RunViaShiftTests()
{
	T2ShiftClockHalfPeriodIsLatchPlusTwo();
	T2ShiftOutClockStopsAfterEightBits();
	ShiftsInOnRisingEdge();
	SRReadRestartsCountWithoutFlag();
	CountDoesNotStickAfterIFRClear();
	CB2IsInputInShiftInModeWhateverThePCR();
	CB1HandshakeDoesNotClobberShiftData();
}
