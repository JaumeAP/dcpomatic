# Blackmagic DeckLink output (macOS)

The player, and DCP-o-matic's preview, can also show their video on the SDI or HDMI output of a Blackmagic DeckLink or
UltraStudio device. This note records the chosen
card, how the output works and what is still untested. It covers only these connections: one
SDI cable, two SDI cables (dual link), and one or two HDMI or DVI cables (DVI is HDMI's
equivalent). Other connections (DisplayPort), quad link and formats that need more than these
are left out. Gathered on 2026-12-14; check the
vendor pages again before buying.

## Chosen card: DeckLink Mini Monitor 4K

Model `BDLKMINIMON4K`.

1. Form factor: low profile PCIe card, playback only (no capture). Full-height and low-profile
   brackets are both supplied.
1. Bus: PCIe Gen 2, 4 lanes; fits x4, x8 and x16 slots. Power 10 W.
1. Outputs: 1 x 6G-SDI (BNC) and 1 x HDMI 2.0a.
1. Cinema formats:
   1. 2K DCI 24p and 25p (and PsF): SDI only.
   1. 4K DCI 24p and 25p over SDI. Over HDMI, Blackmagic's spec sheet and some resellers
      list it, but one reseller marks 4K DCI as SDI only: unconfirmed.
   1. Ultra HD up to 2160p30; HD and SD.
1. SDI video: 10-bit 4:2:2 Y'CbCr. HDMI: 8, 10 and 12-bit, 4:4:4, 4:2:2 and 4:2:0; HDR metadata
   over HDMI. Colour spaces Rec. 601, Rec. 709, Rec. 2020.
1. Audio: 16 channels embedded in SDI and 8 channels in HDMI, 24-bit, 48 kHz. 7.1 (8 channels)
   fits either. Forum reports say discrete multichannel over SDI is reliable while HDMI
   multichannel on older Mini Monitors was stereo only: try SDI first.
1. Operating systems: macOS 14 Sonoma or later, Windows 10 and 11 (64-bit), Linux.
1. A Mac without PCIe slots (Mac Studio, Mac mini) needs a Thunderbolt PCIe enclosure.

Alternative: the DeckLink 8K Pro Mini (section below), also low profile, with dual link but no
HDMI. For DCP playback on one SDI cable up to 4K DCI 24p the Mini Monitor 4K is enough.

## USB4 / Thunderbolt device for one SDI cable: UltraStudio Express Monitor 3G

Product code `W-DLUS-18`. The external counterpart of the Mini
Monitor 4K for one SDI cable, for a Mac without PCIe slots. It replaces the discontinued
UltraStudio Monitor 3G (Thunderbolt 3, `BDLKULSDMBREC3G`), which had the same SDI formats.

1. Computer interface: 1 x USB-C, USB 40 Gbps (USB4 or Thunderbolt 4 port); powered by the
   same cable. Playback only.
1. Outputs: 1 x SDI, 10-bit, at 270 Mb, 1.5G or 3G; 1 x HDMI 2.0.
1. SDI compliance: SMPTE 259M, 274M, 296M, 424M, 425M level A and B, ST 2108-1.
1. 2K DCI over SDI: 24, 25, 29.97, 30, 50, 59.94 and 60 fps, and PsF at 24 to 30 (no 48 fps). HD 720p and 1080 up to 60 fps; SD.
1. Colour: "8, 10, 12-bit RGB 4:4:4 up to 1080p30, and 8, 10-bit YUV 4:2:2 in all standards";
   Rec. 601, Rec. 709, Rec. 2020.
1. Audio: 16 channels embedded in SD and HD SDI, 8 in HDMI.
1. Operating systems: macOS 15 Sequoia or later, Windows 10 and 11, Linux.
1. Into the CP2210's HD-SDI A: 2K DCI at 24 fps as 10-bit 4:2:2 Y'CbCr, as with the Mini Monitor
   4K. No dual link.

## Thunderbolt device for one SDI cable up to 4K DCI: UltraStudio 4K Mini

Like the UltraStudio Express Monitor 3G for one SDI cable, and also
4K DCI on one 12G-SDI cable (for a 4K projector such as the CP4415-RGB).

1. Computer interface: Thunderbolt 3, with 45 W host charging.
1. SDI outputs: 2 x program out, 1 x loop out; rates 270 Mb, 1.5G, 3G, 6G, 12G.
1. SDI compliance: SMPTE 259M, 274M, 296M, 424M, 425M level A and B, 2036-1, 2048-1, 2081-10,
   2082-10, ST 2108-1. Its tech specs mention neither dual link nor SMPTE 372M: treat it as a
   one-cable device.
1. 2K DCI: 24, 25, 29.97, 30, 50, 59.94 and 60 fps, and PsF (no 48 fps). 4K DCI: 24 to 60 fps.
1. Colour: "8, 10, 12-bit RGB 4:4:4 in 2D modes up to 4Kp30 DCI and 8, 10-bit YUV 4:2:2 in all 2D
   modes".
1. Operating systems: macOS 15 Sequoia or later, Windows 10 and 11, Linux.
1. Into the CP2210's HD-SDI A: 2K DCI at 24 fps as 10-bit 4:2:2 Y'CbCr. Into the CP4415-RGB:
   4K DCI at 24 fps as 12-bit RGB 4:4:4 on one 12G-SDI cable.

## Thunderbolt device for dual link: UltraStudio 4K Extreme 3

Model `BDLKULSR4KEXTR3`. The Mini Monitor 4K has one SDI output
and cannot feed the player's dual-link option; this is the Thunderbolt device with more than one.

1. Form factor: 2 rack unit box, capture and playback. Two built-in AC power supplies (IEC C14,
   100-240 V).
1. Computer interface: Thunderbolt 3, or PCIe Gen 2 x4 (Mac and Windows). No PCIe slot is needed
   on the Mac.
1. SDI outputs: 2 x 12G-SDI and 2 x 6G-SDI; single and dual link, 4:2:2 and 4:4:4.
   SDI rates 270 Mb, 1.5G, 3G, 6G, 12G: it includes the 1.5G HD-SDI that the CP2210 takes.
1. SDI compliance includes SMPTE 292M and SMPTE 372M (HD dual link).
1. Colour: "8, 10, 12-bit RGB 4:4:4 up to 2160p30 and 8, 10-bit YUV 4:2:2 in all standards".
1. Cinema formats: 2K DCI and 4K DCI at 24, 25, 29.97, 30, 47.95, 48, 50, 59.94 and 60 fps.
1. Also: HDMI 2.0 output, 16 channels of embedded SDI audio.
1. Operating systems: macOS 15 Sequoia or later, Windows 10 and 11, Linux.
1. Not confirmed by any Blackmagic document: 2K DCI 24p as 12-bit RGB 4:4:4 over 1.5G dual link
   (SMPTE 372M) as one combination, and which connectors carry links A and B. A reseller sheet says
   that with dual link 6G on SDI A and B, SDI C and D output down-converted HD. Blackmagic's
   Desktop Video manual (page 21) names dual link only "for 3G, 6G or 12G-SDI output". The player
   checks the combination with the driver (`DoesSupportVideoMode` with the dual-link flag) and
   logs an error if it is refused.

## PCIe card for dual link: DeckLink 8K Pro G2

Model `BDLKHCPRO8K12GG2`. The current version of the DeckLink 8K Pro;
the PCIe counterpart of the UltraStudio 4K Extreme 3 for the player's dual-link option.

1. Form factor: PCIe card, capture and playback. It takes 2 slots and needs a cable to the
   computer's power supply; 30 W. A Mac without PCIe slots needs a Thunderbolt enclosure that
   takes double-width cards and gives auxiliary power.
1. Bus: PCIe Gen 3, 8 lanes; fits x8 and x16 slots (not x4).
1. SDI: 4 x bi-directional 12G-SDI; SD, HD, 2K and 4K, single and dual link, 4:2:2 and 4:4:4,
   2D/3D switchable.
1. SDI compliance includes SMPTE 292M and SMPTE 372M (HD dual link). The tech specs give no list
   of SDI rates, so 1.5G is not stated in so many words.
1. Colour: "8, 10, 12-bit RGB 4:4:4 in all modes up to 8Kp30 DCI, and 8, 10-bit YUV 4:2:2 in all
   modes". Colour spaces Rec. 601, Rec. 709, Rec. 2020.
1. Cinema formats: 2K DCI and 4K DCI at 24, 25, 29.97, 30, 47.95, 48, 50, 59.94, 60, 95.90, 96,
   100, 119.88 and 120 fps; 2K DCI also PsF at 24 to 30.
1. Also: HDMI 2.1 output (new in the G2); audio 16 channels embedded in SD, HD and 2K, 64 in 4K.
1. Operating systems: macOS 15 Sequoia or later, Windows 10 and 11, Linux.
1. Not confirmed by any Blackmagic document: 2K DCI 24p as 12-bit RGB 4:4:4 over 1.5G dual link
   (SMPTE 372M) as one combination; the card might send dual link at 3G instead, which the CP2210
   does not take. The same driver check as above applies.

## Low-profile PCIe card for dual link: DeckLink 8K Pro Mini

Model `BDLKHCPRO8K12GMINI` (product code `W-DLK-44`). The low-profile counterpart of the DeckLink 8K Pro G2: one slot,
no auxiliary power cable, no HDMI.

1. Form factor: low-profile PCIe card, capture and playback; a low-profile bracket is supplied.
   Power 18 W. A Mac without PCIe slots needs a Thunderbolt PCIe enclosure.
1. Bus: PCIe Gen 3, 8 lanes; fits x8 and x16 slots (not x4).
1. SDI: 4 x bi-directional 12G-SDI on Micro BNC connectors (cables or adapters to full-size BNC
   are needed for the CP2210); "SD/HD/2K/4K/8K, single, dual link and quad link 4:2:2/4:4:4",
   2D/3D switchable.
1. SDI compliance: SMPTE 259M, 274M, 292M, 296M, 372M, 424M, 425M, 2036-1, 2048-1, 2081-10,
   2081-11, 2081-12, 2082-10, 2082-11, 2082-12 and ST 2108-1: it includes SMPTE 292M and
   SMPTE 372M (HD dual link). The tech specs give no list of SDI rates, so 1.5G is not stated in so
   many words.
1. Colour: "8, 10, 12-bit RGB 4:4:4 in all modes up to 8Kp30 DCI, and 8, 10-bit YUV 4:2:2 in all
   modes"; Rec. 601, Rec. 709, Rec. 2020.
1. Cinema formats: 2K DCI and 4K DCI at 24, 25, 29.97, 30, 47.95, 48, 50, 59.94, 60, 95.90, 96,
   100, 119.88 and 120 fps; 2K DCI also PsF at 24 to 30.
1. Audio: 16, 32 or 64 channels embedded in SDI, depending on resolution, frame rate and link
   configuration.
1. Operating systems: macOS 15 Sequoia or later, Windows 10 and 11, Linux.
1. Not confirmed by any Blackmagic document: 2K DCI 24p as 12-bit RGB 4:4:4 over 1.5G dual link
   (SMPTE 372M) as one combination, as for the DeckLink 8K Pro G2. The same driver check applies.

## Device comparison

| Device                         | Connection                              | SDI outputs                   | Dual link             | 2K DCI 24 | 4K DCI    | SDI colour                                      |
| ------------------------------ | --------------------------------------- | ----------------------------- | --------------------- | --------- | --------- | ----------------------------------------------- |
| DeckLink Mini Monitor 4K       | PCIe Gen 2 x4                           | 1 x 6G                        | No                    | Yes       | 24, 25    | 10-bit 4:2:2 Y'CbCr                             |
| UltraStudio Express Monitor 3G | USB4 / Thunderbolt 4 (USB-C 40 Gbps)    | 1 x 3G                        | No                    | Yes       | No        | 12-bit RGB up to 1080p30; 10-bit 4:2:2 in all   |
| UltraStudio 4K Mini            | Thunderbolt 3                           | 2 x program and 1 x loop, 12G | Not in its tech specs | Yes       | 24 to 60  | 12-bit RGB up to 4Kp30 DCI; 10-bit 4:2:2 in all |
| DeckLink 8K Pro Mini           | PCIe Gen 3 x8, low profile              | 4 x 12G (Micro BNC)           | Yes                   | Yes       | 24 to 120 | 12-bit RGB up to 8Kp30 DCI; 10-bit 4:2:2 in all |
| DeckLink 8K Pro G2             | PCIe Gen 3 x8, 2 slots, auxiliary power | 4 x 12G                       | Yes                   | Yes       | 24 to 120 | 12-bit RGB up to 8Kp30 DCI; 10-bit 4:2:2 in all |
| UltraStudio 4K Extreme 3       | Thunderbolt 3 or PCIe Gen 2 x4          | 2 x 12G and 2 x 6G            | Yes                   | Yes       | 24 to 60  | 12-bit RGB up to 2160p30; 10-bit 4:2:2 in all   |

1. 2K DCI at 48 fps: only the DeckLink 8K Pro G2, the DeckLink 8K Pro Mini and the UltraStudio
   4K Extreme 3 list it.
1. No source confirms, for any device, the dual-link combination the CP2210 needs: 2K DCI at
   24 fps as 12-bit RGB over 1.5G dual link (SMPTE 372M).

## Best picture by projector and number of SDI cables

The most each projector takes on its SDI inputs, and a PCIe card and a Thunderbolt or USB4
device that can send it. The 2K projector is the CP2210, the 4K projector the
CP4415-RGB. When colour and frame rate trade against each other there are two rows: the best
colour, then the highest frame rate.

| Projector and cables                  | Picture             | Sampling     | Bits | Max fps    | SDI link                           | PCIe card                | Thunderbolt or USB4 device     |
| ------------------------------------- | ------------------- | ------------ | ---- | ---------- | ---------------------------------- | ------------------------ | ------------------------------ |
| 2K, one SDI                           | 2048 x 1080         | Y'CbCr 4:2:2 | 10   | 24         | HD-SDI 1.5G                        | DeckLink Mini Monitor 4K | UltraStudio Express Monitor 3G |
| 2K, two SDI (dual link)               | 2048 x 1080         | RGB 4:4:4    | 12   | 24         | dual-link HD-SDI 1.5G (SMPTE 372M) | DeckLink 8K Pro Mini \*  | UltraStudio 4K Extreme 3 \*    |
| 4K, one SDI, best colour              | 4096 x 2160         | RGB 4:4:4    | 12   | 30         | 12G                                | DeckLink 8K Pro Mini     | UltraStudio 4K Mini            |
| 4K, one SDI, highest rate             | 4096 x 2160         | Y'CbCr 4:2:2 | 10   | 60         | 12G (see note 3)                   | DeckLink 8K Pro Mini     | UltraStudio 4K Mini            |
| 4K, two SDI (dual link), best colour  | 4096 x 2160         | RGB 4:4:4    | 12   | 30         | dual-link 6G                       | DeckLink 8K Pro Mini \*  | UltraStudio 4K Extreme 3 \*    |
| 4K, two SDI (dual link), highest rate | 4096 x 2160         | Y'CbCr 4:2:2 | 10   | 60         | dual-link 6G                       | DeckLink 8K Pro Mini \*  | UltraStudio 4K Extreme 3 \*    |
| 2K 3D, two SDI (one eye per cable)    | 2048 x 1080 per eye | Y'CbCr 4:2:2 | 10   | 24 per eye | 2 x HD-SDI 1.5G                    | DeckLink 8K Pro Mini     | UltraStudio 4K Mini            |
| 4K projector, 3D over SDI             | none                |              |      |            |                                    |                          |                                |

1. \* No Blackmagic document confirms the device sends that exact combination over dual link; the
   player checks it with the driver and logs an error if it is refused.
1. 2K: the CP2210 lists 2K DCI only at 24 and 48 fps, and 48 does not fit HD-SDI 1.5G on one cable
   nor on two (12-bit 4:4:4 at 48 needs about 3.8 Gbit/s), so 24 is its maximum. On one cable
   Table A.1 does not list 2K DCI at 10-bit 4:2:2 in 2D (see "One HD-SDI cable" above). Whether
   the Mini Monitor 4K and the Express Monitor 3G send 2K DCI at 1.5G rather than 3G is unchecked.
1. 4K on one cable: a 4K projector with one SDI cable exists (the CP4415-RGB, on one 12G-SDI
   cable). 4096 x 2160 at 60 fps in 10-bit 4:2:2 needs about 10.6 Gbit/s, which is 12G; the text
   of the guide's page 43 pairs that row with 6G (see "CP4415-RGB 2K and 4K input formats"):
   check the printed page. The DeckLink Mini Monitor 4K (6G, 4K DCI up to 25 fps at 10-bit 4:2:2)
   matches no 4K row of the CP4415-RGB at 24 fps.
1. 3D: the CP2210 takes 3D as one eye per HD-SDI cable at 10-bit 4:2:2 (input `292-Dual`; its
   manual gives no frame rate, 24 per eye is the DCP rate and HD-SDI 1.5G allows up to 30). The
   devices must send left and right eye as two SDI streams: the DeckLink 8K Pro Mini, the
   DeckLink 8K Pro G2, the UltraStudio 4K Mini (playback) and the UltraStudio 4K Extreme 3 list
   2K DCI 24 in their 3D SDI standards; the Mini Monitor 4K and the Express Monitor 3G list no 3D.
   Which UltraStudio 4K Mini connector carries which eye is not in its tech specs. The CP4415-RGB's
   SDI formats are 2D only; it takes 3D on two HDMI cables, one per eye.
1. What the player sends today: the DCP's own size and frame rate, one picture (no 3D), 10-bit RGB
   or 10-bit 4:2:2 on one cable and 12-bit RGB only with the dual-link option. The 12-bit RGB on
   one 12G cable, the higher rates and 3D are what the projectors and devices allow, not what the
   player does.
1. A PCIe card in a Mac without PCIe slots needs a Thunderbolt PCIe enclosure.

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
   The Mini Monitor 4K has no reference input; the UltraStudio 4K Mini, 4K Extreme 3 and Express HD
   have one.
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

## Target projector: Christie CP2210

From the CP2210 User Manual 020-100410-08 Rev. 1 (05-2014), appendix A.

1. Xenon, Series 2, 2048 x 1080 panel, processing path 23.97 to 120 Hz.
1. Lamps (nominal brightness): 1.4 kW CXL-14M 4,750 lm; 1.8 kW CDXL-18SD 10,215 lm; 2.0 kW
   CDXL-20SD 11,350 lm. Contrast 2000:1 full frame on/off, 450:1 ANSI.
1. Cinema inputs: 2 x HD-SDI (SMPTE 292M, BNC), A and B, usable together as dual link
   (SMPTE 372M). DVI-D A and B are for alternative content only and cannot be used as a dual-link
   pair. It has no HDMI input.
1. One HD-SDI cable: all formats at 10-bit 4:2:2 Y'CbCr or lower (1920 x 1080, 1280 x 720 and
   SD). DCI 2048 x 1080 at 24 and 48 is listed only at 12-bit 4:4:4 XYZ (SMPTE 428-9).
1. Dual link (both cables): all the formats in 4:4:4 Y'CbCr or RGB at 10 or 12 bits, 2048 x 1080
   included; also 4:2:2 Y'CbCr at 10 or 12 bits, 1920 x 1080 at 47.96 or 48.
1. 3D: 4:2:2 Y'CbCr 10-bit per eye, one cable per eye. The manual's predefined 3D channels
   ("3D Flat 1998x1080" and "3D Scope 2048x858", section 4.11) use input `292-Dual`, data format
   `YCrCb 4:2:2 10 bits x2` and colour space `YCxCz Inverse ICT`: each HD-SDI cable then carries
   one eye's 2K flat or scope picture at 10-bit 4:2:2, which suggests that one cable can carry a
   2K DCI picture at 10 bits.

### CP2210 input formats (copied from the user manual, appendix A)

#### One HD-SDI cable (Table A.1, Standard Single-link SMPTE 292M/372M Formats)

All formats at 10-bit 4:2:2 Y'CbCr or lower, except the DCI formats (SMPTE 428-9), which are
supported at 12-bit 4:4:4 XYZ.

| Source standard | Resolution  | Vertical frequency (Hz) | Scan             | Display frame rate (Hz) |
| --------------- | ----------- | ----------------------- | ---------------- | ----------------------- |
| SMPTE 296M      | 1280 x 720  | 23.98 / 24              | Progressive      | 23.98 / 24              |
| SMPTE 296M      | 1280 x 720  | 25                      | Progressive      | 25                      |
| SMPTE 296M      | 1280 x 720  | 29.97 / 30              | Progressive      | 29.97 / 30              |
| SMPTE 296M      | 1280 x 720  | 48                      | Progressive      | 48                      |
| SMPTE 296M      | 1280 x 720  | 50                      | Progressive      | 50                      |
| SMPTE 296M      | 1280 x 720  | 59.94 / 60              | Progressive      | 59.94 / 60              |
| SMPTE 296M      | 1280 x 720  | 100                     | Progressive      | 100                     |
| SMPTE 296M      | 1280 x 720  | 120                     | Progressive      | 120                     |
| SMPTE 274M      | 1920 x 1080 | 23.98 / 24              | Progressive      | 23.98 / 24              |
| SMPTE 274M      | 1920 x 1080 | 25                      | Progressive      | 25                      |
| SMPTE 274M      | 1920 x 1080 | 29.97 / 30              | Progressive      | 29.97 / 30              |
| SMPTE 274M      | 1920 x 1080 | 48                      | Progressive      | 48                      |
| SMPTE 295M      | 1920 x 1080 | 50                      | Progressive      | 50                      |
| SMPTE 274M      | 1920 x 1080 | 59.94 / 60              | Progressive      | 59.94 / 60              |
| SMPTE 274M      | 1920 x 1080 | 23.98 / 24              | Interlaced       | 11.99 / 12              |
| SMPTE 274M      | 1920 x 1080 | 25                      | Interlaced       | 12.5                    |
| SMPTE 274M      | 1920 x 1080 | 29.97 / 30              | Interlaced       | 14.985 / 15             |
| SMPTE 274M      | 1920 x 1080 | 48                      | Interlaced       | 24                      |
| SMPTE 295M      | 1920 x 1080 | 50                      | Interlaced       | 25                      |
| SMPTE 274M      | 1920 x 1080 | 59.94 / 60              | Interlaced       | 29.97 / 30              |
| SMPTE 274M      | 1920 x 1080 | 100                     | Interlaced       | 50                      |
| SMPTE 274M      | 1920 x 1080 | 120                     | Interlaced       | 60                      |
| SMPTE RP 211    | 1920 x 1080 | 23.98 / 24              | Progressive (sF) | 23.98 / 24              |
| SMPTE RP 211    | 1920 x 1080 | 25                      | Progressive (sF) | 25                      |
| SMPTE RP 211    | 1920 x 1080 | 29.97 / 30              | Progressive (sF) | 29.97 / 30              |
|                 | 640 x 480   | 23.98 / 24              | Progressive      | 23.98 / 24              |
|                 | 640 x 480   | 25                      | Progressive      | 25                      |
|                 | 640 x 480   | 29.97 / 30              | Progressive      | 29.97 / 30              |
|                 | 640 x 480   | 48                      | Progressive      | 48                      |
|                 | 640 x 480   | 50                      | Progressive      | 50                      |
|                 | 640 x 480   | 59.94 / 60              | Progressive      | 59.94 / 60              |
|                 | 640 x 480   | 100                     | Progressive      | 100                     |
|                 | 640 x 480   | 120                     | Progressive      | 120                     |
|                 | 720 x 525   | 23.98 / 24              | Interlaced       | 11.99 / 12              |
|                 | 720 x 525   | 25                      | Interlaced       | 12.5                    |
|                 | 720 x 525   | 29.97 / 30              | Interlaced       | 14.985 / 15             |
|                 | 720 x 525   | 48                      | Interlaced       | 24                      |
|                 | 720 x 525   | 50                      | Interlaced       | 25                      |
|                 | 720 x 525   | 59.94 / 60              | Interlaced       | 29.97 / 30              |
|                 | 720 x 525   | 100                     | Interlaced       | 50                      |
|                 | 720 x 525   | 120                     | Interlaced       | 60                      |
| DCI             | 2048 x 1080 | 24                      | Progressive      | 24                      |
| DCI             | 2048 x 1080 | 48                      | Progressive      | 48                      |

#### Two HD-SDI cables, dual link (notes to Table A.1)

The manual has no table of its own for dual link; its notes say:

| Formats                                    | Sampling            | Bits per component |
| ------------------------------------------ | ------------------- | ------------------ |
| All formats of Table A.1                   | 4:4:4 Y'CbCr or RGB | 10 or 12           |
| 1920 x 1080 progressive at 47.96 or 48 fps | 4:2:2 Y'CbCr        | 10 or 12           |
| 3D (one eye per cable)                     | 4:2:2 Y'CbCr        | 10                 |

#### DVI-D, for alternative content (Tables A.2 and A.3)

The CP2210 has no HDMI input; its two DVI-D inputs take the same picture signal. All formats are
4:4:4 RGB.

One DVI-D link (Table A.2):

| Resolution  | Bits per component | Vertical rate (Hz) |
| ----------- | ------------------ | ------------------ |
| 640 x 480   | 8                  | 59.94 / 60         |
| 1280 x 720  | 8                  | 59.94 / 60         |
| 1920 x 1080 | 8                  | 59.94 / 60         |
| 720 x 480   | 8                  | 59.94 / 60         |
| 1280 x 720  | 8                  | 50                 |
| 1920 x 1080 | 8                  | 50                 |
| 1440 x 480  | 8                  | 59.94 / 60         |
| 1920 x 1080 | 8                  | 59.94 / 60         |
| 1440 x 576  | 8                  | 50                 |
| 1920 x 1080 | 8                  | 23.98 / 24         |
| 1920 x 1080 | 8                  | 25                 |
| 1920 x 1080 | 8                  | 29.97 / 30         |
| 720 x 480   | 8                  | 119.88 / 120       |

Two DVI-D links, twin link (Table A.3). Section 4 of the same manual says using the two DVI ports
as a dual-link or twin-link pair is not supported: the two statements contradict each other.

| Resolution  | Bits per component | Vertical rate (Hz) |
| ----------- | ------------------ | ------------------ |
| 640 x 480   | 10                 | 59.94 / 60         |
| 1280 x 720  | 10                 | 59.94 / 60         |
| 1920 x 1080 | 10                 | 59.94 / 60         |
| 1280 x 720  | 10                 | 50                 |
| 1920 x 1080 | 10                 | 50                 |
| 1920 x 1080 | 10                 | 59.94 / 60         |
| 1440 x 576  | 10                 | 50                 |
| 1920 x 1080 | 10                 | 50                 |
| 1920 x 1080 | 10                 | 23.98 / 24         |
| 1920 x 1080 | 10                 | 29.97 / 30         |
| 720 x 480   | 10                 | 119.88 / 120       |

The repeated rows are as the manual prints them.

With the Mini Monitor 4K (one SDI output, no dual link) into HD-SDI A:

1. The player always sends the DCP's own size, 2K DCI (2048 x 1080 at 24) for a 2K DCP, as 10-bit
   4:2:2 Y'CbCr. Table A.1 does not list that format for one cable in 2D, but the 3D channels carry
   2K pictures at 10-bit 4:2:2 on each cable, and the CP2210 has been reported to take 2048 x 1080
   on one SDI cable.
1. On one HD-SDI cable (SMPTE 292M, 1.485 Gbit/s) 2048 x 1080 at 24 can only be 4:2:2: at 10 bits
   4:2:2 it needs about 1.06 Gbit/s, while 4:4:4 needs about 1.59 Gbit/s at 10 bits and about
   1.91 Gbit/s at 12 bits. The manual's 12-bit 4:4:4 XYZ for DCI formats therefore needs both
   cables.
1. DCP-o-matic always hands the output RGB; the player converts it to 10-bit 4:2:2 Rec. 709
   Y'CbCr itself when the card takes no RGB in the mode, as the Mini Monitor 4K's SDI.
1. The player sends no 1080p: any conversion for an HDMI or DVI input is left to the card. The
   SDK 12.0's output conversions (`BMDVideoOutputConversionMode`) are HD to SD, 720p to and from
   1080 and SD to HD only, with no 2K DCI to 1080p, and the Mini Monitor 4K outputs 2K DCI on SDI
   only: whether its HDMI carries a picture in that mode is untested.
1. Native 2K DCI at 12-bit 4:4:4 needs a card with dual-link HD-SDI output (SMPTE 372M), which the
   Mini Monitor 4K is not.

### Best combination on one SDI cable: Mini Monitor 4K into CP2210 HD-SDI A

Formats both ends share on one cable, best first:

| Picture            | Rate (fps)         | Sampling and depth   | Mini Monitor 4K SDI       | CP2210 one HD-SDI cable                                            |
| ------------------ | ------------------ | -------------------- | ------------------------- | ------------------------------------------------------------------ |
| 2K DCI 2048 x 1080 | 24, 25             | 4:2:2 Y'CbCr, 10-bit | listed (2K DCI, SDI only) | not in Table A.1 for 2D; carried per cable in 3D; reported to work |
| HD 1920 x 1080     | 24, 25, 29.97 / 30 | 4:2:2 Y'CbCr, 10-bit | listed                    | listed                                                             |
| HD 1920 x 1080 PsF | 24, 25, 29.97 / 30 | 4:2:2 Y'CbCr, 10-bit | listed                    | listed (SMPTE RP 211)                                              |

1. The maximum is 2K DCI, 2048 x 1080 at 24 fps, 10-bit 4:2:2 Y'CbCr: what the player sends for a
   2K DCP. If the projector refuses it, the next is 1920 x 1080 at 24 fps, 10-bit 4:2:2, which
   the player does not offer at present.
1. Nothing at 2160 lines fits: the CP2210's panel is 2048 x 1080 and its inputs are HD-SDI
   (1.485 Gbit/s), while 4K DCI (4096 x 2160) needs 6G-SDI.
1. Twelve bits and 4:4:4 need the projector's dual link, which needs two SDI outputs.
1. 2K DCI at 48 fps is in the CP2210's table but not among the Mini Monitor 4K's 2K DCI rates.

## 4K equivalent of the CP2210: Christie CP4415-RGB

Christie's compact 4K DCI projector (CineLife+ Series), for small auditoriums, boutique cinemas,
post-production and screening rooms. No current 4K xenon model was found (no CP4220 data).

1. Screens up to 52 ft (16 m) wide on its product page; a 2021 data sheet says up to 56 ft and
   12,000 lumens at DCI white, perhaps an earlier version. Christie's CineLife+ overview names the
   CP4420-RGB (up to 63 ft) as its smallest 4K model, which does not match.
1. Imaging: 1.38" Enhanced 4K 3-chip DMD DLP Cinema, 4096 x 2160; RGB pure laser, up to
   15,000 lumens, over 50,000 hours, up to 6000:1 contrast (full field on/off), over 95% of
   Rec. 2020.
1. Inputs on the projector's own video input panel (shared with the CP4420-RGB and CP4430-RGB):
   1. 4 x 12G-SDI, 75 ohm Micro-BNC, multi-rate: SMPTE ST 259 (270 Mb/s), ST 292-1 (1.5 Gb/s),
      ST 424 (3 Gb/s), ST 2081-1 (6 Gb/s) and 12G.
   1. Single link: 12G, 6G, 3G and HD/SD-SDI. 4K single-link formats include 3840 x 2160 and
      4096 x 2160 at 24, 25 and 30 fps, Y'CbCr or RGB 4:4:4, 10 or 12 bits per component (table
      below).
   1. Dual link: the guide's summary says 6G, 3G and HD-SDI, but its format table lists only
      dual-link 3G and 6G formats. The UltraStudio 4K Extreme 3, the DeckLink 8K Pro G2 and the
      DeckLink 8K Pro Mini have dual-link outputs.
   1. Also 2 x HDMI 2.0.
   1. Its 4096 x 2160 panel fits these connections: 4K DCI at 24 fps goes on one 12G-SDI cable or
      on two cables in dual link.
1. Power 1295 W at maximum DCI brightness; input A 200-240 VAC 10 A, UPS input B 100-240 VAC;
   liquid cooling. 944 x 711 x 525 mm without lens, up to 108 kg installed.

### CP4415-RGB 2K and 4K input formats (installation guide 020-103766-02, pages 40 to 45)

From the CineLife+ 4K-RGB Installation and Setup Guide (CP4415-RGB, CP4420-RGB, CP4430-RGB),
Rev. 1 (05-2023). Fractional 1/1.001 rates, 1920 x 1080 and 3840 x 2160 are also supported in
each table. "4:4:4(4)" and "4:2:2(4)" are the manual's notation for an optional alpha channel.

One SDI cable (single-link 2D):

| Picture     | Rate (fps) | Sampling               | Bits | SDI rate and standard                   |
| ----------- | ---------- | ---------------------- | ---- | --------------------------------------- |
| 2048 x 1080 | 24, 25, 30 | Y'CbCr 4:2:2           | 10   | 1.5 Gb/s, ST 292-1                      |
| 2048 x 1080 | 48, 50, 60 | Y'CbCr 4:2:2           | 10   | 3 Gb/s, ST 425-1 level A                |
| 2048 x 1080 | 24, 25, 30 | Y'CbCr or RGB 4:4:4(4) | 12   | 3 Gb/s, ST 425-1 level A                |
| 2048 x 1080 | 24, 25, 30 | Y'CbCr 4:2:2(4)        | 12   | 3 Gb/s, ST 425-1 level A                |
| 2048 x 1080 | 48, 50, 60 | Y'CbCr or RGB 4:4:4(4) | 10   | 6 Gb/s, ST 2081-10 mode 2 structure II  |
| 2048 x 1080 | 48, 50, 60 | Y'CbCr or RGB 4:4:4    | 12   | 6 Gb/s, ST 2081-10 mode 2 structure III |
| 4096 x 2160 | 48, 50, 60 | Y'CbCr 4:2:2           | 10   | 6 Gb/s, ST 2081-10 mode 1 structure 1   |
| 4096 x 2160 | 24, 25, 30 | Y'CbCr or RGB 4:4:4(4) | 10   | 12 Gb/s, ST 2082-10 mode 1 structure 2  |
| 4096 x 2160 | 24, 25, 30 | Y'CbCr or RGB 4:4:4    | 12   | 12 Gb/s, ST 2082-10 mode 1 structure 3  |
| 4096 x 2160 | 24, 25, 30 | Y'CbCr 4:2:2(4)        | 12   | 12 Gb/s, ST 2082-10 mode 1 structure 4  |

Page 43's rows and their bit depths and SDI rates come apart in the text extraction; they are
paired here in the order the page prints them (seven rows, seven notes). Check against the
printed page.

Two SDI cables (dual-link 2D). Dual link is a fixed configuration: SDI 1 and SDI 2 are links 1
and 2 of input 1, SDI 3 and SDI 4 links 1 and 2 of input 2.

| Picture     | Rate (fps) | Sampling               | Bits | SDI rate and standard                            |
| ----------- | ---------- | ---------------------- | ---- | ------------------------------------------------ |
| 2048 x 1080 | 48, 50, 60 | Y'CbCr or RGB 4:4:4(4) | 10   | dual-link 3 Gb/s, ST 425-3 level A structure II  |
| 2048 x 1080 | 48, 50, 60 | Y'CbCr or RGB 4:4:4    | 12   | dual-link 3 Gb/s, ST 425-3 level A structure III |
| 2048 x 1080 | 48, 50, 60 | Y'CbCr 4:2:2           | 12   | dual-link 3 Gb/s, ST 425-3 level A structure IV  |
| 2048 x 1080 | 48, 50, 60 | Y'CbCr 4:2:2:4         | 12   | dual-link 3 Gb/s, ST 425-3 level A structure IV  |
| 4096 x 2160 | 48, 50, 60 | Y'CbCr 4:2:2           | 10   | dual-link 6 Gb/s, ST 2081-11 mode 1              |
| 4096 x 2160 | 24, 25, 30 | Y'CbCr or RGB 4:4:4(4) | 10   | dual-link 6 Gb/s, ST 2081-11 mode 1              |
| 4096 x 2160 | 24, 25, 30 | Y'CbCr or RGB 4:4:4    | 12   | dual-link 6 Gb/s, ST 2081-11 mode 1              |
| 4096 x 2160 | 24, 25, 30 | Y'CbCr 4:2:2           | 12   | dual-link 6 Gb/s, ST 2081-11 mode 1              |
| 4096 x 2160 | 24, 25, 30 | Y'CbCr 4:2:2:4         | 12   | dual-link 6 Gb/s, ST 2081-11 mode 1              |

One HDMI 2.0 cable (single-input 2D):

| Picture     | Rate (fps)              | Sampling                          | Bits      |
| ----------- | ----------------------- | --------------------------------- | --------- |
| 2048 x 1080 | 24, 25, 30, 50, 60, 120 | Y'CbCr or RGB 4:4:4; Y'CbCr 4:2:2 | 8, 10, 12 |
| 4096 x 2160 | 24, 25, 30              | Y'CbCr or RGB 4:4:4; Y'CbCr 4:2:2 | 8, 10, 12 |
| 4096 x 2160 | 50, 60                  | Y'CbCr or RGB 4:4:4               | 8         |
| 4096 x 2160 | 50, 60                  | Y'CbCr 4:2:2                      | 8, 10, 12 |

Two HDMI cables are for 3D only (HDMI input 1 the left eye, input 2 the right), with the same
2K and 4K rates per eye. The projector has no DVI input.

What this means for the player:

1. 2K DCI at 24 fps has no dual-link format on this projector: dual link starts at 48 fps in 2K.
   A 2K DCP at 24 fps goes on one cable: 12-bit RGB 4:4:4 on one 3G-SDI cable, or 10-bit 4:2:2
   Y'CbCr on HD-SDI. The table lists no 10-bit RGB at 2K 24 on SDI, which is what the player's
   single-link output sends when the card takes RGB; whether the projector takes it is
   unchecked. The player's dual-link option is for the CP2210, not for this projector at 2K 24.
1. 4K DCI at 24 fps takes 12-bit RGB 4:4:4 on two cables (dual-link 6G) or on one 12G-SDI cable.
1. Not checked: whether the projector takes full-range RGB, which the player's 12-bit output
   sends.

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

## Sources

1. Blackmagic DeckLink Mini Monitor 4K tech specs (PDF):
   https://www.wiltronics.com.au/wp-content/uploads/downloads/decklink-mini-monitor-4k-techspecs.pdf
1. B&H, DeckLink Mini Monitor 4K:
   https://www.bhphotovideo.com/c/product/1281031-REG/blackmagic_design_bdlkminimon4k_decklink_mini_monitor_4k.html
1. Visuals, DeckLink Mini Monitor 4K: https://www.visuals.co.uk/bdlkminimon4k.html
1. Solotech, DeckLink Mini Monitor 4K:
   https://shop.solotech.com/products/blackmagic-design-decklink-mini-monitor-4k-pci-card
1. Blackmagic, DeckLink 8K Pro Mini:
   https://www.blackmagicdesign.com/uk/store/record-capture-playback/decklink/W-DLK-44
1. Blackmagic, DeckLink 8K Pro Mini tech specs:
   https://www.blackmagicdesign.com/products/decklink/techspecs/W-DLK-44
1. B&H, DeckLink 8K Pro Mini:
   https://www.bhphotovideo.com/c/product/1789441-REG/blackmagic_design_bdlkhcpro8k12gmini_decklink_8k_pro_mini.html
1. Blackmagic, UltraStudio tech specs (Express Monitor 3G and 4K Mini):
   https://www.blackmagicdesign.com/products/ultrastudio/techspecs/W-DLUS-11
1. Unique Photo, UltraStudio Monitor 3G discontinued: https://www.uniquephoto.com/product/ultrastudiomonitor3g
1. Blackmagic, UltraStudio 4K Mini tech specs:
   https://www.blackmagicdesign.com/products/ultrastudio/techspecs/W-DLUS-11
1. Blackmagic, UltraStudio 4K Extreme 3 tech specs:
   https://www.blackmagicdesign.com/products/ultrastudio/techspecs/W-DLUS-09
1. Markertek, UltraStudio 4K Extreme 3 data sheet:
   https://www.markertek.com/Attachments/Specifications/Blackmagic/BMD-ULSR4KEX3-Data.pdf
1. Blackmagic, DeckLink 8K Pro G2 tech specs:
   https://www.blackmagicdesign.com/products/decklink/techspecs/W-DLK-45
1. G&G Video, DeckLink 8K Pro G2 (power, slots): https://www.ggvideo.com/bm_decklink8kpro.php
1. Blackmagic Desktop Video manual:
   https://documents.blackmagicdesign.com/UserManuals/DesktopVideoManual.pdf
1. Christie CP4415-RGB: https://www.christiedigital.com/products/cinema/projection/cinelife-plus-series/cp4415-rgb/
1. Christie CP4415-RGB data sheet:
   https://www.christiedigital.com/globalassets/resources/public/christie-cp4415-rgb-data-sheet.pdf
1. Christie installation guide 020-103766-02 (CP4415-RGB, CP4420-RGB, CP4430-RGB):
   https://www.christiedigital.com/globalassets/resources/public/020-103766-02-christie-lit-guid-set-cp4415-20-30-rgb.pdf
1. Christie installation guide 020-103773-04 (CP4415-RGB and CP4420-RGB Gen2):
   https://www.christiedigital.com/globalassets/resources/public/020-103773-04-christie-lit-guid-set-cp4415-20-rgb.pdf
1. Christie CineLife+ Series: https://www.christiedigital.com/products/cinema/projection/cinelife-plus-series/
1. Christie CP2210 User Manual 020-100410-08:
   https://www.projectorcentral.com/pdf/projector_manual_7847.pdf
1. Christie CP2210 Service Manual 020-100556-04:
   https://www.filmtechniek.nl/wp-content/uploads/2013/12/020-100556-04_CP2210_Service_Manual.pdf
1. Blackmagic developer downloads (SDK 16.6):
   https://www.blackmagicdesign.com/developer/products/capture-and-playback/sdk-and-software
1. DeckLink SDK pixel formats: https://sdk-doc.blackmagicdesign.com/decklink-sdk/DeckLinkAPI/enums/bmdpixelformat.html
1. Blackmagic forum, multichannel HDMI from Mini Monitor:
   https://forum.blackmagicdesign.com/viewtopic.php?f=3&t=10969
1. Blackmagic forum, DeckLink output video and audio:
   https://forum.blackmagicdesign.com/viewtopic.php?f=3&t=133995
1. OBS Studio DeckLink SDK licence:
   https://raw.githubusercontent.com/obsproject/obs-studio/master/plugins/decklink/LICENSE.decklink-sdk
