// nfs_rivals - ReXGlue Recompiled Project

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <rex/app/title_app.h>
#include <rex/apu/audio_system.h>
#include <rex/console_command.h>
#include <rex/gpu/graphics_system.h>
#include <rex/hid/input_system.h>
#include <rex/input_keys.h>
#include <rex/kernel/title_paths.h>
#include <rex/kernel/title_runtime.h>
#include <rex/logging/log_category.h>
#include <rex/platform/file.h>
#include <rex/result.h>
#include <rex/setting.h>
#include <rex/settings_registry.h>
#include <rex/string/path.h>
#include <rex/xam/content_manager.h>

#include "generated/default/nfs_rivals_init.h"

namespace {

constexpr u32 kTitleId = 0x454109C6;
constexpr std::string_view kHdPackageName = "454109C600000000";

struct TitleSetting {
  std::string_view name;
  std::string_view value;
};

constexpr auto kTitleSettings = std::to_array<TitleSetting>({
    // The splash module writes to its own code segment.
    {"runtime.writable_code_segments", "true"},
    {"gpu.driver", "vulkan"},
    // What shaders write to memory is for other shaders, apart from the signals that the engine makes on the CPU.
    {"gpu.vulkan.readback_memexport", "false"},
    // Together 30 instead of 21 to 27 fps in the open world on an RTX 3050 Laptop, when the CPU still waited for the GPU.
    {"gpu.vulkan.hoist_uploads", "1"},
    {"gpu.vulkan.merge_passes", "1"},
    {"gpu.vulkan.specialize_textures", "1"},
    {"gpu.vulkan.fast_pixel_math", "1"},
    {"gpu.vulkan.clear_without_msaa", "1"},
    {"gpu.vulkan.submission_thread", "true"},
    // Finished pictures go straight into the textures that show them: a fifth less work for the GPU.
    {"gpu.vulkan.resolve_to_texture", "true"},
    {"gpu.anisotropic_override", "5"},  // 16x, for free on a PC
    // The ramp of the game is for a television and makes the shade almost black. The PC version has none.
    {"gpu.xenos.title_gamma", "false"},
    // 1920x1056 instead of 1280x704, for a display of 1920x1080.
    {"gpu.vulkan.draw_percent", "150"},
    // The motion blur leaves out what has alpha 0. The third scene picture marks the cars, but no shader makes use of that.
    {"gpu.xenos.alpha_mask_texture", "3"},
    // Depth and flags of the 40x22 parts of the screen, which choose the shadows; the brightness; the sky's average color; where
    // grass grows; and the lamps of each part. The game reads the one for grass only once, so that one has to be exact.
    {"gpu.xenos.readback_list", "37:64x22m 6:64x22m 32:32x1 6:64x1 6:64x64w A05F32461906C0B0"},
    // The engine would check all memory that a frame uses, 19 MB, in every frame, although it already sees each write of the game.
    {"gpu.xenos.clear_memory_page_state", "false"},
    {"hid.drivers", "sdl3,xinput"},
    // The keyboard and every pad play together as the first player.
    {"hid.mnk_mode", "true"},
    {"hid.shared_pads", "true"},
    {"hid.keybind_right_trigger", "W,Up"},
    {"hid.keybind_left_trigger", "S,Down"},
    {"hid.keybind_lstick_left", "A,Left"},
    {"hid.keybind_lstick_right", "D,Right"},
    {"hid.keybind_lstick_up", "W,Up"},
    {"hid.keybind_lstick_down", "S,Down"},
    {"hid.keybind_a", "Space,Return"},
    {"hid.keybind_b", "Backspace,N"},
    {"hid.keybind_x", "Q,Z"},
    {"hid.keybind_y", "E,R"},
    {"hid.keybind_left_shoulder", "C,1"},
    {"hid.keybind_right_shoulder", "V,3"},
    {"hid.keybind_lstick_press", "F"},
    {"hid.keybind_rstick_up", "I"},
    {"hid.keybind_rstick_down", "K"},
    {"hid.keybind_rstick_left", "J"},
    {"hid.keybind_rstick_right", "L"},
    {"hid.keybind_rstick_press", "U"},
    {"hid.keybind_dpad_up", "Numpad8,Shift+Up"},
    {"hid.keybind_dpad_down", "Numpad2,Shift+Down"},
    {"hid.keybind_dpad_left", "Numpad4,Shift+Left"},
    {"hid.keybind_dpad_right", "Numpad6,Shift+Right"},
    {"hid.keybind_back", "Tab"},
    {"hid.keybind_start", "P,Escape"},
    {"hid.keybind_guide", ""},
});

/** race_hooks.cpp ends the movie that plays while this key is down. */
constexpr rex::VirtualKey kSkipKey = rex::VirtualKey::kF6;

struct ScriptButton {
  std::string_view name;
  rex::VirtualKey key;
};

constexpr auto kScriptButtons = std::to_array<ScriptButton>({
    {"a", rex::VirtualKey::kSpace},     {"b", rex::VirtualKey::kBack},      {"x", rex::VirtualKey::kQ},
    {"y", rex::VirtualKey::kE},         {"start", rex::VirtualKey::kP},     {"back", rex::VirtualKey::kTab},
    {"up", rex::VirtualKey::kNumpad8},  {"down", rex::VirtualKey::kNumpad2}, {"left", rex::VirtualKey::kA},
    {"right", rex::VirtualKey::kD},     {"lb", rex::VirtualKey::kC},        {"rb", rex::VirtualKey::kV},
    {"lt", rex::VirtualKey::kS},        {"rt", rex::VirtualKey::kW},        {"skip", kSkipKey},
    {"race", rex::VirtualKey::kF7},
});

struct ScriptStep {
  f64 start;
  f64 end;
  rex::VirtualKey key;
  bool is_on_road = false; /**< Counts from the moment the player has a car. */
  bool is_down = false;
};

/** Reads "20:start,+2:race,+6-60:rt". Reports steps that it cannot read and leaves them out. */
std::vector<ScriptStep> ParseScript(std::string_view text) {
  std::vector<ScriptStep> steps;
  while (!text.empty()) {
    std::string_view step = text.substr(0, text.find(','));
    text.remove_prefix(std::min(text.size(), step.size() + 1));
    ScriptStep parsed{};
    parsed.is_on_road = step.starts_with('+');
    step.remove_prefix(parsed.is_on_road);
    const char* const end_of_step = step.data() + step.size();
    auto [next, error] = std::from_chars(step.data(), end_of_step, parsed.start);
    parsed.end = parsed.start + 0.25;
    if (error == std::errc() && next != end_of_step && *next == '-') {
      const auto end = std::from_chars(next + 1, end_of_step, parsed.end);
      next = end.ptr;
      error = end.ec;
    }
    const auto button = std::ranges::find(
        kScriptButtons, next != end_of_step ? std::string_view(next + 1, end_of_step) : std::string_view(),
        &ScriptButton::name);
    if (error != std::errc() || next == end_of_step || *next != ':' || button == kScriptButtons.end()) {
      REXHID_WARN("rivals.script: ignoring step \"{}\"", step);
      continue;
    }
    parsed.key = button->key;
    steps.push_back(parsed);
  }
  return steps;
}

/** The folder with extracted/default.xex: that of the program, or the next one above it. Empty if there is none. */
std::filesystem::path FindInstallFolder() {
  std::error_code ec;
  for (std::filesystem::path folder = rex::platform::GetExecutableFolder();; folder = folder.parent_path()) {
    if (std::filesystem::exists(folder / "extracted" / "default.xex", ec)) {
      return folder;
    }
    if (folder == folder.parent_path()) {
      return {};
    }
  }
}

class RivalsSettings final : public rex::SettingOwner {
 public:
  RivalsSettings() : SettingOwner("rivals") {}

  REX_SETTING(i32, frame_rate, 60, "Most frames per second, 30 as on the console or 60",
              rex::Range{30, 60}, rex::kRequiresRestart);
  REX_SETTING(bool, better_graphics, true,
              "Finer ground and reflections, softer shadows, and grass, decals and lamps farther away than on the console",
              rex::kRequiresRestart);
  REX_SETTING(f64, particle_shade_light, 0.3,
              "Part of the sun that dust, stones and smoke get in the shade. 0 as on the console, where they are black there",
              rex::Range{0.0, 1.0});
  REX_SETTING(bool, skip_movies, false, "Skip every movie. Off plays them, and F6 skips the one that plays");
  REX_SETTING(bool, start_in_world, false,
              "Start in the open world, without the title screen and the first intro movie", rex::kRequiresRestart);
  REX_SETTING(bool, skip_tutorial, false, "Leave out the tutorial at the start of the career", rex::kRequiresRestart);
  REX_SETTING(f64, time_of_day, -1.0, "Hour at which the clock of the world stands still, 9 to 24 and 0 to 9. -1 lets it run",
              rex::Range{-1.0, 24.0});
  REX_SETTING(i32, first_race, 1, "Race that F7 starts first. They are numbered from west to east", rex::Range{1, 55});
  REX_SETTING(std::string, engine_options, "", "More options for the engine, \"-Table.Field value\" as in Scripts/Game.cfg",
              rex::kRequiresRestart);
  REX_SETTING(std::string, script, "",
              "Test runs: timed button presses, in seconds since the start. \"20:start,26:a,40-60:rt\" presses START at "
              "20 s, A at 26 s and holds the throttle from 40 to 60 s. Steps with a + count from the moment the player has a "
              "car, and the others end there. Buttons: a b x y start back up down left right lb rb lt rt skip race",
              rex::kNoSave);
  REX_SETTING(std::string, hold_file, "",
              "Test runs: a file with the buttons that are held at the moment, such as \"rt left\", for a program that plays",
              rex::kNoSave);
  REX_SETTING(std::string, place, "",
              "Test runs: puts the car there, \"X Y Z FORWARD_X FORWARD_Z\". \"at\" and such a place in the hold_file do the same",
              rex::kNoSave);

  REX_COMMAND(on_road, "Said by race_hooks.cpp when the player has a car", [this](std::string_view) {
    REXHID_INFO("On the road");
    is_on_road = true;
    return rex::Ok();
  });
  std::atomic<bool> is_on_road = false;
};

}  // namespace

class NfsRivalsApp : public rex::app::TitleApp {
 public:
  NfsRivalsApp() : TitleApp("nfs_rivals", GetRecompiledModule()) {}

 protected:
  rex::Result<void> OnConfigure(rex::SettingsRegistry& settings) override {
    REX_TRY_VOID(settings.Register(rivals_settings_));
    for (const TitleSetting& setting : kTitleSettings) {
      REX_TRY_VOID(settings.SetText(rex::SettingLayer::kTitle, setting.name, setting.value));
    }
    if (const std::filesystem::path folder = FindInstallFolder(); !folder.empty()) {
      REX_TRY_VOID(settings.SetText(rex::SettingLayer::kTitle, "title.game_root",
                                    rex::string::PathToUTF8(folder / "extracted")));
      REX_TRY_VOID(
          settings.SetText(rex::SettingLayer::kTitle, "app.user_root", rex::string::PathToUTF8(folder / "user")));
    }
    return rex::Ok();
  }

  rex::Result<void> OnInit() override {
    // The engine's own options, see Scripts/Game/Configure.lua in Data/initfs_Xenon.
    std::string options;
    if (const i32 rate = rivals_settings_.frame_rate.Get(); rate > 30) {
      // With VSync on, the engine runs at half the rate of the display whatever its limits are. One tick for each frame, as on
      // the console. With two, a late frame moves the world and the camera twice as far, which looks jerky at any rate.
      // Drivers get a new pose after 0.02 s at the earliest. That is every frame of the console but only every second one here,
      // and between those they stay behind their cars, so that they flicker behind the windows.
      options = std::format(
          "-Client.VSyncEnable 0 -RenderDevice.VsyncEnable 0 -GameTime.MaxVariableFps {0} -GameTime.MaxSimFps {0} "
          "-GameTime.ForceSimRate {0} -GameTime.ClampTicks 1 -GameAnimation.TemporalLoddingFirstDeltaTime 0 ",
          rate);
    }
    if (rivals_settings_.better_graphics.Get()) {
      // Of the PC version's settings those that keep 60 fps on a Ryzen 5 5600H with an RTX 3050 Laptop. Mesh.GlobalLodScale,
      // WorldRender.CullScreenAreaScale and Mesh.ShadowDistanceScale cost the CPU 1 to 2 ms each. A larger
      // ShadowmapResolution breaks the shadows, and another MotionBlurQuality crashes.
      options +=
          "-WorldRender.DynamicEnvmapResolution 256 -WorldRender.SkyEnvmapResolution 256 "
          "-WorldRender.PlanarReflectionViewScale 0.4 -WorldRender.PlanarReflectionSkyCloudLayerEnable true "
          "-WorldRender.ShadowmapQuality QualityLevel_High -WorldRender.TransparencyShadowmapsEnable true "
          "-WorldRender.LightLodFadeArea 0.05 -WorldRender.LightLodMinArea 0.045 -VisualTerrain.LodScale 1 "
          "-VisualTerrain.MeshScatteringDistanceScaleFactor 1.3 -VisualTerrain.Decal3dFarDrawDistanceScaleFactor 1.7 ";
    }
    if (rivals_settings_.start_in_world.Get()) {
      // The -level of the engine fails in the retail game.
      options += "-Game.Level Levels/HP2/HP2 -Gameplay.SkipFirstIntroMovie true ";
    }
    return REX_SETTINGS().SetText(rex::SettingLayer::kTitle, "kernel.command_line",
                                  options + rivals_settings_.engine_options.Get());
  }

  rex::Result<void> OnTitleLaunch(rex::kernel::TitleRuntime& title) override {
    REX_TRY_VOID(TitleApp::OnTitleLaunch(title));
    return InstallHdContent(title);
  }

  void OnRun() override {
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    auto last_report = start;
    std::vector<ScriptStep> script = ParseScript(rivals_settings_.script.Get());
    while (RunFrame()) {
      const auto now = Clock::now();
      RunScript(script, std::chrono::duration<f64>(now - start).count());
      HoldButtons();
      if (const bool skip = rivals_settings_.skip_movies.Get(); skip || is_skipping_) {
        is_skipping_ = skip;
        SendKey(kSkipKey, skip);
      }
      if (now - last_report >= std::chrono::seconds(2)) {
        last_report = now;
        const rex::gpu::FrameStats stats = GetGraphics().GetFrameStats();
        const rex::apu::AudioStats audio = GetAudio().GetStats();
        REXHID_INFO("perf: {:.0f} fps, {:.1f} ms per frame, {} frames, sound {:.0f} ms late with {} gaps", stats.fps,
                    stats.frame_time_ms, stats.frame_count, audio.latency_us / 1000.0, audio.underruns);
      }
    }
  }

 private:
  /** Registers the HD content of the disc, which the console installs to its hard disk. It is read where it is. */
  rex::Result<void> InstallHdContent(rex::kernel::TitleRuntime& title) {
    auto& content = title.GetContentManager();
    if (std::ranges::any_of(content.ListInstalledPackages(kTitleId), [](const rex::xam::InstalledPackage& package) {
          return package.data.GetFileName() == kHdPackageName;
        })) {
      return rex::Ok();
    }
    const std::filesystem::path package = title.GetTitlePaths().game_root.Get() / "Content" /
                                          "0000000000000000" / "454109C6" / "00000002" / kHdPackageName;
    if (std::error_code ec; !std::filesystem::exists(package, ec)) {
      REXSYS_WARN("No HD content at '{}'", rex::string::PathToUTF8(package));
      return rex::Ok();
    }
    if (const auto result = content.InstallContent(package, {.extract = false}); !result) {
      return rex::Err(result.error());
    }
    REXSYS_INFO("Installed the HD content in place");
    return rex::Ok();
  }

  void RunScript(std::vector<ScriptStep>& script, f64 seconds) {
    if (script.empty()) {
      return;
    }
    TakeKeyboard();
    const bool is_on_road = rivals_settings_.is_on_road;
    if (is_on_road && road_start_ < 0.0) {
      road_start_ = seconds;
    }
    for (ScriptStep& step : script) {
      const f64 time = is_on_road ? seconds - road_start_ : seconds;
      const bool is_down = step.is_on_road == is_on_road && time >= step.start && time < step.end;
      if (is_down || step.is_down) {
        step.is_down = is_down;
        SendKey(step.key, is_down);
      }
    }
  }

  /** Holds the buttons that rivals.hold_file names now. */
  void HoldButtons() {
    const std::string path = rivals_settings_.hold_file.Get();
    if (path.empty()) {
      return;
    }
    TakeKeyboard();
    std::ifstream file(path);
    std::string held;
    std::getline(file, held);
    if (held.starts_with("at ")) {
      held.erase(held.find_last_not_of(' ') + 1);
      if (held.substr(3) != rivals_settings_.place.Get()) {
        (void)rivals_settings_.place.Set(held.substr(3));
      }
      return;
    }
    held = std::format(" {} ", held);
    for (size_t i = 0; i < kScriptButtons.size(); ++i) {
      const bool is_down = held.contains(std::format(" {} ", kScriptButtons[i].name));
      if (is_down != held_[i]) {
        held_[i] = is_down;
        SendKey(kScriptButtons[i].key, is_down);
      }
    }
  }

  /** Lets a test run have its keys also while somebody uses another window. The keyboard needs both, focus and capture. */
  void TakeKeyboard() {
    rex::InputEvent focus;
    focus.type = rex::InputEvent::Type::kFocusGained;
    GetInput().OnInputEvent(focus);
    GetInput().SetInputCaptured(true);
  }

  void SendKey(rex::VirtualKey key, bool is_down) {
    rex::InputEvent event;
    event.type = is_down ? rex::InputEvent::Type::kKeyDown : rex::InputEvent::Type::kKeyUp;
    event.key = key;
    GetInput().OnInputEvent(event);
  }

  RivalsSettings rivals_settings_;
  bool is_skipping_ = false;
  std::array<bool, kScriptButtons.size()> held_{};
  f64 road_start_ = -1.0; /**< When the player got a car, in the seconds of the script. */
};

REX_TITLE_APP(NfsRivalsApp)
