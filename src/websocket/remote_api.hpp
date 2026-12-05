// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - registers the remote API with obs-websocket's vendor API.
// No network server is opened by the plugin itself.
#pragma once

namespace sp::remote {

void init();     // obs_module_post_load
void shutdown(); // obs_module_unload

} // namespace sp::remote
