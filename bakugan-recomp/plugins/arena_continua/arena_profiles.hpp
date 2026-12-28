// Generated from data/profiles.json (Arena Continua v3.1 handoff).
#pragma once
#include <cstdint>

namespace arena31 {
struct Profile {
    int index;
    const char *name;
    int bank;
    int motion;
    int count;
    int idle0, idle1, charge0, charge1, gesture0, gesture1;
    int start, finish, rest;
    bool editable;
    const char *bank_sha256;
    const char *motion_sha256;
};

inline constexpr Profile profiles[] = {
    {0, "Dan", 907, 2827, 33, 20, 72, 80, 110, 0, 106, 77, 104, 24, false, "a66292d5b97dce6f65f08edaadee4f542518db3dde35382287038705fd40d414", "3104419387e4a86469978115a191220e324e146981a97fc65862a4cb5fdd03fb"},
    {1, "Runo", 910, 2860, 31, 15, 85, 0, 30, 0, 80, 51, 78, 19, false, "61b5fcd562a729a68a77cf2914cedb651fdc4beb2c25877358382f8c2f0222bb", "d9a155d5302654bc850baf8bc3e4dc9eb0cf96573dc0fd59a3594f5bc4bf7f4f"},
    {2, "Marucho", 913, 2893, 33, 50, 114, 50, 114, 0, 92, 63, 90, 54, false, "e646957d2b41196b91ce454a30ebb4e7de702171e37d3f5f305a5bed094374e8", "1e6d45ab9b6af44a1340d0f179063a659252039616b5a243236f3405b72bef54"},
    {3, "Shun", 916, 2926, 33, 7, 52, 0, 15, 0, 120, 91, 118, 11, false, "82863d65808fde64a80830392d86935ff2251da3bf7089d29d1fff6efaee78c5", "43dc9a0e1f896b21b98db877a5ad89d2627ca55106dc0887d18bffe1fa218763"},
    {4, "Julie", 919, 2959, 33, 5, 45, 0, 30, 0, 100, 71, 98, 9, false, "6249c0fc5c88144f6825ba15871e40e8baee6aa782b44b2ee462ae7c9752c621", "5da8aae15fd1f8d9ecd9671d75eb428a42f608ca63c8fd6af67d4d4f336d059a"},
    {5, "Mascarado", 922, 2992, 33, 10, 70, 0, 30, 0, 90, 61, 88, 14, false, "917ebaf60c5258a08a7bc6e46e069e08580a0b9f9de77975834b9d0f15b1abc3", "b6e2f80700b8eb78be44ea6e293217b05765b1127f35a95ac05b1d3841585015"},
    {6, "Billy", 925, 3023, 33, 10, 60, 0, 30, 0, 100, 71, 98, 14, false, "08b12287f932b93023dda6fbc45d3905e6423f15c569cdd17a869af57e3398a7", "c8788809c3e490c36ab35e1cf1cfc99408f110eaa617038e4010363cff59be2c"},
    {7, "Klaus", 928, 3054, 33, 7, 57, 0, 30, 0, 90, 61, 88, 11, false, "819fa4832333b90b18485c4ba472894646ca156c0aa07a854a1057d556a6084a", "b9b167b862d393680f4bf95fcb9f7462736ad478ea0cc80ca0c041ea97ad7f3d"},
    {8, "Chan Lee", 931, 3087, 33, 10, 90, 0, 30, 0, 100, 71, 98, 14, false, "9c3a762c78f17ce66c3e725f38559d1ea962e12cbf281a1e1a46389867b5d327", "ecfcb8f1d3a74c15c5291a28c656b3eafbeff64456f6ef25466dfafdd5e598f9"},
    {9, "Julio", 934, 3120, 33, 50, 122, 50, 80, 0, 102, 73, 100, 54, false, "cb2714aa3943f551f9940988623ca5570383cbf6efd62c9fa2a5e33835714df2", "2249737810c905e57ecd2afbccf3e56cd10bc7cbb17a14c454ef59f1bbbf5fa2"},
    {10, "Komba", 937, 3151, 33, 0, 88, 40, 70, 0, 87, 58, 85, 4, false, "659e3c4e7ba2c983567e4401c50c82bb9029f8335485f916b30ef9ed6d2a7b10", "6dd0472c4372ae676ec210e6b5fdbbca586e1fa0ff8304171e002412a168cfa7"},
    {11, "Shuji", 940, 3184, 33, 7, 71, 0, 35, 0, 80, 51, 78, 11, false, "a8dfa0898e873cac0ae45cb5956767f5ad2ecf9e76012b5428bfe1a6beb96e72", "8df88a6c61fcb9d317525c0b7afb5ddbb88310023418e1b0092c20fa42fc1182"},
    {12, "Akira", 943, 3217, 33, 20, 84, 0, 30, 0, 80, 51, 78, 24, false, "ec3d8db9713a508d6b139ea7053f4607e9e10ab1a9569c9748a7bbadeaa66372", "89c3a87622b30a24c1bce40606f00d99d8c008399ac1a42b09239d87ccdfbb83"},
    {13, "Jewls", 946, 3250, 33, 60, 120, 50, 80, 40, 100, 71, 98, 64, false, "61d440de801434126a14658452bccb8bd3fb170a16ee446fbd89c7ca530cf5d9", "dd9fece8c37a9ada11cafd074b4a0c24a000800d92cb38aab7251cce5397ccc6"},
    {14, "Jenny", 949, 3283, 33, 15, 85, 30, 60, 0, 85, 56, 83, 19, false, "0bdbf7c5d98a0a5df0dc7cd0e1f0acf806468efe6ed9988f5f1282e048606531", "d62fc71702350fd77c35f4cda9c380d9a955d7fa90703ebbdb2329ca1e57d40d"},
    {15, "Marduk", 952, 3316, 33, 45, 90, 40, 70, 0, 96, 67, 94, 49, false, "09c1474a46f1c1e3a13f88bc6360d093a2f17e4f6e0ab06986d16beefdfdf129", "071af7ee139c9609bea31e1430ef4bddce08a34729efa2051b35fd76a2191d49"},
    {16, "Protagonista", 958, 3347, 33, 20, 72, 134, 164, 67, 165, 136, 163, 24, true, "99e6aad4b23a89cfb0453fde48c8b8975472f8b6bdabfa46b23ceac3fa1da6e2", "65e32096661f560417ffae611a11aa92c8d5a17a4684dd7bbf3104883b006c0c"},
};
inline constexpr int kProfileCount = 17;
inline constexpr int kKlausIndex = 7;
inline constexpr int kHeroIndex = 16;

inline const Profile *find(int index) {
    for (const auto &p : profiles)
        if (p.index == index)
            return &p;
    return nullptr;
}
} // namespace arena31
