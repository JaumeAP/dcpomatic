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


#include "check_box.h"
#include "decklink_output.h"
#include "decklink_preferences_page.h"
#include "preferences_page.h"
#include "wx_util.h"
#include "lib/config.h"
#include <dcp/warnings.h>
LIBDCP_DISABLE_WARNINGS
#include <wx/gbsizer.h>
#include <wx/spinctrl.h>
#include <wx/wx.h>
LIBDCP_ENABLE_WARNINGS
#include <boost/bind/bind.hpp>
#include <algorithm>


using std::string;
using boost::optional;


namespace {


class DeckLinkPage : public dcpomatic::preferences::Page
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

		_rgb_444 = new CheckBox(_panel, _("RGB 4:4:4 on a single SDI link"));
		table->Add(_rgb_444, wxGBPosition(2, 1));
		_rgb_444->bind(&DeckLinkPage::rgb_444_changed, this);

		add_label_to_sizer(table, _panel, _("Picture delay after the sound (ms)"), true, wxGBPosition(3, 0));
		_offset = new wxSpinCtrl(_panel, wxID_ANY);
		_offset->SetRange(-500, 500);
		table->Add(_offset, wxGBPosition(3, 1));
		_offset->Bind(wxEVT_SPINCTRL, boost::bind(&DeckLinkPage::offset_changed, this));

		_burn_timecode = new CheckBox(_panel, _("Write the timecode on the picture"));
		table->Add(_burn_timecode, wxGBPosition(4, 1));
		_burn_timecode->bind(&DeckLinkPage::burn_timecode_changed, this);

		_anaglyph = new CheckBox(_panel, _("Show 3D films for red/cyan glasses (otherwise one eye, in 2D)"));
		table->Add(_anaglyph, wxGBPosition(5, 1));
		_anaglyph->bind(&DeckLinkPage::anaglyph_changed, this);
	}

	void config_changed(Config::Property) override
	{
		_device->Clear();
		_device->Append(_("None"));
		auto devices = DeckLinkOutput::devices();
		auto const device = Config::instance()->decklink_output();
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
		checked_set(_dual_link, Config::instance()->decklink_dual_link());
		checked_set(_rgb_444, Config::instance()->decklink_444());
		checked_set(_offset, Config::instance()->decklink_offset());
		checked_set(_burn_timecode, Config::instance()->decklink_burn_timecode());
		checked_set(_anaglyph, Config::instance()->decklink_anaglyph());
		setup_sensitivity();
	}

	void device_changed()
	{
		auto const selection = _device->GetSelection();
		Config::instance()->set_decklink_output(
			selection > 0 ? optional<string>(wx_to_std(_device->GetString(selection))) : optional<string>()
			);
		setup_sensitivity();
	}

	void dual_link_changed()
	{
		Config::instance()->set_decklink_dual_link(_dual_link->get());
	}

	void rgb_444_changed()
	{
		Config::instance()->set_decklink_444(_rgb_444->get());
	}

	void offset_changed()
	{
		Config::instance()->set_decklink_offset(_offset->GetValue());
	}

	void burn_timecode_changed()
	{
		Config::instance()->set_decklink_burn_timecode(_burn_timecode->get());
	}

	void anaglyph_changed()
	{
		Config::instance()->set_decklink_anaglyph(_anaglyph->get());
	}

	void setup_sensitivity()
	{
		auto const selection = _device->GetSelection();
		_dual_link->Enable(selection > 0);
		_anaglyph->Enable(selection > 0);
		_rgb_444->Enable(selection > 0 && DeckLinkOutput::supports_444(wx_to_std(_device->GetString(selection))));
		_offset->Enable(selection > 0);
		_burn_timecode->Enable(selection > 0);
	}

	wxChoice* _device = nullptr;
	CheckBox* _dual_link = nullptr;
	CheckBox* _rgb_444 = nullptr;
	wxSpinCtrl* _offset = nullptr;
	CheckBox* _burn_timecode = nullptr;
	CheckBox* _anaglyph = nullptr;
};


}


wxPreferencesPage*
create_decklink_preferences_page(wxSize const& panel_size, int border)
{
	return new DeckLinkPage(panel_size, border);
}
