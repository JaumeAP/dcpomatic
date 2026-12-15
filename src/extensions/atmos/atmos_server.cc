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


#include "atmos_server.h"
#include "aux_timeline.h"
#include "auxdata_http_server.h"
#include "dcs_server.h"
#include <dcp/atmos_asset.h>
#include <dcp/cpl.h>
#include <dcp/reel.h>
#include <dcp/reel_atmos_asset.h>
#include <libcxml/cxml.h>
#include <libxml++/libxml++.h>
#include <fmt/format.h>
#include <mutex>
#include <random>


using std::make_shared;
using std::shared_ptr;
using std::string;
using std::vector;
using namespace dcpomatic;


/** The show's timeline, which a new show replaces while the HTTP server is running, and its RPL */
class AtmosServer::Timeline : public MxfServer::AuxDataTimeline
{
public:
	void set(shared_ptr<AuxTimeline::TrackFileTimeline> frames, string rpl)
	{
		std::lock_guard<std::mutex> lm(_mutex);
		_frames = frames;
		_rpl = rpl;
	}

	string rpl() const
	{
		std::lock_guard<std::mutex> lm(_mutex);
		return _rpl;
	}

	bool Fetch(MxfServer::AuxDataRequest const& request, MxfServer::TimelineSlice& slice, string& error) override
	{
		auto frames = current();
		if (!frames) {
			error = "no show is loaded";
			return false;
		}
		return frames->Fetch(request, slice, error);
	}

	bool Resource(string const& path, string& content_type, vector<uint8_t>& body) override
	{
		auto const rpl = this->rpl();
		if (path != rpl_path || rpl.empty()) {
			return false;
		}
		content_type = "text/xml";
		body.assign(rpl.begin(), rpl.end());
		return true;
	}

	static constexpr char const* rpl_path = "/rpl.xml";

private:
	shared_ptr<AuxTimeline::TrackFileTimeline> current() const
	{
		std::lock_guard<std::mutex> lm(_mutex);
		return _frames;
	}

	mutable std::mutex _mutex;
	shared_ptr<AuxTimeline::TrackFileTimeline> _frames;
	string _rpl;
};


AtmosServer::AtmosServer()
	: _timeline(new Timeline)
{

}


AtmosServer::~AtmosServer()
{
	stop();
}


string
AtmosServer::start(string advertised_host, uint16_t acs_port, uint16_t http_port)
{
	stop();

	_advertised_host = advertised_host;

	string error;
	_http.reset(new MxfServer::HttpServer(*_timeline));
	if (!_http->Start("0.0.0.0", http_port, error)) {
		_http.reset();
		return fmt::format("Could not start the Atmos server on port {} ({})", http_port, error);
	}

	_dcs.reset(new AcsProtocol::DcsServer());
	if (!_dcs->Start("0.0.0.0", acs_port, error)) {
		stop();
		return fmt::format("Could not listen for cinema processors on port {} ({})", acs_port, error);
	}

	return {};
}


void
AtmosServer::stop()
{
	if (_dcs) {
		_dcs->Stop();
		_dcs.reset();
	}
	if (_http) {
		_http->Stop();
		_http.reset();
	}
}


uint16_t
AtmosServer::acs_port() const
{
	return _dcs ? _dcs->Port() : 0;
}


uint16_t
AtmosServer::http_port() const
{
	return _http ? _http->Port() : 0;
}


string
AtmosServer::load(shared_ptr<const dcp::CPL> cpl)
{
	vector<AuxTimeline::Segment> segments;

	/* ST 430-11 */
	xmlpp::Document doc;
	auto root = doc.create_root_node("ResourcePresentationList", "http://www.smpte-ra.org/schemas/430-11/2010/RPL");

	std::random_device device;
	auto const playout_id = std::uniform_int_distribution<uint32_t>(1)(device);
	root->set_attribute("PlayoutID", fmt::to_string(playout_id));

	int64_t offset = 0;
	boost::optional<dcp::Fraction> edit_rate;
	for (auto reel: cpl->reels()) {
		auto atmos = reel->atmos();
		/* shortcut: the timeline of aux_timeline has no gaps, so every reel needs Atmos; a show with some reels
		 * without it would need empty segments there.
		 */
		if (!atmos) {
			return "Some reels of this DCP have no Atmos";
		}
		if (!atmos->asset_ref().resolved() || !atmos->asset()->file()) {
			return "The Atmos of this DCP is not all present";
		}
		if (edit_rate && *edit_rate != atmos->edit_rate()) {
			return "The reels of this DCP have different edit rates";
		}
		edit_rate = atmos->edit_rate();

		auto const entry_point = atmos->entry_point().get_value_or(0);
		auto const duration = atmos->actual_duration();

		AuxTimeline::Segment segment;
		segment.path = atmos->asset()->file()->string();
		segment.entryPoint = static_cast<uint32_t>(entry_point);
		segment.duration = static_cast<uint32_t>(duration);
		segments.push_back(segment);

		auto reel_resources = cxml::add_child(root, "ReelResources");
		reel_resources->set_attribute("TimelineOffset", fmt::to_string(offset));
		reel_resources->set_attribute("ReelID", "urn:uuid:" + reel->id());
		reel_resources->set_attribute("EditRate", fmt::format("{} {}", atmos->edit_rate().numerator, atmos->edit_rate().denominator));
		auto resource = cxml::add_child(reel_resources, "ReelResource");
		resource->set_attribute("Id", "urn:uuid:" + atmos->id());
		/* The name of the asset's element in the CPL (axd:AuxData, which is how libdcp writes Atmos) without its prefix */
		resource->set_attribute("ResourceType", "AuxData");
		resource->set_attribute("EntryPoint", fmt::to_string(entry_point));
		resource->set_attribute("Duration", fmt::to_string(duration));
		resource->set_attribute("IntrinsicDuration", fmt::to_string(atmos->intrinsic_duration()));
		auto file = cxml::add_child(resource, "ResourceFile");
		file->set_attribute("ResourceID", "urn:uuid:" + atmos->id());
		file->add_child_text(atmos->asset()->file()->filename().string());

		offset += duration;
	}

	if (segments.empty()) {
		return "This DCP has no Atmos";
	}

	auto frames = make_shared<AuxTimeline::TrackFileTimeline>();
	string error;
	if (!frames->Open(segments, error)) {
		return fmt::format("Could not read the Atmos of this DCP ({})", error);
	}

	_timeline->set(frames, doc.write_to_string_formatted("UTF-8"));
	_edit_rate = *edit_rate;
	_playout_id = playout_id;

	if (_dcs) {
		_dcs->LoadShow(playout_id, fmt::format("http://{}:{}{}", _advertised_host, http_port(), Timeline::rpl_path));
	}

	return {};
}


void
AtmosServer::update_timeline(int64_t position)
{
	if (_dcs && _playout_id) {
		_dcs->UpdateTimeline(static_cast<uint64_t>(std::max(int64_t{0}, position)), _edit_rate.numerator, _edit_rate.denominator);
	}
}


void
AtmosServer::set_output(bool enabled)
{
	if (_dcs && _playout_id) {
		_dcs->SetOutputMode(enabled);
	}
}


string
AtmosServer::rpl() const
{
	return _timeline->rpl();
}
