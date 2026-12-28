# Deferred review findings

The next change of a file fixes its findings.

1. `src/wx/decklink_output.cc`: the output is restarted when the frame size changes even if the chosen mode does not.
2. `src/wx/decklink_output.cc`: the pixel format is handled in `set_mode` and in two switches in `display`; use one description per format.
3. `src/wx/decklink_output.cc`: COM interfaces are released by hand; use a `unique_ptr` with a `Release` deleter.
4. `src/wx/decklink_output.h`: `Frame` uses a frame rate of 0 to keep the mode, and the result of `set_mode` is ignored.
5. `src/lib/decklink_frame.cc`: the three `pack_*` functions repeat the same checks, offsets and reads.
6. `test/decklink_frame_test.cc`: `red_word` repeats the read in `word`.
7. `src/lib/decklink_frame.cc`: the v210 chroma scaling can be written with one factor.
8. `doc/blackmagic_decklink.md` (whole file): much of it is hardware research which does not belong with the source.
