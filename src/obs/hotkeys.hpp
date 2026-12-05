// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

namespace sp::obsbridge {

void hotkeysRegister();   // call from obs_module_load (after the context exists)
void hotkeysSave();       // call on exit / unload
void hotkeysUnregister(); // call from obs_module_unload

} // namespace sp::obsbridge
