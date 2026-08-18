# Validation

This repository was checked before packaging.

- Source files checked: **19**
- Source files carrying `SPDX-License-Identifier: MPL-2.0`: **19 / 19**
- Average source comment density: **41.3%**
- Lowest source comment density: **MidiSysex.cpp — 23.2%**
- Highest source comment density: **pedal-firmware-avr.ino — 84.2%**
- Generic-name audit: no legacy research/vendor/product identifiers remained in the distributable tree.
- C++ syntax smoke test: passed with `-std=c++17 -Wall -Wextra -Werror -fsyntax-only` using host stubs for the Arduino/platform APIs.

The syntax smoke test is not a substitute for compiling with the actual Arduino board core. A real target build should be part of CI once the repository toolchain is pinned.
