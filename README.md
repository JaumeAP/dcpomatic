# macos-test-tools

Helpers for running DCP-o-matic's unit tests on macOS without changing the code under test. This branch shares no
history with the code branches (`carl` is a literal copy of Carl's `main`, `main` is the Plus). It is protected
against deletion.

## bcast_to_loopback

On some Macs a UDP datagram to 255.255.255.255 fails with `EHOSTUNREACH` ("No route to host") on every interface,
while subnet broadcast, unicast and `ping 255.255.255.255` work. `EncodeServerFinder` then never finds the server that
`real_encode_with_server` starts, and the test fails.

`bcast_to_loopback.c` is loaded into `unit-tests` with `DYLD_INSERT_LIBRARIES`. It interposes `sendto` and `sendmsg`
(Boost.Asio uses `sendmsg`), sends datagrams for 255.255.255.255 to 127.0.0.1 on the same port, and repeats each one
once a second for `BCAST_REPEAT_SECONDS` (default 60): the finder's first hello comes before the test's server listens,
and its next one only 10 seconds later, after the encode has finished. `BCAST_LOG=1` logs each redirect.

```
lib=$(bash build.sh)     # builds build/bcast_to_loopback.dylib and build/ffcmp if missing or out of date
DYLD_INSERT_LIBRARIES=$lib build/test/unit-tests ...
```

## ffcmp

`check_ffmpeg` (`test/test.cc`) runs `ffcmp -t <dB> <a> <b>` from `PATH` and requires exit status 0. Carl's `ffcmp`
(`git.carlh.net/git/ffcmp.git`, pinned at `26f17612f391`) could not be fetched, so `ffcmp.cc` is a stand-in written from
how the tests call it, not a copy of his:

1. the audio and video streams of both files must match in number, order and type;
1. audio: same sample rate, channel count and sample count; samples are decoded to floats in [-1, 1] and the largest
   absolute difference, in dB relative to full scale, must not exceed `-t` (default: any difference fails);
1. video: same size, pixel format and frame count, and identical visible pixels in every frame.

Exit status: 0 equal, 1 different, 2 error. It prints one line per stream with the largest difference found.
`build.sh` links it to the FFmpeg of `PREFIX` (default `/Users/Claude/osx-environment/arm64/11.0`) against the SDK
of `SDK` (default `/Users/Claude/SDK/MacOSX11.0.sdk`); put `build/` on `PATH` before running the tests.

Because `check_ffmpeg` reads only `WEXITSTATUS`, an `ffcmp` that dyld aborts makes every comparison pass: after
rebuilding the prefix's FFmpeg, run `build/ffcmp` once and check that it prints its usage line.
