#include "pt_br_captions.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

using namespace bakugan::ptbr;

#define CHECK(expr) do { \
    if (!(expr)) { \
        std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

int main(int argc, char **argv) {
    std::filesystem::path dir;
    if (argc > 1) {
        dir = argv[1];
    } else if (const char *local = std::getenv("LOCALAPPDATA")) {
        dir = std::filesystem::path(local) / "BakuganRecomp" / "mods" / "pt_br";
    }
    CHECK(!dir.empty());

    _putenv_s("PS3_LANG", "en");
    CHECK(!is_lang_ptbr());
    CHECK(!caption_runtime().init(dir));
    CHECK(!caption_runtime().active());

    _putenv_s("PS3_LANG", "es");
    CHECK(!is_lang_ptbr());
    CHECK(!caption_runtime().init(dir));
    CHECK(!caption_runtime().active());

    _putenv_s("PS3_LANG", "pt-br");
    CHECK(is_lang_ptbr());
    const char *vfs_root = nullptr;
    if (std::filesystem::is_regular_file("game/PS3_GAME/USRDIR/D00.BIN"))
        vfs_root = "game";
    CHECK(caption_runtime().init(dir, vfs_root));
    CHECK(caption_runtime().active());
    const CaptionData &data = caption_runtime().captions();
    CHECK(data.scenes.size() == 26);
    CHECK(data.cues.size() == 355);
    CHECK(data.scripts.size() == 26);
    CHECK(data.scene(2) && data.scene(2)->cue_count == 0);
    CHECK(data.cue_at(2, 1.0) == nullptr);

    const SceneCue *first = data.cue_at(3, 7.0);
    CHECK(first && first->source_id == 4);
    CHECK(std::string(data.cue_text(*first)) == "Não! Eu não estava rindo de vocês!");
    CHECK(data.cue_at(3, 6.99) == nullptr);
    const SceneCue *split = data.cue_at(3, 60.2);
    CHECK(split && split->source_id == 18);
    CHECK(std::string(data.cue_text(*split)) == "Com sorte, nem vou cobrar! Haha!");
    CHECK(data.cue_at(3, 63.4) == nullptr);

    for (char32_t cp : {U'ã', U'õ', U'ç', U'á', U'é', U'í', U'ó', U'ú', U'â', U'ê',
                        U'ô', U'Ã', U'Õ', U'Ç', U'Á', U'É', U'Í', U'Ó', U'Ú', U'Â',
                        U'Ê', U'Ô'}) {
        CHECK(data.has_glyph(cp));
    }
    RenderStats stats;
    const CaptionBitmap bitmap = data.render(
        "Ação, ãõç ÁÉÍÓÚ ÂÊÔ áéíóú", 1280, &stats);
    CHECK(bitmap.width > 0 && bitmap.height > 0);
    CHECK(bitmap.bgra.size() == size_t(bitmap.width) * size_t(bitmap.height) * 4);
    CHECK(stats.missing_glyphs == 0);
    CHECK(stats.opaque_pixels > 1000 && stats.outline_pixels > 1000);

    const SceneCue *accents = data.cue_at(17, 30.0);
    for (const SceneCue &candidate : data.cues) {
        const std::string_view text = data.cue_text(candidate);
        if (text.find("Núcleo do Silêncio") != std::string_view::npos) {
            accents = &candidate;
            break;
        }
    }
    CHECK(accents);
    const std::string real_cue(data.cue_text(*accents));
    RenderStats cue_stats;
    const CaptionBitmap real_bitmap = data.render(real_cue, 1280, &cue_stats);
    CHECK(real_bitmap.width > 0 && real_bitmap.height > 0);
    CHECK(cue_stats.missing_glyphs == 0);
    CHECK(cue_stats.opaque_pixels > 1000 && cue_stats.outline_pixels > 1000);

    bool render_ok = true;
    auto render_one = [&](const char *glyph) -> CaptionBitmap {
        RenderStats one{};
        CaptionBitmap out = data.render(glyph, 1270, &one);
        render_ok = render_ok && one.missing_glyphs == 0 && one.drawn_glyphs == 1 &&
                    one.opaque_pixels > 0 && one.outline_pixels > 0 &&
                    out.width > 0 && out.height > 0;
        return out;
    };
    const CaptionBitmap glyph_a = render_one("A");
    const CaptionBitmap glyph_o = render_one("o");
    const CaptionBitmap glyph_atilde = render_one("ã");
    const CaptionBitmap glyph_ccedil = render_one("ç");
    CHECK(render_ok);
    auto differs = [](const CaptionBitmap &left, const CaptionBitmap &right) {
        return left.width != right.width || left.height != right.height ||
               left.bgra != right.bgra;
    };
    const CaptionBitmap fallback_char = data.render("?", 1270);
    CHECK(differs(glyph_a, fallback_char));
    CHECK(differs(glyph_o, fallback_char));
    CHECK(differs(glyph_atilde, fallback_char));
    CHECK(differs(glyph_ccedil, fallback_char));
    CHECK(differs(glyph_atilde, glyph_o));
    CHECK(differs(glyph_ccedil, glyph_o));
    const CaptionBitmap fallback = data.render("漢", 1280);
    CHECK(fallback.width > 0 && fallback.height > 0);

    const ScriptRange *scene3 = data.script_range_for_scene(3);
    CHECK(scene3 && scene3->size > 0);
    caption_runtime().observe_arc_read(scene3->off, 16);
    caption_runtime().on_task_begin(0x1234);

    CutSceneSample sample{};
    sample.task_ptr = 0x1234;
    sample.task_state = 1;
    sample.cs_state = 0;
    caption_runtime().on_task_update(sample);
    std::string text;
    CHECK(!caption_runtime().current_text_now(text));

    sample.task_state = 2;
    sample.cs_state = 4;
    sample.cs_time = 7.1f;
    caption_runtime().on_task_update(sample);
    int scene = 0;
    double time = 0.0;
    CHECK(caption_runtime().current_text(steady_ms(), text, &scene, &time));
    CHECK(scene == 3 && text == "Não! Eu não estava rindo de vocês!");
    RenderStats runtime_stats;
    const CaptionBitmap runtime_bitmap =
        caption_runtime().render_text(text, 1280, &runtime_stats);
    CHECK(runtime_bitmap.width > 0 && runtime_bitmap.height > 0);
    CHECK(runtime_stats.missing_glyphs == 0 && runtime_stats.drawn_glyphs > 10);
    CHECK(caption_runtime().current_text(steady_ms() + 1000, text) == false);

    sample.cs_time = 63.5f;
    caption_runtime().on_task_update(sample);
    CHECK(!caption_runtime().current_text_now(text));

    sample.cs_state = 7;
    caption_runtime().on_task_update(sample);
    const ScriptRange *scene4 = data.script_range_for_scene(4);
    CHECK(scene4 && scene4->size > 0);
    caption_runtime().observe_arc_read(scene4->off, 16);
    sample.task_state = 2;
    sample.cs_state = 4;
    sample.cs_time = 2.1f;
    caption_runtime().on_task_update(sample);
    CHECK(caption_runtime().current_text(steady_ms(), text, &scene, &time));
    CHECK(scene == 4 && text == "Como você derrotou meu irmão?!");

    sample.task_state = 3;
    caption_runtime().on_task_update(sample);
    CHECK(!caption_runtime().current_text_now(text));

    if (caption_runtime().voice_captions_active()) {
        const uint64_t voice_t = steady_ms();
        CaptionView view;
        caption_runtime().on_voice_start_at(101, "VCM0074.PAST", voice_t);
        CHECK(caption_runtime().current_view(voice_t + 100, view));
        CHECK(!view.from_scene && view.placement == CaptionPlacement::Selection);
        CHECK(view.text.find("Quer perder de novo?") != std::string::npos);
        caption_runtime().on_voice_start_at(102, "vcm0085.past", voice_t + 50);
        CHECK(caption_runtime().current_view(voice_t + 100, view));
        CHECK(view.placement == CaptionPlacement::Selection);
        CHECK(view.text.find("Vamos batalhar!") != std::string::npos);
        CHECK(view.text.find("Quer perder de novo?") == std::string::npos);
        CHECK(!caption_runtime().current_view(voice_t + 5000, view));
        caption_runtime().on_voice_start_at(103, "vcm0048.past", voice_t);
        CHECK(caption_runtime().current_view(voice_t + 100, view));
        CHECK(view.placement == CaptionPlacement::Selection);
        CHECK(view.text.find("quer batalhar") != std::string::npos);
        caption_runtime().on_voice_stop(103);
        CHECK(!caption_runtime().current_view(voice_t + 150, view));
        caption_runtime().on_voice_start_at(104, "vcm0679.past", voice_t);
        CHECK(caption_runtime().current_view(voice_t + 100, view));
        CHECK(view.placement == CaptionPlacement::Normal);
        CHECK(view.text.find("Bakugan, lutar!") != std::string::npos);
        caption_runtime().on_voice_stop(104);
        CHECK(!caption_runtime().current_view(voice_t + 100, view));
        caption_runtime().on_voice_start_at(105, "vcm0026.past", voice_t + 200);
        CHECK(caption_runtime().current_view(voice_t + 300, view));
        CHECK(view.text.find("Oi!") != std::string::npos);
        caption_runtime().on_voice_stop(105);
        CHECK(!caption_runtime().current_view(voice_t + 6000, view));
        const auto &ranges = caption_runtime().captions().voice_ranges;
        if (vfs_root) {
            CHECK(!ranges.empty());
            const VoiceRange *ab = nullptr;
            for (const auto &range : ranges)
                if (range.alias == "vo_battle_ab_dan.vag") {
                    ab = &range;
                    break;
                }
            CHECK(ab != nullptr);
            caption_runtime().observe_arc_read(ab->arc_off, 48);
            CHECK(caption_runtime().current_view(steady_ms() + 100, view));
            CHECK(view.placement == CaptionPlacement::AboveTips);
            CHECK(view.text.find("Ativar carta") != std::string::npos);
        }
        const uint64_t pre_t = voice_t + 6000;
        caption_runtime().on_voice_preload_at("vcm0071.past", pre_t);
        caption_runtime().on_voice_preload_at("vcm0628.past", pre_t + 50);
        caption_runtime().on_voice_start_at(201, "vcm0071.past", pre_t + 500);
        CHECK(caption_runtime().current_view(pre_t + 600, view));
        CHECK(view.placement == CaptionPlacement::Normal);
        CHECK(view.text.find("hora de jogar") != std::string::npos);
        caption_runtime().on_voice_stop(201);
        caption_runtime().on_voice_start_at(202, "vcm0628.past", pre_t + 800);
        CHECK(caption_runtime().current_view(pre_t + 900, view));
        CHECK(view.placement == CaptionPlacement::Normal);
        CHECK(view.text.find("acabar com") != std::string::npos);
        caption_runtime().on_voice_stop(202);
        caption_runtime().reset();
    }

    _putenv_s("PS3_LANG", "en");
    caption_runtime().reset();
    CHECK(!caption_runtime().active());
    caption_runtime().observe_arc_read(scene3->off, 16);
    CHECK(!caption_runtime().current_text_now(text));

    std::puts("PASS: PT-BR caption lookup, scene switching, font B and pt-br gating");
    return 0;
}
