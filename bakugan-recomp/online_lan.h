#pragma once
#include "online_input_ipc.h"
#include <string>

namespace lobby {
bool test_lan_transport(bool forks);
bool hosting();
bool desktop_mode();
uintptr_t focused_game(unsigned long pid);
bool admitted();
bool start_host(online::Room &room, const std::wstring &data);
void stop_host();
int join_lan(const std::wstring &data);
}
