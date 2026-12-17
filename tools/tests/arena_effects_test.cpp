#include "arena_archive.h"
#include <cassert>
#include <cstdio>

int main(int argc, char** argv)
{
    using namespace bakugan::arena;
    Archive archive;
    archive.init(argc > 1 ? argv[1] : "game");
    assert(archive.entries.size() == 16);
    unsigned seen[8]{};
    for (const auto& entry : archive.entries) {
        assert(entry.id < 8 && entry.size);
        ++seen[entry.id];
        field = 99;
        archive.observe(entry.start, 0);
        assert(field == 99);
        archive.observe(entry.start, 16);
        assert(field == entry.id);
        last_action = 20;
        const auto expected = entry.id == STANDARD_ANIM ? STANDARD : entry.id;
        assert(active_field(20) == expected);
        assert(active_field(25) == STANDARD);
        field = 99;
        archive.observe(entry.start + entry.size - 1, 1);
        assert(field == entry.id);
    }
    for (auto count : seen) assert(count == 2);
    std::puts("PASS: battlefield assets, six effects and gameplay expiry");
}
