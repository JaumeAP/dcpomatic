/*
    Copyright (C) 2026 Jaume AP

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


/** @file  src/extensions/decklink/decklink_extension.cc
 *  @brief Player extension that also shows the player's video on a Blackmagic DeckLink device (see DeckLinkOutput).
 */


#include "decklink_output.h"
#include "lib/config.h"
#include "lib/player_extension.h"
#include "wx/check_box.h"
#include "wx/film_viewer.h"
#include "wx/preferences_page.h"
#include "wx/wx_util.h"
#include <dcp/warnings.h>
LIBDCP_DISABLE_WARNINGS
#include <wx/gbsizer.h>
#include <wx/wx.h>
LIBDCP_ENABLE_WARNINGS
#include <boost/bind/bind.hpp>
#include <boost/config.hpp>
#include <algorithm>


using std::make_unique;
using std::string;
using std::unique_ptr;
using boost::optional;
using namespace dcpomatic;


static char const* const extension_name = "decklink";


static optional<string>
configured_device()
{
	return Config::instance()->player_extension_setting(extension_name, "device");
}


static bool
configured_dual_link()
{
	return Config::instance()->player_extension_setting(extension_name, "dual-link") == string("1");
}


class DeckLinkPage : public preferences::Page
{
public:
	DeckLinkPage(wxSize panel_size, int border)
		: Page(panel_size, border)
	{}

	wxString GetName() const override
	{
		return _("Blackmagic");
	}

#ifdef DCPOMATIC_OSX
	wxBitmap GetLargeIcon() const override
	{
		return wxBitmap(icon_path("tms"), wxBITMAP_TYPE_PNG);
	}
#endif

private:
	void setup() override
	{
		auto table = new wxGridBagSizer(DCPOMATIC_SIZER_X_GAP, DCPOMATIC_SIZER_Y_GAP);
		_panel->GetSizer()->Add(table, 1, wxALL | wxEXPAND, _border);

		add_label_to_sizer(table, _panel, _("Also show video on Blackmagic device"), true, wxGBPosition(0, 0));
		_device = new wxChoice(_panel, wxID_ANY);
		table->Add(_device, wxGBPosition(0, 1));

		_dual_link = new CheckBox(_panel, _("Dual-link SDI output (12-bit RGB on two cables)"));
		table->Add(_dual_link, wxGBPosition(1, 1));

		_device->Bind(wxEVT_CHOICE, boost::bind(&DeckLinkPage::device_changed, this));
		_dual_link->bind(&DeckLinkPage::dual_link_changed, this);
	}

	void config_changed() override
	{
		_device->Clear();
		_device->Append(_("None"));
		auto devices = DeckLinkOutput::devices();
		auto const device = configured_device();
		/* Keep a configured device that is not connected now, so that it is not forgotten */
		if (device && std::find(devices.begin(), devices.end(), *device) == devices.end()) {
			devices.push_back(*device);
		}
		for (auto const& name: devices) {
			_device->Append(std_to_wx(name));
		}
		_device->SetSelection(0);
		if (device) {
			_device->SetSelection(std::find(devices.begin(), devices.end(), *device) - devices.begin() + 1);
		}
		checked_set(_dual_link, configured_dual_link());
		_dual_link->Enable(_device->GetSelection() > 0);
	}

	void device_changed()
	{
		auto const selection = _device->GetSelection();
		Config::instance()->set_player_extension_setting(
			extension_name, "device", selection > 0 ? optional<string>(wx_to_std(_device->GetString(selection))) : optional<string>()
			);
		_dual_link->Enable(selection > 0);
	}

	void dual_link_changed()
	{
		Config::instance()->set_player_extension_setting(
			extension_name, "dual-link", _dual_link->get() ? optional<string>("1") : optional<string>()
			);
	}

	wxChoice* _device = nullptr;
	CheckBox* _dual_link = nullptr;
};


class DeckLinkExtension : public PlayerExtension
{
public:
	string name() const override
	{
		return extension_name;
	}

	void start(wxWindow* parent, FilmViewer& viewer) override
	{
		_parent = parent;
		_viewer = &viewer;
		_image_changed = viewer.ImageChanged.connect(boost::bind(&DeckLinkExtension::update, this));
		setup();
	}

	void config_changed() override
	{
		if (configured_device() != _device || configured_dual_link() != _dual_link) {
			setup();
		}
	}

	wxPreferencesPage* preferences_page(wxSize const& panel_size, int border) override
	{
		return new DeckLinkPage(panel_size, border);
	}

private:
	void setup()
	{
		_output.reset();

		_device = configured_device();
		_dual_link = configured_dual_link();
		if (!_device) {
			return;
		}

		try {
			_output = make_unique<DeckLinkOutput>(*_device, _dual_link);
		} catch (std::exception& e) {
			error_dialog(_parent, wxString::Format(_("Could not show video on the Blackmagic device %s."), std_to_wx(*_device)), std_to_wx(e.what()));
			return;
		}

		update();
	}

	/** Show the frame that the viewer is showing on the Blackmagic device too, if there is one */
	void update()
	{
		auto film = _viewer->film();
		if (_output && film) {
			if (auto image = _viewer->last_image()) {
				_output->show(image, film);
			}
		}
	}

	wxWindow* _parent = nullptr;
	FilmViewer* _viewer = nullptr;
	unique_ptr<DeckLinkOutput> _output;
	/** The device _output was set up for */
	optional<string> _device;
	/** Whether _output was set up for dual link */
	bool _dual_link = false;
	boost::signals2::scoped_connection _image_changed;
};


extern "C" BOOST_SYMBOL_EXPORT PlayerExtension*
dcpomatic_player_extension_create()
{
	return new DeckLinkExtension();
}
