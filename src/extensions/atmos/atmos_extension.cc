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


/** @file  src/extensions/atmos/atmos_extension.cc
 *  @brief Player extension that serves the Atmos of the DCP being played to cinema processors (see AtmosServer).
 */


#include "atmos_server.h"
#include "lib/config.h"
#include "lib/dcp_content.h"
#include "lib/dcpomatic_log.h"
#include "lib/film.h"
#include "lib/player_extension.h"
#include "wx/check_box.h"
#include "wx/film_viewer.h"
#include "wx/preferences_page.h"
#include "wx/wx_util.h"
#include <dcp/cpl.h>
#include <dcp/search.h>
#include <dcp/warnings.h>
LIBDCP_DISABLE_WARNINGS
#include <wx/gbsizer.h>
#include <wx/wx.h>
LIBDCP_ENABLE_WARNINGS
#include <boost/bind/bind.hpp>
#include <boost/config.hpp>


using std::dynamic_pointer_cast;
using std::make_unique;
using std::string;
using std::unique_ptr;
using boost::optional;
using namespace dcpomatic;


static char const* const extension_name = "atmos-server";


static optional<string>
configured_host()
{
	return Config::instance()->player_extension_setting(extension_name, "host");
}


class AtmosPage : public preferences::Page
{
public:
	AtmosPage(wxSize panel_size, int border)
		: Page(panel_size, border)
	{}

	wxString GetName() const override
	{
		return _("Atmos");
	}

#ifdef DCPOMATIC_OSX
	wxBitmap GetLargeIcon() const override
	{
		return wxBitmap(icon_path("servers"), wxBITMAP_TYPE_PNG);
	}
#endif

private:
	void setup() override
	{
		auto table = new wxGridBagSizer(DCPOMATIC_SIZER_X_GAP, DCPOMATIC_SIZER_Y_GAP);
		_panel->GetSizer()->Add(table, 1, wxALL | wxEXPAND, _border);

		_enable = new CheckBox(_panel, _("Serve Atmos to cinema processors, which reach this machine at"));
		table->Add(_enable, wxGBPosition(0, 0), wxDefaultSpan, wxALIGN_CENTER_VERTICAL);
		_host = new wxTextCtrl(_panel, wxID_ANY, wxString{}, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
		table->Add(_host, wxGBPosition(0, 1));

		_enable->bind(&AtmosPage::changed, this);
		/* Not on every key: each change restarts the server */
		_host->Bind(wxEVT_TEXT_ENTER, boost::bind(&AtmosPage::changed, this));
		_host->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& ev) { changed(); ev.Skip(); });
	}

	void config_changed() override
	{
		auto const host = configured_host();
		checked_set(_enable, static_cast<bool>(host));
		if (host) {
			checked_set(_host, *host);
		}
		_host->Enable(_enable->get());
	}

	void changed()
	{
		auto const host = wx_to_std(_host->GetValue());
		Config::instance()->set_player_extension_setting(
			extension_name, "host", _enable->get() && !host.empty() ? optional<string>(host) : optional<string>()
			);
		_host->Enable(_enable->get());
	}

	CheckBox* _enable = nullptr;
	wxTextCtrl* _host = nullptr;
};


class AtmosExtension : public PlayerExtension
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
		_started = viewer.Started.connect(boost::bind(&AtmosExtension::update, this, true));
		_stopped = viewer.Stopped.connect(boost::bind(&AtmosExtension::update, this, false));
		setup();
	}

	void film_changed() override
	{
		load();
	}

	void config_changed() override
	{
		if (configured_host() != _host) {
			setup();
		}
	}

	wxPreferencesPage* preferences_page(wxSize const& panel_size, int border) override
	{
		return new AtmosPage(panel_size, border);
	}

private:
	void setup()
	{
		_server.reset();

		_host = configured_host();
		if (!_host) {
			return;
		}

		auto server = make_unique<AtmosServer>();
		/* shortcut: fixed ports (4170 is ST 430-10's); make them settings if one is ever taken */
		auto const error = server->start(*_host, 4170, 8430);
		if (!error.empty()) {
			error_dialog(_parent, std_to_wx(error));
			return;
		}
		_server = std::move(server);
		load();
	}

	/** Serve the Atmos of the CPL that the player's one DCP plays, if there is a server */
	void load()
	{
		auto film = _viewer->film();
		if (!_server || !film || film->content().size() != 1) {
			return;
		}

		auto dcp = dynamic_pointer_cast<DCPContent>(film->content().front());
		if (!dcp) {
			return;
		}

		try {
			for (auto cpl: dcp::find_and_resolve_cpls(dcp->directories(), true)) {
				if (!dcp->cpl() || cpl->id() == *dcp->cpl()) {
					auto const error = _server->load(cpl);
					if (!error.empty()) {
						LOG_DEBUG_PLAYER("Not serving Atmos: {}", error);
					}
					return;
				}
			}
		} catch (std::exception& e) {
			LOG_DEBUG_PLAYER("Not serving Atmos: {}", e.what());
		}
	}

	/** Tell the cinema processors where playback is and whether it is playing */
	void update(bool playing)
	{
		auto film = _viewer->film();
		if (_server && film) {
			/* shortcut: position only on start and stop; a seek while playing is only followed through
			 * the synchronization signal on channel 14.
			 */
			_server->update_timeline(_viewer->position().frames_round(film->video_frame_rate()));
			_server->set_output(playing);
		}
	}

	wxWindow* _parent = nullptr;
	FilmViewer* _viewer = nullptr;
	unique_ptr<AtmosServer> _server;
	/** The host _server was set up for */
	optional<string> _host;
	boost::signals2::scoped_connection _started;
	boost::signals2::scoped_connection _stopped;
};


extern "C" BOOST_SYMBOL_EXPORT PlayerExtension*
dcpomatic_player_extension_create()
{
	return new AtmosExtension();
}
