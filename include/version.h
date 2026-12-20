#pragma once
// Release version; CI appends the git describe string via -DFW_BUILD.
#define FW_VERSION "0.1.0"
#ifndef FW_BUILD
#define FW_BUILD "dev"
#endif
