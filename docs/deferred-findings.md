# Deferred review findings

The next change of a file fixes its findings.

1. `doc/blackmagic_decklink.md` (whole file): much of it is hardware research which does not belong with the source.
2. `src/wx/decklink_output.cc`: with 3D shown as anaglyph, a crop change while paused does not reach
   the picture on the device until the viewer moves.
