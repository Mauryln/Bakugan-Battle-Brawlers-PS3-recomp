# Extend only this build's backend. The configured SDK can be shared with other ports.
set(video "${PS3RECOMP_DIR}/libs/video")
set(overlay "${CMAKE_CURRENT_BINARY_DIR}/native_scene")
file(MAKE_DIRECTORY "${overlay}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${video}/rsx_d3d12_backend.c" "${video}/rsx_d3d12_backend.h")

function(scene_replace before after)
    string(FIND "${source}" "${before}" pos)
    if(pos EQUAL -1)
        message(FATAL_ERROR "Unsupported scene backend at ${video}: missing ${before}")
    endif()
    string(REPLACE "${before}" "${after}" source "${source}")
    set(source "${source}" PARENT_SCOPE)
endfunction()

file(READ "${video}/rsx_d3d12_backend.h" source)
scene_replace("typedef struct rsx_d3d12_scene_pass {" "typedef struct {
    u32 suppressed, draws, ring_used, held, cleared;
    const char* reason;
} native_scene_stats;
typedef struct rsx_d3d12_scene_pass {")
scene_replace("} rsx_d3d12_scene_pass;" "#include \"scene_callbacks.inc\"
} rsx_d3d12_scene_pass;")
file(CONFIGURE OUTPUT "${overlay}/rsx_d3d12_backend.h" CONTENT "@source@" @ONLY)

file(READ "${video}/rsx_d3d12_backend.c" source)
scene_replace("u32 native_char_tag;" "u32 native_char_tag, scene_index_count, scene_uv_reg, scene_diffuse_reg, scene_toon;")
scene_replace("dr->native_char_tag = st->native_char_tag;"
    "dr->native_char_tag = st->native_char_tag;
#include \"scene_record.inc\"")
scene_replace("int literals = dr ? vp_record_fp_constants(dr->fp_addr, &ts[20]) : 0;"
    "int literals = dr ? vp_record_fp_constants(dr->fp_addr, &ts[20]) : 0;
#include \"scene_toon.inc\"")
scene_replace("dr->vertex_count = vertices;" "dr->vertex_count = vertices; dr->scene_index_count = 0;")
scene_replace("vp_record_vertex_layout(dr, run.vb_off, run.vertices);"
    "vp_record_vertex_layout(dr, run.vb_off, run.vertices); dr->scene_index_count = count;")
scene_replace("s_scene_pass.begin_frame(s_scene_pass.userdata, fi);"
    "s_scene_pass.begin_frame(s_scene_pass.userdata, fi);
#include \"scene_materials.inc\"")
scene_replace("s_scene_pass.record_draw && dr->native_char_tag)"
    "s_scene_pass.record_draw && (dr->native_char_tag || d == missing_index))")
# Keep the SDK decoder, mip uploader and cache. Only mode 6 installs this callback.
scene_replace("static void ui_upload_rgba8_mips("
"static void scene_decode_editor(u8 *dst, const u8 *src, u32 side, const void *layout)
{
    ui_decode_bc_to_rgba8(dst, src, side, side, (const rsx_tex_layout *)layout);
}

static void ui_upload_rgba8_mips(")
scene_replace("const int want_override_cb ="
"const int want_editor = s_scene_pass.editor_icons && !cube && tl.base_format == 0x88u &&
                                w == h && (w == 512u || w == 1024u);
        const int want_override_cb =")
scene_replace("want_replace || want_override_cb" "want_replace || want_editor || want_override_cb")
scene_replace("int override_cb_hit = 0;"
"int override_cb_hit = 0;
            if (want_editor) {
                const u8 *editor = s_scene_pass.editor_icons(content_hash, w, vm_base + off, &tl, scene_decode_editor);
                if (editor) {
                    replaced_rgba = editor;
                    dxfmt = DXGI_FORMAT_R8G8B8A8_UNORM;
                    override_cb_hit = 1;
                }
            }")
# Freeze the producer counters in the same packet as the flip. Only a successful
# Present consumes a sample, including on the synchronous fallback path.
scene_replace("u64 fence_value, frame, video_tag;" "u64 fence_value, frame, video_tag;
    native_scene_stats scene;")
scene_replace(".display = s_present_this_frame," ".display = s_present_this_frame,
        .scene = s_present_this_frame && s_scene_pass_ready && s_scene_pass.capture
            ? s_scene_pass.capture(s_scene_pass.userdata) : (native_scene_stats){0},")
scene_replace("trace_video_present(p.video_tag, result);" "trace_video_present(p.video_tag, result);
            if (p.display && signal == S_OK && result == S_OK && s_scene_pass.presented)
                s_scene_pass.presented(p.scene, p.flip.id, p.flip.deferred);")
scene_replace("trace_video_present(video_tag, result);" "trace_video_present(video_tag, result);
            if (s_scene_pass_ready && s_scene_pass.capture && s_scene_pass.presented) {
                native_scene_stats scene = s_scene_pass.capture(s_scene_pass.userdata);
                if (result == S_OK) s_scene_pass.presented(scene, s_present_worker.timed ? s_present_worker.flip.id : 0,
                    s_present_worker.timed && s_present_worker.flip.deferred);
            }")
scene_replace("if (!(dr->clear_mask & 0xF0u))
                        continue;" "if (!(dr->clear_mask & 0xF0u))
                        continue;
                    if (s_scene_pass_ready && s_scene_pass.color_clear)
                        s_scene_pass.color_clear(s_scene_pass.userdata, dr->rt_off);")
file(CONFIGURE OUTPUT "${overlay}/rsx_d3d12_backend.c" CONTENT "@source@" @ONLY)

get_target_property(runtime_sources ps3recomp_runtime SOURCES)
list(FILTER runtime_sources EXCLUDE REGEX "(^|/)rsx_d3d12_backend[.]c$")
list(APPEND runtime_sources "${overlay}/rsx_d3d12_backend.c")
set_property(TARGET ps3recomp_runtime PROPERTY SOURCES "${runtime_sources}")
set_property(SOURCE "${overlay}/rsx_d3d12_backend.c" TARGET_DIRECTORY ps3recomp_runtime
    PROPERTY INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/native_char;${video}")
set_property(SOURCE native_char/d3d12_probe_renderer.cpp PROPERTY INCLUDE_DIRECTORIES
    "${overlay};${CMAKE_CURRENT_SOURCE_DIR}/native_char")
