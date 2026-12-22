#include "online_lan.h"
#include "input_profile_client.h"
#include <cstdio>
#include <filesystem>

int main() {
    auto profile = player::config_path();
    if (lobby::desktop_mode()) {
        const auto guest = player::guest_config_path();
        player::Config config;
        if (!player::separate_guest_config(guest, profile) || !player::load_guest_config(config)) {
            std::fputs("J2 requiere un player.ini independiente y valido.\n", stderr);
            return 1;
        }
        profile = guest;
    }
    return lobby::join_lan(std::filesystem::path(profile).parent_path().wstring());
}
