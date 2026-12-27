// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "setup_check.h"

#include "event_view.h"

namespace setup_check {

Outcome run(const char* ssid, const char* pass, const event_source::Link* link,
            connectivity_check::StepCallback onStep) {
  using connectivity_check::Step;
  Outcome o;
  o.linked = link != nullptr;
  o.net = connectivity_check::run(ssid, pass, o.linked ? Step::kDns : Step::kHttps, onStep);
  if (o.linked && o.net.dnsOk()) {
    if (onStep != nullptr) {
      onStep(Step::kHttps);
    }
    event_source::EventList& list = event_source::sharedList();
    o.events = event_source::fetch(*link, nullptr, list);
    o.eventsTried = true;
    o.eventsTotal = o.events.ok ? list.total : 0;
    o.ignored = o.events.ok ? list.ignored : 0;
    event_view::print(o.events, list, -1);
  }
  return o;
}

}  // namespace setup_check
