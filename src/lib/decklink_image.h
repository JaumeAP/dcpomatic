/*
    Copyright (C) 2026 Jaume Puig

    This file is part of DCP-o-matic.

    DCP-o-matic is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    DCP-o-matic is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with DCP-o-matic.  If not, see <http://www.gnu.org/licenses/>.

*/


#ifndef DCPOMATIC_DECKLINK_IMAGE_H
#define DCPOMATIC_DECKLINK_IMAGE_H


#include <memory>


class Image;
class PlayerVideo;


/** @return the RGB48LE image of a frame, as a Blackmagic device should show it, or nullptr for no frame.
 *  If right_eye is given, video is the left eye and the result is a red/cyan anaglyph of the two.
 */
std::shared_ptr<const Image> decklink_image(std::shared_ptr<const PlayerVideo> video, std::shared_ptr<const PlayerVideo> right_eye = {});


#endif
