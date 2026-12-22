#pragma once
#include "exit_dialog.h"
#include "ps3emu/host_input.h"
// Install on the runner's main thread, before guest execution. No SDL video.
bool bakugan_input_install();
void bakugan_input_shutdown();
// A configured keyboard-only mode owns the picker too, with a neutral pad.
bool bakugan_input_gamepad_snapshot(ps3_host_pad_report *out);
// Unmuted J1 semantic PS3 report (gamepad or keyboard/mouse) for overlay navigation.
bool bakugan_input_j1_pad_snapshot(ps3_host_pad_report *out);
bool bakugan_input_gamepad_owns_port(unsigned port);
int bakugan_input_button_prompt_style();
void bakugan_input_update_battle_prompt_port(int port);
void bakugan_input_update_duel_prompt_ports(int left, int right);
void bakugan_input_update_pause_prompts();
bool bakugan_input_pc_controls_enabled();
int bakugan_input_pc_mouse_port();
bool bakugan_input_pc_mouse_enabled();
void bakugan_input_observe_title_screen(bool interactive);
player::ExitDialog::Selection bakugan_input_exit_selection();
// PC mouse position in the title's 1280x720 space, valid inside the image
// while the keyboard and mouse hold an active player port (0..3).
extern "C" bool bakugan_input_pointer(float *x, float *y);
