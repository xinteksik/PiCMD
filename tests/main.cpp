#include "harness.h"

void RunScsiCacheTests();
void RunScsiPhysicalReadTests();
void RunViaShiftTests();

int main()
{
	RunScsiCacheTests();
	RunScsiPhysicalReadTests();
	RunViaShiftTests();
	return Harness::Summary();
}
