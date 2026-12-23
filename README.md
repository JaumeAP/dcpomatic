DCP-o-matic is a program to generate DCPs (digital cinema packages).

Please see [dcpomatic.com](https://dcpomatic.com/) for details.

## This is the Plus

This repository is Carl Hetherington's DCP-o-matic with some improvements that Carl has not added to his own
repository yet. All but the last one have been sent to him as pull requests; the open ones are waiting for him. When Carl takes one, it
stops being an improvement here and is simply part of his code.

- `carl` is Carl's code exactly as it is now, with nothing of ours added.
- `main` is `carl` plus the improvements below.

The improvements, in plain words. All the links are pull requests to Carl.

Subtitles, DKDMs, Atmos, channels and listening to HI, VI and Atmos:

1. [#61](https://github.com/cth103/dcpomatic/pull/61): stops DKDMs that another DCP-o-matic program deleted from
   coming back (now part of [#110](https://github.com/cth103/dcpomatic/pull/110)).
2. [#62](https://github.com/cth103/dcpomatic/pull/62): adds an empty open subtitle track whenever there are closed
   captions, so that some servers do not show the closed captions on the screen. Its empty text starts 4 seconds
   into the first reel, as Bv2.1 asks.
3. [#70](https://github.com/cth103/dcpomatic/pull/70): Carl has taken this one (a 7.1 sound file goes to the right
   speakers, including the rear ones, and the project gets 12 channels) in his own way, so the Plus now uses his
   code for it.
4. [#72](https://github.com/cth103/dcpomatic/pull/72): warns about 6 and 8 channel files whose layout is not one
   that cinemas use (now part of [#108](https://github.com/cth103/dcpomatic/pull/108)).
5. [#97](https://github.com/cth103/dcpomatic/pull/97): `View -> Audio` in the player and the main window lets you
   listen to the HI or VI track on its own, to check that it is the right one and in sync. Each choice is only
   enabled when the film really has that track (now part of [#108](https://github.com/cth103/dcpomatic/pull/108)).
   [#115](https://github.com/cth103/dcpomatic/pull/115) adds the Atmos reference signal to the same menu.
6. [#99](https://github.com/cth103/dcpomatic/pull/99): a VF that refers to its OV's closed captions no longer writes
   them twice (which made an invalid DCP), and so also gets its own empty open subtitle track.

Sound MXF files added on their own (Carl has taken the first two parts as `AudioMXFContent`):

7. [#75](https://github.com/cth103/dcpomatic/pull/75): only the channels that have sound are mapped (now part of
   [#108](https://github.com/cth103/dcpomatic/pull/108)).

DCDM export and import (a master for archive or grading, nine pull requests):

8. [#87](https://github.com/cth103/dcpomatic/pull/87): content remembers the codec and pixel format of its source.
9. [#88](https://github.com/cth103/dcpomatic/pull/88): a writer for mono 24-bit WAV files.
10. [#89](https://github.com/cth103/dcpomatic/pull/89): a writer for 12-bit XYZ DPX images.
11. [#90](https://github.com/cth103/dcpomatic/pull/90): checks that the sources are good enough for a master.
12. [#91](https://github.com/cth103/dcpomatic/pull/91): works out the 5.1 or 7.1 audio layout of a master.
13. [#92](https://github.com/cth103/dcpomatic/pull/92): a lossless JPEG 2000 writer for the pictures.
14. [#94](https://github.com/cth103/dcpomatic/pull/94): `dcpomatic2_cli --export-format dcdm` and `dcdm-dpx`.
15. [#95](https://github.com/cth103/dcpomatic/pull/95): `Jobs -> Export DCDM...` in the program.
16. [#105](https://github.com/cth103/dcpomatic/pull/105): adding the folder of an exported DCDM (`Add folder...` or
    `dcpomatic2_create`) sets up the film to make a DCP of it again: every reel in its place, each sound file on its
    channel, Atmos, closed captions in their track, and the pictures re-encoded.

All nine were put together in [#106](https://github.com/cth103/dcpomatic/pull/106), which is open. The Plus also has what
#106 added to them: corrections to follow the SMPTE standards, an 8 second head leader with sync pops (skipped on import),
Broadcast Wave sound files, a verifier (`--verify-dcdm`, and the same check in DCP-o-matic Verifier) and an auxiliary folder for other versions of the same picture.

Sign language video (the interpreter video carried on sound channel 15):

17. [#100](https://github.com/cth103/dcpomatic/pull/100): the sign language video language can only be set when the
    film has channel 15, so a DCP never declares sign language video that it does not carry.
18. [#101](https://github.com/cth103/dcpomatic/pull/101): a mapped channel 15 gets its SLVS label in the sound file,
    as Bv2.1 asks. It needs the libdcp change [libdcp#18](https://github.com/cth103/libdcp/pull/18).

KDMs from the command line, and Atmos from another DCP:

19. [#111](https://github.com/cth103/dcpomatic/pull/111): `dcpomatic2_kdm_cli` downloads projector and server
    certificates from their makers, and adds, lists, changes and removes cinemas and screens. In the Plus it
    never shows the maker's user name and password in an error.
20. [#96](https://github.com/cth103/dcpomatic/pull/96): the Atmos sound of a DCP added to a film is copied as it is,
    like its picture, sound and text, when the film is set to copy existing assets, neither DCP is encrypted and the
    Atmos is as long as the reel.

A fix not yet sent to Carl:

21. A file that is examined again while it is already in a film (after adding a KDM, choosing a CPL or when it has
    changed) gets its default channel mapping back, and a still its default length, instead of silence and one frame.
    Changes made by hand to either are lost.
