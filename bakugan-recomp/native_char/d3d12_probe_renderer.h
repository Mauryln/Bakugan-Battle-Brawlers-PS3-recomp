#pragma once

namespace bakugan::native_char {

/* Register rsx_d3d12_scene_pass with the D3D12 RSX backend before init.
 * Safe no-op when mode() == 0. */
void register_d3d12_scene_pass();

} // namespace bakugan::native_char
