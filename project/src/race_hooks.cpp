#include <cstdlib>
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <immintrin.h>

#include <rex/hid/input_system.h>
#include <rex/input_keys.h>
#include <rex/kernel/guest_memory.h>
#include <rex/kernel/title_runtime.h>
#include <rex/logging/log_category.h>
#include <rex/ppc/context.h>
#include <rex/ppc/hook.h>
#include <rex/settings_registry.h>

#include "generated/main/nfs_rivals_main_funcs.h"

// The functions that nfs_rivals_manifest.toml calls in the middle of the game's code. RivalsiOS found the places.
namespace {

/** A pool of jobs is 128 bytes or larger, so pools beside each other have locks of their own. */
std::mutex& LockOfPool(const PPCRegister& pool) {
  static std::array<std::mutex, 64> locks;
  return locks[pool.u32 / 128 % locks.size()];
}

}  // namespace

void LockJobPool(PPCRegister& pool) {
  LockOfPool(pool).lock();
}

void UnlockJobPool(PPCRegister& pool) {
  LockOfPool(pool).unlock();
}

bool IsNull(PPCRegister& pointer) {
  return pointer.u32 == 0;
}

/** Whether a view (r22) has nothing to draw with, a pointer at +8. */
bool HasNoRenderContext(PPCRegister& view) {
  const auto* const memory = REX_GUEST_MEMORY();
  if (view.u32 == 0 || memory == nullptr) {
    return true;
  }
  const auto pointer = memory->Load<rex::be_u32>(view.u32 + 8);
  return !pointer.has_value() || static_cast<u32>(*pointer) == 0;
}

// Whether the movie of a MovieTexture (r3) is over or failed. The engine asks in every frame. While F6 is down, the flag
// that its player (+76) sets at the end of a movie (+64) is set early, so the engine goes on as after the whole movie.
REX_HOOK_RAW(sub_88808CA8) {
  const u32 texture = ctx.r3.u32;
  __imp__sub_88808CA8(ctx, base);
  const auto* input = REX_INPUT();
  if (ctx.r3.u32 != 0 || input == nullptr || !input->IsKeyDown(rex::VirtualKey::kF6)) {
    return;
  }
  // Two threads ask, and there is no player any more once the other one has seen the end.
  const u32 player = REX_LOAD_U32(texture + 76);
  if (player == 0) {
    return;
  }
  REXSYS_INFO("Skipping a movie");
  REX_STORE_U8(player + 64, 1);
  ctx.r3.u64 = 1;
}

// Reads a whole number of the player's statistics (r3) by its name (r4). The number of a tutorial is 0 before it is
// complete, 1 at its end and 2 after that. With both at 2 the game leaves out the choice of a side and all guides.
REX_HOOK_RAW(sub_88B1FEF8) {
  constexpr u32 kCopTutorialCompletion = 0x880BEDE8, kRacerTutorialCompletion = 0x880BEE00;
  const u32 name = ctx.r4.u32;
  __imp__sub_88B1FEF8(ctx, base);
  if (name == kCopTutorialCompletion || name == kRacerTutorialCompletion) {
    static const bool skip_tutorial = [] {
      const auto setting = REX_SETTINGS().Find("rivals.skip_tutorial");
      return setting && (*setting)->GetText() == "true";
    }();
    if (skip_tutorial) {
      ctx.r3.u64 = 2;
    }
  }
}

// Moves the clocks of the world, a list at +12 to +16 of r3, in every tick of the server. A clock has the hour at +56, and
// while the flag at +60 is set, it stays as it is.
REX_HOOK_RAW(sub_88DD69D0) {
  static rex::SettingBase* const setting = [] {
    const auto found = REX_SETTINGS().Find("rivals.time_of_day");
    return found ? *found : nullptr;
  }();
  const f64 hour = setting != nullptr ? std::atof(setting->GetText().c_str()) : -1.0;
  static bool was_held = false;
  const bool is_held = hour >= 0.0;
  if (is_held || was_held) {
    const u32 end = REX_LOAD_U32(ctx.r3.u32 + 16);
    for (u32 entry = REX_LOAD_U32(ctx.r3.u32 + 12); entry < end; entry += 4) {
      const u32 clock = REX_LOAD_U32(entry);
      REX_STORE_U8(clock + 60, is_held ? 1 : 0);
      if (is_held) {
        REX_STORE_U32(clock + 56, std::bit_cast<u32>(static_cast<f32>(hour)));
      }
    }
  }
  was_held = is_held;
  __imp__sub_88DD69D0(ctx, base);
}

// One turn of the loop in which Direct3D waits for the GPU, up to half of each frame. The console rests for 32 times 16
// cycles in it (db16cyc), of which nothing is left in the recompiled code.
REX_HOOK_RAW(sub_88FE23E8) {
  for (i32 i = 0; i < 32; ++i) {
    _mm_pause();
  }
  __imp__sub_88FE23E8(ctx, base);
}

// The vertex shader of particles makes light + sun * shadow of these two. In the shade only the light of the sky is left, and the dust of
// this game is dark brown, so it was black, and the stones in it were black squares on the road. Real dust scatters the light of the sun
// also into its shade. So a part of the sun is always there: nothing changes in the sun, and nothing glows at night.
namespace {

std::atomic<f32> particle_shade_light = 0.0f;

/** Reads a setting of this program as a number, or gives another one if there is no such setting. */
f32 ReadSetting(std::string_view name, f32 otherwise) {
  const auto setting = REX_SETTINGS().Find(name);
  return setting ? std::strtof((*setting)->GetText().c_str(), nullptr) : otherwise;
}

}  // namespace

void LightShadedParticle(PPCVRegister& light, PPCVRegister& sun) {
  const f32 part = particle_shade_light;
  // Vectors are stored backwards, so the first one is W, which is no color.
  for (size_t i = 1; i < 4; ++i) {
    light.f32[i] += part * sun.f32[i];
    sun.f32[i] -= part * sun.f32[i];
  }
}

// F7 brings the player to the start of the next race of the map and starts it with the AI racers.
namespace {

using Clock = std::chrono::steady_clock;

struct RaceLauncher {
  u32 address;
  u32 last_frame;
};

std::mutex race_mutex;
std::vector<RaceLauncher> race_launchers;
/** The race to start, or 0, and when. The road needs time to load. */
u32 next_launcher = 0;
Clock::time_point next_start;
u32 race_frame = 0;
/** The player as the client and the server of the game know them. */
std::atomic<u32> client_player = 0;
std::atomic<u32> server_player = 0;

/** A place on a grid is a matrix: right, up, forward, position. */
constexpr u32 kPlaceSize = 64, kPosition = 48;

/** Finds the last place on the grid of a race, or 0 if it has less than two. */
u32 FindLastGridPlace(u8* base, u32 launcher) {
  constexpr u32 kAiRacersTable = 0x881086A8;
  const u32 partners_end = REX_LOAD_U32(launcher + 404);
  for (u32 partner = REX_LOAD_U32(launcher + 400); partner < partners_end; partner += 4) {
    const u32 racers = REX_LOAD_U32(partner);
    if (racers != 0 && REX_LOAD_U32(racers) == kAiRacersTable) {
      const u32 grid = REX_LOAD_U32(racers + 20), grid_end = REX_LOAD_U32(racers + 24);
      return grid_end - grid < 2 * kPlaceSize ? 0 : grid_end - kPlaceSize;
    }
  }
  return 0;
}

/** Writes the place behind the last AI racer on the grid of a race. */
bool FindGridPlace(u8* base, u32 launcher, u32 place) {
  const u32 last = FindLastGridPlace(base, launcher);
  if (last == 0) {
    return false;
  }
  std::memcpy(base + place, base + last, kPlaceSize);
  for (u32 i = kPosition; i < kPosition + 12; i += 4) {
    const auto load = [&](u32 address) { return std::bit_cast<f32>(REX_LOAD_U32(address + i)); };
    REX_STORE_U32(place + i, std::bit_cast<u32>(2.0f * load(last) - load(last - kPlaceSize)));
  }
  return true;
}

/** Writes the place that a text names: position and the direction in the plane, "X Y Z FORWARD_X FORWARD_Z". */
bool ReadPlace(u8* base, const std::string& text, u32 place) {
  f32 x = 0.0f, y = 0.0f, z = 0.0f, forward_x = 0.0f, forward_z = 0.0f;
  if (std::sscanf(text.c_str(), "%f %f %f %f %f", &x, &y, &z, &forward_x, &forward_z) != 5) {
    return false;
  }
  const f32 matrix[] = {forward_z, 0.0f, -forward_x, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                        forward_x, 0.0f, forward_z,  0.0f, x,    y,    z,    1.0f};
  for (u32 i = 0; i < std::size(matrix); ++i) {
    REX_STORE_U32(place + 4 * i, std::bit_cast<u32>(matrix[i]));
  }
  return true;
}

/** Puts the player's car at the place that a function writes. Returns whether it is there. */
template <typename WritePlace>
bool MoveCar(PPCContext& ctx, u8* base, WritePlace write_place) {
  const PPCContext saved = ctx;
  constexpr u32 kFrameSize = 256;
  ctx.r1.u64 -= kFrameSize;
  const u32 place = ctx.r1.u32 + 128;
  // Finds the car of a player.
  ctx.r3.u64 = client_player;
  __imp__sub_88B602A0(ctx, base);
  const bool is_there = ctx.r3.u32 != 0 && write_place(place);
  if (is_there) {
    // Puts a car (r3) at a place (r4) with a speed (f1), as after a crash.
    ctx.r4.u64 = place;
    ctx.f1.f64 = 0.0;
    __imp__sub_88A7D318(ctx, base);
  }
  ctx = saved;
  return is_there;
}

}  // namespace

// Updates the launcher of a race (r3) in every tick of the server.
REX_HOOK_RAW(sub_88E17580) {
  const u32 launcher = ctx.r3.u32;
  bool is_due = false;
  {
    const std::scoped_lock lock(race_mutex);
    const auto known = std::ranges::find(race_launchers, launcher, &RaceLauncher::address);
    if (known != race_launchers.end()) {
      known->last_frame = race_frame;
    } else {
      race_launchers.push_back({launcher, race_frame});
    }
    if (launcher == next_launcher && Clock::now() >= next_start) {
      next_start += std::chrono::seconds(1);
      is_due = true;
    }
  }
  __imp__sub_88E17580(ctx, base);
  if (is_due && server_player != 0) {
    // What the server does when a player (r4) asks for this race.
    const PPCContext saved = ctx;
    ctx.r3.u64 = launcher;
    ctx.r4.u64 = server_player;
    __imp__sub_88E24960(ctx, base);
    // Finds the state of the launcher. It is still the first one if the player is in another race, which the game ends about
    // 40 s after the player has left its route.
    constexpr u32 kStates = 544, kIdleState = 556;
    ctx.r3.u64 = launcher + kStates;
    __imp__sub_8839B378(ctx, base);
    if (ctx.r3.u32 != launcher + kIdleState) {
      const std::scoped_lock lock(race_mutex);
      next_launcher = next_launcher == launcher ? 0 : next_launcher;
    }
    ctx = saved;
  }
}

// Finds the player at this machine among the players of the session (r3).
REX_HOOK_RAW(sub_88B3D640) {
  __imp__sub_88B3D640(ctx, base);
  if (ctx.r3.u32 == 0) {
    return;
  }
  client_player = ctx.r3.u32;
  // As in sub_88B602A0: the car, once there is one.
  static std::atomic<bool> is_on_road = false;
  const u32 car = REX_LOAD_U32(ctx.r3.u32 + 276);
  if (car != 0 && REX_LOAD_U32(car) != 0 && !is_on_road.exchange(true)) {
    REXSYS_INFO("The player is at {:08X}", client_player.load());  // For test programs that read the game's memory
    (void)REX_SETTINGS().Run("rivals.on_road", "");
  }
}

// Counts one more user of a player of the server (r3).
REX_HOOK_RAW(sub_88E40470) {
  const u32 player = ctx.r3.u32;
  if (const u32 state = REX_LOAD_U32(player + 392); state != 0 && REX_LOAD_U8(state + 1220) == 0) {
    server_player = player;  // Not driven by the AI
  }
  __imp__sub_88E40470(ctx, base);
}

// One turn of the main loop.
REX_HOOK_RAW(sub_883746C0) {
  static bool was_down = false;
  static size_t next_race = [] {
    const auto setting = REX_SETTINGS().Find("rivals.first_race");
    return setting ? static_cast<size_t>(std::atoi((*setting)->GetText().c_str()) - 1) : size_t{0};
  }();
  const auto* input = REX_INPUT();
  const bool is_down = input != nullptr && input->IsKeyDown(rex::VirtualKey::kF7);
  u32 launcher = 0;
  {
    const std::scoped_lock lock(race_mutex);
    ++race_frame;
    if (is_down && !was_down) {
      // Those of a level that is gone get no updates any more.
      std::erase_if(race_launchers, [](const RaceLauncher& race) { return race_frame - race.last_frame > 120; });
      // From west to east, so that a number always means the same race. The game makes them in any order.
      std::ranges::sort(race_launchers, {}, [base](const RaceLauncher& race) {
        const u32 place = FindLastGridPlace(base, race.address);
        return place != 0 ? std::bit_cast<f32>(REX_LOAD_U32(place + kPosition)) : 0.0f;
      });
      if (!race_launchers.empty()) {
        launcher = race_launchers[next_race++ % race_launchers.size()].address;
      }
    }
  }
  was_down = is_down;
  particle_shade_light = ReadSetting("rivals.particle_shade_light", 0.0f);
  static std::string last_place;
  if (const auto setting = REX_SETTINGS().Find("rivals.place"); setting && client_player != 0) {
    if (std::string text = (*setting)->GetText(); text != last_place) {
      last_place = std::move(text);
      MoveCar(ctx, base, [&](u32 place) { return ReadPlace(base, last_place, place); });
    }
  }
  if (launcher != 0 && client_player != 0 &&
      MoveCar(ctx, base, [&](u32 place) { return FindGridPlace(base, launcher, place); })) {
    REXSYS_INFO("Starting race {}", next_race);
    const std::scoped_lock lock(race_mutex);
    next_launcher = launcher;
    next_start = Clock::now() + std::chrono::seconds(4);
  }
  __imp__sub_883746C0(ctx, base);
}
