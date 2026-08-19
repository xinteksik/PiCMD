// Pi-CMD - A Commodore CMD-HD hard drive emulator
//
// Wired NTP time sync (feature/wifi-time-set, phase 1).
//
// One-shot, bounded-time helper: brings up the network by hand (DHCP, ARP,
// SNTP) over the raw Ethernet frame I/O uspi already exposes for the Pi's
// onboard USB-Ethernet chip (USPiSendFrame/USPiReceiveFrame), with no
// persistent stack and no interrupts. Every stage is bounded against the
// free-running BCM system timer, so a missing cable or an unreachable
// server can never hang boot past the requested timeout - on any failure
// this just returns false and the caller keeps using the RTC's existing
// (free-running) time.
//
// This file is part of Pi1541.
//
// Pi1541 is free software : you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// Pi1541 is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with Pi1541. If not, see <http://www.gnu.org/licenses/>.

#ifndef NTPCLIENT_H
#define NTPCLIENT_H

#include "types.h"

class PiCMDHD;

// serverIPText: dotted-quad IPv4 address (no DNS resolver here).
// utcOffsetMinutes: added to the UTC time from the server before setting the RTC.
// timeoutMs: overall budget across DHCP + ARP + NTP; on expiry returns false.
// Returns true and has set piCMDHD.rtc on success; false (RTC left untouched) otherwise.
bool NtpClient_FetchAndSetTime(PiCMDHD& piCMDHD, const char* serverIPText, s32 utcOffsetMinutes, u32 timeoutMs);

#endif
