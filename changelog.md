**1.0.1 (15/10/2026)**
- Fixes:
    - Read commands stopped on VI_SUCCESS_MAX_CNT: replies longer than the read chunk (1 KB for WriteRead and Read, also SCPI binary blocks read with WriteRead) were cut, the rest caused -410 "Query INTERRUPTED" on the next query
    - A reply of exactly the read chunk size read once more and ran into a timeout
    - One byte was written past the read buffer (WriteRead, WriteReadBin, Read, Idn)
    - Idn failed on replies of 1 KB or more
    - Positive completion codes and warnings (e.g. VI_SUCCESS_TERM_CHAR with the termination character enabled) were reported as errors
    - OpenResource leaked the VISA session when viClear failed
- Enhancements:
    - All read commands share one read loop: read again on VI_SUCCESS_MAX_CNT, stop on any other non-negative status, fail on negative status
    - The build stops if the VISA 32-bit types do not match the library
    - No compiler warnings (status format)

**1.0.0 (2025)**
- Enhancements:
    - Initial release
    - 13 core VISA commands
    - R&S VISA integration
    - TEA build system
    - Tcl stubs support
    - Cross-platform support (Windows/Linux)
    - MSYS2/MinGW-w64 compatibility
