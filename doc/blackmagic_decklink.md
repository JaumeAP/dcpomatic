# Blackmagic DeckLink output (macOS)

The player, and DCP-o-matic's preview, can also show their video on the SDI or HDMI output of a
Blackmagic DeckLink or UltraStudio device: one SDI cable, two SDI cables (dual link) or HDMI.
This note records how to set it up, how it works and what is still untested.

## Software needed on the Mac

1. Blackmagic Desktop Video (driver), from the Blackmagic support site. It installs
   `/Library/Frameworks/DeckLinkAPI.framework`, which the player loads at run time, and a CoreAudio
   device named "Blackmagic Audio" with 16 output channels.
1. Nothing of Blackmagic's is linked into DCP-o-matic. Without the driver the device list in the
   preferences holds only "None" and the player works as before.

## Setting up the player

1. The output is built into the player and into DCP-o-matic itself (its preview), on macOS only.
   Both use the same setting, and only one of them can use the card at a time.
1. Preferences > Blackmagic > "Also show video on Blackmagic device": choose the card. The setting
   is saved in `config.xml` as `PlayerDeckLinkOutput`.
1. Only for a card with two SDI outputs that can be linked (not the Mini Monitor 4K, which has
   one): tick "Dual-link SDI output (12-bit RGB on two cables)" below it, saved as
   `PlayerDeckLinkDualLink`. Connect the card's link A and B outputs to the projector's two
   HD-SDI inputs and set the projector to dual link.
1. Preferences > Sound: choose "Blackmagic Audio" as the output and map the DCP's channels to
   the card's channels, so that the audio (7.1 included) is embedded in the SDI or HDMI signal.
1. Preferences > Blackmagic > "Picture delay after the sound (ms)": raise it if the picture is
   ahead of the sound on the screen, lower it (to negative values) if it is behind. It applies while
   playing.
1. "RGB 4:4:4 on a single SDI link" asks the device for 4:4:4 (grey if it cannot). Dual link always
   uses it.
1. "Write the timecode on the picture" draws hours, minutes, seconds and frames at the bottom of the
   device's picture. It is never written into a file.
1. "Show 3D films for red/cyan glasses" shows both eyes of a 3D film as an anaglyph (red from the
   left eye, green and blue from the right), with altered colours. Without it one eye is shown, in
   2D with its own colours: the eye chosen in the View menu.

## Synchronisation

1. While playing, frames are decoded in advance in several threads, at full size, and scheduled on
   the device's clock. The clock is started to match the sound and restarted if it drifts from it
   by more than one frame. With the player's sound off the picture just follows the viewer.
1. The device's clock and the sound card's run independently unless both are locked to one
   generator: word clock to the sound card and a tri-level or black burst reference to the device.
   Only a device whose tech specs list a sync or reference input (tri-sync or black burst) can be
   locked: the DeckLink Studio 4K has one, the Mini Monitor 4K does not.
1. The device does not take word clock or timecode, and the player does not follow timecode from
   another program.

## How the output works

1. `src/wx/viewer_decklink_output.{h,cc}` (`ViewerDeckLinkOutput`) connects the output to a viewer; `PlayerFrame` and
   `DOMFrame` create it. `src/wx/decklink_preferences_page.{h,cc}` is its preferences page.
1. `src/wx/decklink_output.{h,cc}` (`DeckLinkOutput`) takes each frame the viewer shows, makes it
   again at the DCP's size on its own thread and shows it at once when not playing; while playing
   the frames are made by `DeckLinkQueue` (`src/lib/decklink_queue.{h,cc}`) and scheduled.
   `src/lib/decklink_image.{h,cc}` makes each picture. Up to 600 MB of frames are made in advance.
1. The mode is the smallest one the card offers that holds the DCP's frame at exactly its frame
   rate (`choose_decklink_mode` in `src/lib/decklink_frame.cc`): 2K DCI for 2K DCPs, 4K DCI for 4K
   DCPs. Flat and scope frames are centred with black around them.
1. Pixel format: 10-bit RGB (`r210`, video levels 64 to 940) when the card accepts it, otherwise
   10-bit 4:2:2 Y'CbCr (`v210`, Rec. 709, video levels) as the Mini Monitor 4K's SDI needs.
1. Dual link: the card's SDI output is set to dual link (`bmdDeckLinkConfigSDIOutputLinkConfiguration`;
   the player refuses to start the output if the card cannot) and frames are 12-bit RGB (`R12L`,
   full range 0 to 4095, 8 pixels in 36 bytes), the format the SDK names for dual link. When the
   option is off the card is set back to one link. The picture is the player's RGB, not the
   DCP's X'Y'Z': the CP2210's 12-bit 4:4:4 X'Y'Z' input is not used.
1. SDK: the macOS include files of the DeckLink SDK 12.0 (Boost Software License 1.0), from OBS
   Studio commit `79dd0214a86e`, in `src/wx/decklink-sdk/`. Blackmagic's current SDK is 16.6;
   its download needs a Blackmagic registration.
1. Tests: `choose_decklink_mode_test`, `r210_row_bytes_test`, `pack_r210_test`,
   `v210_row_bytes_test`, `pack_v210_test`, `r12l_row_bytes_test` and `pack_r12l_test` in
   `test/decklink_frame_test.cc`. Their expected values come from the SDK's mode table and pixel
   format layouts (for `R12L`, SMPTE 268 DPX Annex C method C4, as the SDK describes it) and from
   Rec. ITU-R BT.709. `decklink_queue_test` and `decklink_image_test` are in
   `test/decklink_queue_test.cc`.

## Not yet tested

1. Nothing has run with a real device: no card was available when this was written.
1. Whether the Mini Monitor 4K accepts 10-bit RGB in 2K and 4K DCI (otherwise the Y'CbCr path is
   used).
1. 4K DCI over the HDMI output.
1. The delay between sound and picture, and how often the output has to be restarted.
1. The channel order of "Blackmagic Audio" on SDI and HDMI with a 7.1 DCP.
1. Whether the CP2210 accepts 2K DCI as 10-bit 4:2:2 Y'CbCr on one HD-SDI input.
1. Dual link: the `R12L` packing against a real card, which cards accept 12-bit RGB on dual link
   in 2K DCI, and whether the CP2210 takes full-range 12-bit RGB 4:4:4 on its two inputs.
