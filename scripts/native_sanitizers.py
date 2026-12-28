"""PlatformIO pre-script: sanitiser flags for [env:native_asan].

Linux and macOS get AddressSanitizer and UndefinedBehaviorSanitizer, with
recovery off so the first finding fails the test run. MinGW on Windows ships
neither runtime, so there the build uses UBSan in trap mode, which needs no
runtime library: undefined behaviour still stops the test, but out-of-bounds
access is only caught on Linux (CI).
"""

import sys

Import("env")  # noqa: F821  (injected by PlatformIO/SCons)

if sys.platform.startswith("win"):
    flags = ["-fsanitize=undefined", "-fsanitize-undefined-trap-on-error"]
else:
    flags = [
        "-fsanitize=address,undefined",
        "-fno-sanitize-recover=all",
        "-fno-omit-frame-pointer",
    ]

env.Append(CCFLAGS=flags, LINKFLAGS=flags)  # noqa: F821
