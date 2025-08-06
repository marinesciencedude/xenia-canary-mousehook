/**
 ******************************************************************************
 * Xenia : Xbox 360 Emulator Research Project                                 *
 ******************************************************************************
 * Copyright 2026 Xenia Canary. All rights reserved.                          *
 * Released under the BSD license - see LICENSE in the root for more details. *
 ******************************************************************************
 */

#include "xenia/hid/keyboard/keyboard_input_driver.h"

#include "xenia/base/logging.h"
#include "xenia/base/platform_win.h"
#include "xenia/base/system.h"
#include "xenia/hid/hid_flags.h"
#include "xenia/hid/input.h"
#include "xenia/hid/input_system.h"
#include "xenia/ui/virtual_key.h"
#include "xenia/ui/window.h"

#include "xenia/hid/keyboard/hookables/CallOfDuty.h"
#include "xenia/hid/keyboard/hookables/Crackdown2.h"
#include "xenia/hid/keyboard/hookables/DeadRising.h"
#include "xenia/hid/keyboard/hookables/Farcry.h"
#include "xenia/hid/keyboard/hookables/GearsOfWars.h"
#include "xenia/hid/keyboard/hookables/JustCause.h"
#include "xenia/hid/keyboard/hookables/Minecraft.h"
#include "xenia/hid/keyboard/hookables/PerfectDarkZero.h"
#include "xenia/hid/keyboard/hookables/RDR.h"
#include "xenia/hid/keyboard/hookables/SaintsRow1.h"
#include "xenia/hid/keyboard/hookables/SaintsRow2.h"
#include "xenia/hid/keyboard/hookables/SourceEngine.h"
#include "xenia/hid/keyboard/hookables/goldeneye.h"
#include "xenia/hid/keyboard/hookables/halo3.h"

DEFINE_bool(invert_y, false, "Invert mouse Y axis", "MouseHook");
DEFINE_bool(invert_x, false, "Invert mouse X axis", "MouseHook");
DEFINE_bool(swap_wheel, false,
            "Swaps binds for wheel, so wheel up will go to next weapon & down "
            "will go to prev, also changes the weapon wheel & map zoom "
            "direction in Saints Row 1.",
            "MouseHook");

DEFINE_bool(internal_hook, true,
            "Uses better hooking technique that produces better mouse "
            "injection results (currently only for Saints Row 1)",
            "MouseHook");

DEFINE_double(sensitivity, 1, "Mouse sensitivity", "MouseHook");
DEFINE_double(
    fov_sensitivity, 0.9,
    "Mouse scale when FOV is lowered (Currently for COD, DR, RDR & UE3 Games)",
    "MouseHook");

DEFINE_double(menu_sensitivity, 0.5f,
              "(GoldenEye/Saints Row 1) Mouse sensitivity when in menus",
              "MouseHook");

DEFINE_double(right_stick_hold_time_workaround, 33,
              "For games that move the right stick alongside the mouse, this "
              "declares how long to hold in that direction when mouse movement "
              "is detected. (Currently Saints Row 1&2 & Gears Of Wars series)",
              "MouseHook");

DEFINE_int32(
    ue3_use_timer_to_hook_workaround, 0,
    "(in non-decimal seconds) Wait a set of amount of time before hooking into "
    "Unreal Engine 3, do not change this unless UE3 games crash. 0 is disabled "
    "and relies on when intro finishes loading.",
    "MouseHook");

DEFINE_bool(use_right_stick_workaround_gears1and2, true,
            "(Gears) Enables the use of the RS workaround for Gears 1 and 2. "
            "Recommended for Gears 3 & Judgement.",
            "MouseHook");

DEFINE_bool(use_right_stick_workaround, true,
            "Enables the use of the RS workaround for games that use it. "
            "Always enabled for Saints Row 2.",
            "MouseHook");
DEFINE_bool(
    disable_autoaim, true,
    "Disable autoaim in games that support it (currently GE,PD,SR and COD)",
    "MouseHook");
DEFINE_double(source_sniper_sensitivity, 0, "Source Sniper Sensitivity",
              "MouseHook");
DEFINE_int32(walk_orthogonal, 22800,
             "Joystick movement for forward/backward/left/right shiftwalking, "
             "default 22800 equates to 134.99 h.u./s",
             "MouseHook");
DEFINE_int32(walk_diagonal, 18421,
             "Joystick movement for diagonal shiftwalking, default 18421 "
             "equates to 134.99 h.u./s",
             "MouseHook");
DEFINE_bool(rdr_turbo_gallop_horse, false,
            "(Red Dead Redemption) Enables turbo galloping for horses and "
            "coaches in Red Dead "
            "Redemption (Bound to Modifier same as Turbo sprint)",
            "MouseHook");
DEFINE_bool(
    rdr_snappy_wheel, true,
    "(Red Dead Redemption) Snaps the Weapon Wheel in 45 degree increments",
    "MouseHook");

#define XE_HID_KEYBOARD_BINDING(button, description, cvar_name, \
                                cvar_default_value)             \
  DEFINE_string(cvar_name, cvar_default_value,                  \
                "List of keys to bind to " description          \
                ", separated by spaces",                        \
                "HID.Key")
#include "keyboard_binding_table.inc"
#undef XE_HID_KEYBOARD_BINDING

DEFINE_int32(keyboard_mode, 1,
             "Allows user do specify keyboard working mode. Possible values: 0 "
             "- Disabled, 1 - Enabled, 2 - Passthrough. Passthrough requires "
             "controller being connected!",
             "HID");

DEFINE_int32(
    keyboard_user_index, 0,
    "Controller port that keyboard emulates. [0, 3] - Keyboard is assigned to "
    "selected slot. Passthrough does not require assigning slot.",
    "HID");

namespace xe {
namespace hid {
namespace keyboard {
using namespace xe::string_util;

uint8_t KeyboardInputDriver::VirtualKeyToHIDUsage(uint16_t vk) const {
  // Letters: contiguous in both VK and HID space
  if (vk >= 'A' && vk <= 'Z') {
    return vk - 'A' + 0x04;
  }

  // Digits 1-9 (0 is irregular: 0x27)
  if (vk >= '1' && vk <= '9') {
    return vk - '1' + 0x1E;
  }

  // F1-F12
  if (vk >= static_cast<uint16_t>(ui::VirtualKey::kF1) &&
      vk <= static_cast<uint16_t>(ui::VirtualKey::kF12)) {
    return vk - static_cast<uint16_t>(ui::VirtualKey::kF1) + 0x3A;
  }

  // F13-F24
  if (vk >= static_cast<uint16_t>(ui::VirtualKey::kF13) &&
      vk <= static_cast<uint16_t>(ui::VirtualKey::kF24)) {
    return vk - static_cast<uint16_t>(ui::VirtualKey::kF13) + 0x68;
  }

  // Numpad 1-9 (0 is irregular: 0x62)
  if (vk >= static_cast<uint16_t>(ui::VirtualKey::kNumpad1) &&
      vk <= static_cast<uint16_t>(ui::VirtualKey::kNumpad9)) {
    return vk - static_cast<uint16_t>(ui::VirtualKey::kNumpad1) + 0x59;
  }

  // Modifiers (Left side starts at 0xE0, Right at 0xE4)
  if (vk >= static_cast<uint16_t>(ui::VirtualKey::kLControl) &&
      vk <= static_cast<uint16_t>(ui::VirtualKey::kLWin)) {
    return vk - static_cast<uint16_t>(ui::VirtualKey::kLControl) + 0xE0;
  }
  if (vk >= static_cast<uint16_t>(ui::VirtualKey::kRControl) &&
      vk <= static_cast<uint16_t>(ui::VirtualKey::kRWin)) {
    return vk - static_cast<uint16_t>(ui::VirtualKey::kRControl) + 0xE4;
  }

  switch (vk) {
    case '0':
      return 0x27;
    case static_cast<uint16_t>(ui::VirtualKey::kReturn):
      return 0x28;
    case static_cast<uint16_t>(ui::VirtualKey::kEscape):
      return 0x29;
    case static_cast<uint16_t>(ui::VirtualKey::kBack):
      return 0x2A;
    case static_cast<uint16_t>(ui::VirtualKey::kTab):
      return 0x2B;
    case static_cast<uint16_t>(ui::VirtualKey::kSpace):
      return 0x2C;
    case static_cast<uint16_t>(ui::VirtualKey::kOemMinus):
      return 0x2D;
    case static_cast<uint16_t>(ui::VirtualKey::kOemPlus):
      return 0x2E;
    case static_cast<uint16_t>(ui::VirtualKey::kOem4):
      return 0x2F;
    case static_cast<uint16_t>(ui::VirtualKey::kOem6):
      return 0x30;
    case static_cast<uint16_t>(ui::VirtualKey::kOem5):
      return 0x31;
    case static_cast<uint16_t>(ui::VirtualKey::kOem1):
      return 0x33;
    case static_cast<uint16_t>(ui::VirtualKey::kOem7):
      return 0x34;
    case static_cast<uint16_t>(ui::VirtualKey::kOem3):
      return 0x35;
    case static_cast<uint16_t>(ui::VirtualKey::kOemComma):
      return 0x36;
    case static_cast<uint16_t>(ui::VirtualKey::kOemPeriod):
      return 0x37;
    case static_cast<uint16_t>(ui::VirtualKey::kOem2):
      return 0x38;
    case static_cast<uint16_t>(ui::VirtualKey::kCapital):
      return 0x39;
    case static_cast<uint16_t>(ui::VirtualKey::kSnapshot):
      return 0x46;
    case static_cast<uint16_t>(ui::VirtualKey::kScroll):
      return 0x47;
    case static_cast<uint16_t>(ui::VirtualKey::kPause):
      return 0x48;
    case static_cast<uint16_t>(ui::VirtualKey::kInsert):
      return 0x49;
    case static_cast<uint16_t>(ui::VirtualKey::kHome):
      return 0x4A;
    case static_cast<uint16_t>(ui::VirtualKey::kPrior):
      return 0x4B;
    case static_cast<uint16_t>(ui::VirtualKey::kDelete):
      return 0x4C;
    case static_cast<uint16_t>(ui::VirtualKey::kEnd):
      return 0x4D;
    case static_cast<uint16_t>(ui::VirtualKey::kNext):
      return 0x4E;
    case static_cast<uint16_t>(ui::VirtualKey::kRight):
      return 0x4F;
    case static_cast<uint16_t>(ui::VirtualKey::kLeft):
      return 0x50;
    case static_cast<uint16_t>(ui::VirtualKey::kDown):
      return 0x51;
    case static_cast<uint16_t>(ui::VirtualKey::kUp):
      return 0x52;
    case static_cast<uint16_t>(ui::VirtualKey::kNumLock):
      return 0x53;
    case static_cast<uint16_t>(ui::VirtualKey::kDivide):
      return 0x54;
    case static_cast<uint16_t>(ui::VirtualKey::kMultiply):
      return 0x55;
    case static_cast<uint16_t>(ui::VirtualKey::kSubtract):
      return 0x56;
    case static_cast<uint16_t>(ui::VirtualKey::kAdd):
      return 0x57;
    case static_cast<uint16_t>(ui::VirtualKey::kNumpad0):
      return 0x62;
    case static_cast<uint16_t>(ui::VirtualKey::kDecimal):
      return 0x63;
    case static_cast<uint16_t>(ui::VirtualKey::kApps):
      return 0x65;
    default:
      break;
  }
  return 0x00;
}

bool KeyboardInputDriver::IsPassthroughEnabled() {
  return static_cast<KeyboardMode>(cvars::keyboard_mode) ==
         KeyboardMode::Passthrough;
}

bool KeyboardInputDriver::IsKeyboardForUserEnabled(uint32_t user_index) {
  if (static_cast<KeyboardMode>(cvars::keyboard_mode) !=
      KeyboardMode::Enabled) {
    return false;
  }

  return cvars::keyboard_user_index == user_index;
}

static const std::unordered_map<std::string, uint64_t> kXInputButtons = {
    {"up", XINPUT_BIND_UP},
    {"down", XINPUT_BIND_DOWN},
    {"left", XINPUT_BIND_LEFT},
    {"right", XINPUT_BIND_RIGHT},

    {"start", XINPUT_BIND_START},
    {"back", XINPUT_BIND_BACK},

    {"ls", XINPUT_BIND_LS},
    {"rs", XINPUT_BIND_RS},

    {"lb", XINPUT_BIND_LB},
    {"rb", XINPUT_BIND_RB},

    {"a", XINPUT_BIND_A},
    {"b", XINPUT_BIND_B},
    {"x", XINPUT_BIND_X},
    {"y", XINPUT_BIND_Y},

    {"lt", XINPUT_BIND_LEFT_TRIGGER},
    {"rt", XINPUT_BIND_RIGHT_TRIGGER},

    {"ls-up", XINPUT_BIND_LS_UP},
    {"ls-down", XINPUT_BIND_LS_DOWN},
    {"ls-left", XINPUT_BIND_LS_LEFT},
    {"ls-right", XINPUT_BIND_LS_RIGHT},

    {"rs-up", XINPUT_BIND_RS_UP},
    {"rs-down", XINPUT_BIND_RS_DOWN},
    {"rs-left", XINPUT_BIND_RS_LEFT},
    {"rs-right", XINPUT_BIND_RS_RIGHT},

    {"modifier", XINPUT_BIND_MODIFIER},

    {"weapon1", XINPUT_BIND_WEAPON1},
    {"weapon2", XINPUT_BIND_WEAPON2},
    {"weapon3", XINPUT_BIND_WEAPON3},
    {"weapon4", XINPUT_BIND_WEAPON4},
    {"weapon5", XINPUT_BIND_WEAPON5},
    {"weapon6", XINPUT_BIND_WEAPON6},
    {"weapon7", XINPUT_BIND_WEAPON7},
    {"weapon8", XINPUT_BIND_WEAPON8},
    {"weapon9", XINPUT_BIND_WEAPON9},
    {"weapon10", XINPUT_BIND_WEAPON10}};
// Lookup the value of key string
static const std::map<std::string, ui::VirtualKey> kKeyMap = {
    {"lclick", ui::VirtualKey::kLButton},
    {"lmouse", ui::VirtualKey::kLButton},
    {"mouse1", ui::VirtualKey::kLButton},
    {"rclick", ui::VirtualKey::kRButton},
    {"rmouse", ui::VirtualKey::kRButton},
    {"mouse2", ui::VirtualKey::kRButton},
    {"mclick", ui::VirtualKey::kMButton},
    {"mmouse", ui::VirtualKey::kMButton},
    {"mouse3", ui::VirtualKey::kMButton},
    {"mouse4", ui::VirtualKey::kXButton1},
    {"mouse5", ui::VirtualKey::kXButton2},
    {"mwheelup", ui::VirtualKey::kMWheelUp},
    {"mwheeldown", ui::VirtualKey::kMWheelDown},

    {"control", ui::VirtualKey::kLControl},
    {"ctrl", ui::VirtualKey::kLControl},
    {"alt", ui::VirtualKey::kLMenu},
    {"lcontrol", ui::VirtualKey::kLControl},
    {"lctrl", ui::VirtualKey::kLControl},
    {"lalt", ui::VirtualKey::kLMenu},
    {"rcontrol", ui::VirtualKey::kRControl},
    {"rctrl", ui::VirtualKey::kRControl},
    {"altgr", ui::VirtualKey::kRMenu},
    {"ralt", ui::VirtualKey::kRMenu},
    {"capslock", ui::VirtualKey::kCapital},

    {"lshift", ui::VirtualKey::kLShift},
    {"shift", ui::VirtualKey::kLShift},
    {"rshift", ui::VirtualKey::kRShift},

    {"backspace", ui::VirtualKey::kBack},
    {"down", ui::VirtualKey::kDown},
    {"left", ui::VirtualKey::kLeft},
    {"right", ui::VirtualKey::kRight},
    {"up", ui::VirtualKey::kUp},
    {"delete", ui::VirtualKey::kDelete},
    {"end", ui::VirtualKey::kEnd},
    {"escape", ui::VirtualKey::kEscape},
    {"home", ui::VirtualKey::kHome},
    {"pgdown", ui::VirtualKey::kNext},
    {"pgup", ui::VirtualKey::kPrior},
    {"return", ui::VirtualKey::kReturn},
    {"enter", ui::VirtualKey::kReturn},
    {"renter", ui::VirtualKey::kSeparator},
    {"space", ui::VirtualKey::kSpace},
    {"tab", ui::VirtualKey::kTab},
    {"f1", ui::VirtualKey::kF1},
    {"f2", ui::VirtualKey::kF2},
    {"f3", ui::VirtualKey::kF3},
    {"f4", ui::VirtualKey::kF4},
    {"f5", ui::VirtualKey::kF5},
    {"f6", ui::VirtualKey::kF6},
    {"f7", ui::VirtualKey::kF7},
    {"f8", ui::VirtualKey::kF8},
    {"f9", ui::VirtualKey::kF9},
    {"f10", ui::VirtualKey::kF10},
    {"f11", ui::VirtualKey::kF11},
    {"f12", ui::VirtualKey::kF12},
    {"f13", ui::VirtualKey::kF13},
    {"f14", ui::VirtualKey::kF14},
    {"f15", ui::VirtualKey::kF15},
    {"f16", ui::VirtualKey::kF16},
    {"f17", ui::VirtualKey::kF17},
    {"f18", ui::VirtualKey::kF18},
    {"f19", ui::VirtualKey::kF19},
    {"f20", ui::VirtualKey::kF10},
    {"num0", ui::VirtualKey::kNumpad0},
    {"num1", ui::VirtualKey::kNumpad1},
    {"num2", ui::VirtualKey::kNumpad2},
    {"num3", ui::VirtualKey::kNumpad3},
    {"num4", ui::VirtualKey::kNumpad4},
    {"num5", ui::VirtualKey::kNumpad5},
    {"num6", ui::VirtualKey::kNumpad6},
    {"num7", ui::VirtualKey::kNumpad7},
    {"num8", ui::VirtualKey::kNumpad8},
    {"num9", ui::VirtualKey::kNumpad9},
    {"num+", ui::VirtualKey::kAdd},
    {"num-", ui::VirtualKey::kSubtract},
    {"num*", ui::VirtualKey::kMultiply},
    {"num/", ui::VirtualKey::kDivide},
    {"num.", ui::VirtualKey::kDecimal},
    {"numenter", ui::VirtualKey::kSeparator},
    {";", ui::VirtualKey::kOem1},
    {":", ui::VirtualKey::kOem1},
    {"=", ui::VirtualKey::kOemPlus},
    {"+", ui::VirtualKey::kOemPlus},
    {",", ui::VirtualKey::kOemComma},
    {"<", ui::VirtualKey::kOemComma},
    {"-", ui::VirtualKey::kOemMinus},
    {"_", ui::VirtualKey::kOemMinus},
    {".", ui::VirtualKey::kOemPeriod},
    {">", ui::VirtualKey::kOemPeriod},
    {"/", ui::VirtualKey::kOem2},
    {"?", ui::VirtualKey::kOem2},
    {"'", ui::VirtualKey::kOem3},  // uk keyboard
    {"@", ui::VirtualKey::kOem3},  // uk keyboard
    {"[", ui::VirtualKey::kOem4},
    {"{", ui::VirtualKey::kOem4},
    {"\\", ui::VirtualKey::kOem5},
    {"|", ui::VirtualKey::kOem5},
    {"]", ui::VirtualKey::kOem6},
    {"}", ui::VirtualKey::kOem6},
    {"#", ui::VirtualKey::kOem7},  // uk keyboard
    {"\"", ui::VirtualKey::kOem7},
    {"`", ui::VirtualKey::kOem8},  // uk keyboard, no idea what this is on US..
};

void KeyboardInputDriver::ParseKeyBinding(
    ui::VirtualKey output_key, const std::string_view description,
    const std::string_view source_tokens) {
  for (const std::string_view source_token :
       utf8::split(source_tokens, " ", true)) {
    KeyBinding key_binding;
    key_binding.output_key = output_key;

    std::string_view token = source_token;

    if (utf8::starts_with(token, "_")) {
      key_binding.lowercase = true;
      token = token.substr(1);
    } else if (utf8::starts_with(token, "^")) {
      key_binding.uppercase = true;
      token = token.substr(1);
    }

    if (utf8::starts_with(token, "0x")) {
      token = token.substr(2);
      key_binding.input_key = static_cast<ui::VirtualKey>(
          string_util::from_string<uint16_t>(token, true));
    } else if (token.size() == 1 && (token[0] >= 'A' && token[0] <= 'Z') ||
               (token[0] >= '0' && token[0] <= '9')) {
      key_binding.input_key = static_cast<ui::VirtualKey>(token[0]);
    }

    if (key_binding.input_key == ui::VirtualKey::kNone) {
      XELOGW(
          "keyboard: failed to parse binding \"{}\" for controller input {}.",
          source_token, description);
      continue;
    }

    key_bindings_.push_back(key_binding);
    XELOGI("keyboard: \"{}\" binds key 0x{:X} to controller input {}.",
           source_token, static_cast<uint16_t>(key_binding.input_key),
           description);
  }
}

uint64_t KeyboardInputDriver::ParseButtonCombination(const char* combo) {
  size_t len = strlen(combo);

  uint64_t retval = 0;
  std::string cur_token;

  // Parse combo tokens into buttons bitfield (tokens seperated by any
  // non-alphabetical char, eg. +)
  for (size_t i = 0; i < len; i++) {
    char c = combo[i];

    if (!isalpha(c) && !isdigit(c) && c != '-') {
      if (cur_token.length() && kXInputButtons.count(cur_token)) {
        retval |= kXInputButtons.at(cur_token);
      }

      cur_token.clear();
      continue;
    }
    cur_token += ::tolower(c);
  }

  if (cur_token.length() && kXInputButtons.count(cur_token)) {
    retval |= kXInputButtons.at(cur_token);
  }

  return retval;
}

void KeyboardInputDriver::ParseCustomKeyBinding(
    const std::string_view bindings_file) {
  if (!std::filesystem::exists(bindings_file)) {
    xe::ShowSimpleMessageBox(xe::SimpleMessageBoxType::Warning,
                             "Xenia failed to load bindings.ini file, "
                             "MouseHook won't have any keys bound!");
    return;
  }

  // Read bindings file if it exists
  std::ifstream binds(bindings_file.data());

  std::string cur_section = "default";
  uint32_t title_id = 0;
  std::vector<uint32_t> title_ids;
  std::vector<uint32_t> prev_title_ids = {0};
  std::string cur_type = "Default";

  std::map<ui::VirtualKey, uint64_t> cur_binds;
  std::map<std::string, std::map<ui::VirtualKey, uint64_t>> cur_title_binds;

  std::string line;
  while (std::getline(binds, line)) {
    line = trim(line);
    if (!line.length()) {
      continue;  // blank line
    }
    if (line[0] == ';') {
      continue;  // comment
    }

    if (line.length() >= 3 && line[0] == '[' &&
        line[line.length() - 1] == ']') {
      // New section
      if (cur_binds.size() > 0) {
        cur_title_binds.emplace(cur_type, cur_binds);
        cur_binds.clear();
      }

      cur_section = line.substr(1, line.length() - 2);
      auto sep = cur_section.find_first_of(' ');
      if (sep >= 0) {
        cur_section = cur_section.substr(0, sep);
      }

      title_id = std::stoul(cur_section, nullptr, 16);
      title_ids.clear();
      title_ids.push_back(title_id);

      if (cur_section.find(',') != cur_section.npos) {
        int64_t num = std::ranges::count(cur_section, ',');
        for (int i = 0; i < num; i++) {
          cur_section = cur_section.substr(9);
          title_ids.push_back(std::stoul(cur_section, nullptr, 16));
        }
      }

      if (prev_title_ids != title_ids) {
        if (prev_title_ids.size() == 1) {
          key_binds_.emplace(prev_title_ids[0], cur_title_binds);
        } else {
          for (auto& id : prev_title_ids) {
            key_binds_.emplace(id, cur_title_binds);
          }
        }
        cur_title_binds.clear();
        prev_title_ids = title_ids;
      }

      cur_section = line.substr(sep + 2, line.length() - 2);
      auto divider = cur_section.find_first_of('-');
      if (divider > 0) {
        cur_type = cur_section.substr(0, divider - 1);
      } else {
        cur_type =
            "Default";  // backwards compatibility with old section headers
      }

      continue;
    }

    // Not a section, must be bind
    auto sep = line.find_last_of('=');
    if (sep < 0) {
      continue;  // invalid
    }

    auto key_str = trim(line.substr(0, sep));
    auto val_str = trim(line.substr(sep + 1));

    // key tolower
    std::transform(key_str.begin(), key_str.end(), key_str.begin(),
                   [](unsigned char c) { return std::tolower(c); });

    // Parse key
    ui::VirtualKey key = ui::VirtualKey::kNone;

    if (kKeyMap.count(key_str)) {
      key = kKeyMap.at(key_str);
    } else if (key_str.length() == 1 &&
               (isalpha(key_str[0]) || isdigit(key_str[0]))) {
      key = static_cast<ui::VirtualKey>(toupper(key_str[0]));
    }

    if (key == ui::VirtualKey::kNone) {
      continue;  // unknown key
    }

    // Parse value
    auto const value = ParseButtonCombination(val_str.c_str());
    cur_binds.emplace(key, value);
  }
}

KeyboardInputDriver::KeyboardInputDriver(xe::ui::Window* window,
                                         size_t window_z_order)
    : InputDriver(window, window_z_order), window_input_listener_(*this) {
#define XE_HID_KEYBOARD_BINDING(button, description, cvar_name,        \
                                cvar_default_value)                    \
  ParseKeyBinding(xe::ui::VirtualKey::kXInputPad##button, description, \
                  cvars::cvar_name);
#include "keyboard_binding_table.inc"
#undef XE_HID_KEYBOARD_BINDING

  // Register our supported hookable games
  hookable_games_.push_back(std::move(std::make_unique<GoldeneyeGame>()));
  hookable_games_.push_back(std::move(std::make_unique<Halo3Game>()));
  hookable_games_.push_back(std::move(std::make_unique<SourceEngine>()));
  hookable_games_.push_back(std::move(std::make_unique<Crackdown2Game>()));
  hookable_games_.push_back(std::move(std::make_unique<SaintsRow2Game>()));
  hookable_games_.push_back(std::move(std::make_unique<SaintsRow1Game>()));
  hookable_games_.push_back(std::move(std::make_unique<JustCauseGame>()));
  hookable_games_.push_back(
      std::move(std::make_unique<RedDeadRedemptionGame>()));
  hookable_games_.push_back(std::move(std::make_unique<FarCryGame>()));
  hookable_games_.push_back(std::move(std::make_unique<GearsOfWarsGame>()));
  hookable_games_.push_back(std::move(std::make_unique<DeadRisingGame>()));
  hookable_games_.push_back(std::move(std::make_unique<CallOfDutyGame>()));
  hookable_games_.push_back(std::move(std::make_unique<PerfectDarkZeroGame>()));
  hookable_games_.push_back(std::move(std::make_unique<MinecraftGame>()));

  auto path = std::filesystem::current_path() / "bindings.ini";

  ParseCustomKeyBinding(path.string());

  window->AddInputListener(&window_input_listener_, window_z_order);
}

KeyboardInputDriver::~KeyboardInputDriver() {
  window()->RemoveInputListener(&window_input_listener_);
}

X_STATUS KeyboardInputDriver::Setup() { return X_STATUS_SUCCESS; }

X_RESULT KeyboardInputDriver::GetCapabilities(uint32_t user_index,
                                              uint32_t flags,
                                              X_INPUT_CAPABILITIES* out_caps) {
  if (!IsKeyboardForUserEnabled(user_index) && !IsPassthroughEnabled()) {
    return X_ERROR_DEVICE_NOT_CONNECTED;
  }

  if (IsPassthroughEnabled()) {
    out_caps->type = X_INPUT_DEVTYPE::XINPUT_DEVTYPE_KEYBOARD;
    out_caps->sub_type = X_INPUT_DEVSUBTYPE::XINPUT_DEVSUBTYPE_USB_KEYBOARD;
    return X_ERROR_SUCCESS;
  }

  out_caps->type = X_INPUT_DEVTYPE::XINPUT_DEVTYPE_GAMEPAD;
  out_caps->sub_type = X_INPUT_DEVSUBTYPE::XINPUT_DEVSUBTYPE_GAMEPAD;
  out_caps->flags = 0;
  out_caps->gamepad.buttons = 0xFFFF;
  out_caps->gamepad.left_trigger = 0xFF;
  out_caps->gamepad.right_trigger = 0xFF;
  out_caps->gamepad.thumb_lx = (int16_t)0xFFFFu;
  out_caps->gamepad.thumb_ly = (int16_t)0xFFFFu;
  out_caps->gamepad.thumb_rx = (int16_t)0xFFFFu;
  out_caps->gamepad.thumb_ry = (int16_t)0xFFFFu;
  out_caps->vibration.left_motor_speed = 0;
  out_caps->vibration.right_motor_speed = 0;
  return X_ERROR_SUCCESS;
}

X_RESULT KeyboardInputDriver::GetState(uint32_t user_index,
                                       X_INPUT_STATE* out_state) {
  if (!IsKeyboardForUserEnabled(user_index)) {
    return X_ERROR_DEVICE_NOT_CONNECTED;
  }

  packet_number_++;

  uint16_t buttons = 0;
  uint8_t left_trigger = 0;
  uint8_t right_trigger = 0;
  int16_t thumb_lx = 0;
  int16_t thumb_ly = 0;
  int16_t thumb_rx = 0;
  int16_t thumb_ry = 0;
  bool modifier_pressed = false;
  bool weapon_switch = false;
  int weapon = 0;

  RawInputState state;

  if (window()->HasFocus() && is_active()) {
    {
      while (!mouse_events_.empty()) {
        MouseEvent* mouse = &mouse_events_.front();

        if (mouse != nullptr) {
          state.mouse.x_delta += mouse->x_delta;
          state.mouse.y_delta += mouse->y_delta;
          state.mouse.wheel_delta += mouse->wheel_delta;
          mouse_events_.pop();
        }
      }
    }

    for (int i = 0; i < sizeof(key_states_); i++) {
      if (key_states_[i]) {
        std::map<ui::VirtualKey, uint64_t> binds;

        if (key_binds_.find(title_id) == key_binds_.end()) {
          binds = key_binds_.at(0).at("Default");
        } else {
          if (key_binds_.at(title_id).size() > 1) {
            bool contextual_binds = false;
            for (auto& game : hookable_games_) {
              if (game->IsGameSupported(title_version)) {
                binds = key_binds_.at(title_id).at(game->ChooseBinds());
                contextual_binds = true;
                break;
              }
            }
            if (!contextual_binds) {
              binds = key_binds_.at(title_id).at("Default");
            }
          } else {
            binds = key_binds_.at(title_id).at("Default");
          }
        }

        const auto vk_key = static_cast<ui::VirtualKey>(i);

        if (!binds.count(vk_key)) {
          continue;
        }

        const auto binding = binds.at(vk_key);

        buttons |= (binding & XINPUT_BUTTONS_MASK);

        if (binding & XINPUT_BIND_LEFT_TRIGGER) {
          left_trigger = 0xFF;
        }

        if (binding & XINPUT_BIND_RIGHT_TRIGGER) {
          right_trigger = 0xFF;
        }

        if (binding & XINPUT_BIND_LS_UP) {
          thumb_ly = SHRT_MAX;
        }
        if (binding & XINPUT_BIND_LS_DOWN) {
          thumb_ly = SHRT_MIN;
        }
        if (binding & XINPUT_BIND_LS_LEFT) {
          thumb_lx = SHRT_MIN;
        }
        if (binding & XINPUT_BIND_LS_RIGHT) {
          thumb_lx = SHRT_MAX;
        }

        if (binding & XINPUT_BIND_RS_UP) {
          thumb_ry = SHRT_MAX;
        }
        if (binding & XINPUT_BIND_RS_DOWN) {
          thumb_ry = SHRT_MIN;
        }
        if (binding & XINPUT_BIND_RS_LEFT) {
          thumb_rx = SHRT_MIN;
        }
        if (binding & XINPUT_BIND_RS_RIGHT) {
          thumb_rx = SHRT_MAX;
        }

        if (binding & XINPUT_BIND_MODIFIER) {
          modifier_pressed = true;
        }

        if (binding & XINPUT_BIND_WEAPON1) {
          weapon_switch = true;
          weapon = 1;
        }
        if (binding & XINPUT_BIND_WEAPON2) {
          weapon_switch = true;
          weapon = 2;
        }
        if (binding & XINPUT_BIND_WEAPON3) {
          weapon_switch = true;
          weapon = 3;
        }
        if (binding & XINPUT_BIND_WEAPON4) {
          weapon_switch = true;
          weapon = 4;
        }
        if (binding & XINPUT_BIND_WEAPON5) {
          weapon_switch = true;
          weapon = 5;
        }
        if (binding & XINPUT_BIND_WEAPON6) {
          weapon_switch = true;
          weapon = 6;
        }
        if (binding & XINPUT_BIND_WEAPON7) {
          weapon_switch = true;
          weapon = 7;
        }
        if (binding & XINPUT_BIND_WEAPON8) {
          weapon_switch = true;
          weapon = 8;
        }
        if (binding & XINPUT_BIND_WEAPON9) {
          weapon_switch = true;
          weapon = 9;
        }
        if (binding & XINPUT_BIND_WEAPON10) {
          weapon_switch = true;
          weapon = 10;
        }
      }
    }
  } else {  // So keys don't get 'stuck' if they were held previously when
            // tabbing in and out from the window
    memset(key_states_, 0, 256);
    mouse_events_ = {};
  }

  out_state->packet_number = packet_number_;
  out_state->gamepad.buttons = buttons;
  out_state->gamepad.left_trigger = left_trigger;
  out_state->gamepad.right_trigger = right_trigger;
  out_state->gamepad.thumb_lx = thumb_lx;
  out_state->gamepad.thumb_ly = thumb_ly;
  out_state->gamepad.thumb_rx = thumb_rx;
  out_state->gamepad.thumb_ry = thumb_ry;

  // Check if we have any hooks/injections for the current game
  bool game_modifier_handled = false;
  if (title_id) {
    for (auto& game : hookable_games_) {
      if (game->IsGameSupported(title_version)) {
        game->DoHooks(user_index, state, out_state);
        if (modifier_pressed) {
          game_modifier_handled =
              game->ModifierKeyHandler(user_index, state, out_state);
        }
        if (weapon_switch) {
          game->WeaponSwitchHandler(user_index, state, out_state, weapon,
                                    buttons);
        }
        if (game->midhook_status == MidHookStatus::NOT_HOOKED) {
          game->MidHookInit();
        }
        break;
      }
    }
  }

  if (!game_modifier_handled && modifier_pressed) {
    // Modifier not handled by any supported game class, apply default modifier
    // (swap LS input to RS, for games that require RS movement)
    out_state->gamepad.thumb_rx = out_state->gamepad.thumb_lx;
    out_state->gamepad.thumb_ry = out_state->gamepad.thumb_ly;
    out_state->gamepad.thumb_lx = 0;
    out_state->gamepad.thumb_ly = 0;
  }

  if (IsPassthroughEnabled()) {
    memset(out_state, 0, sizeof(X_INPUT_STATE));
  }

  return X_ERROR_SUCCESS;
}

X_RESULT KeyboardInputDriver::SetState(uint32_t user_index,
                                       X_INPUT_VIBRATION* vibration) {
  if (!IsKeyboardForUserEnabled(user_index) && !IsPassthroughEnabled()) {
    return X_ERROR_DEVICE_NOT_CONNECTED;
  }

  return X_ERROR_SUCCESS;
}

X_RESULT KeyboardInputDriver::GetKeystroke(uint32_t user_index, uint32_t flags,
                                           X_INPUT_KEYSTROKE* out_keystroke) {
  if (!IsKeyboardForUserEnabled(user_index) && !IsPassthroughEnabled()) {
    return X_ERROR_DEVICE_NOT_CONNECTED;
  }

  // Pop from the queue.
  KeyEvent evt;
  {
    auto global_lock = global_critical_region_.Acquire();
    if (key_events_.empty()) {
      // No keys!
      return X_ERROR_EMPTY;
    }
    evt = key_events_.front();
    key_events_.pop_front();
  }

  X_RESULT result = X_ERROR_EMPTY;

  ui::VirtualKey xinput_virtual_key = ui::VirtualKey::kNone;
  uint16_t unicode = 0;
  uint16_t keystroke_flags = 0;
  uint8_t hid_code = 0;

  if (!IsPassthroughEnabled()) {
    if (IsKeyboardForUserEnabled(user_index)) {
      for (const KeyBinding& key_binding : key_bindings_) {
        if (key_binding.input_key != evt.virtual_key) {
          continue;
        }

        if (key_binding.is_pressed) {
          xinput_virtual_key = key_binding.output_key;
          break;
        }
      }
    }
  } else {
    xinput_virtual_key = evt.virtual_key;

    if (evt.shift_pressed) {
      keystroke_flags |= 0x0008;  // XINPUT_KEYSTROKE_SHIFT
    }

    if (evt.ctrl_pressed) {
      keystroke_flags |= 0x0010;  // XINPUT_KEYSTROKE_CTRL
    }

    if (evt.alt_pressed) {
      keystroke_flags |= 0x0020;  // XINPUT_KEYSTROKE_ALT
    }
  }

  if (xinput_virtual_key != ui::VirtualKey::kNone) {
    if (evt.transition == true) {
      keystroke_flags |= 0x0001;  // XINPUT_KEYSTROKE_KEYDOWN
      if (evt.prev_state == evt.transition) {
        keystroke_flags |= 0x0004;  // XINPUT_KEYSTROKE_REPEAT
      }
    } else if (evt.transition == false) {
      keystroke_flags |= 0x0002;  // XINPUT_KEYSTROKE_KEYUP
    }

    if (IsPassthroughEnabled()) {
      hid_code =
          VirtualKeyToHIDUsage(static_cast<uint16_t>(xinput_virtual_key));

      if (evt.unicode) {
        unicode = evt.unicode;
        keystroke_flags |= 0x1000;  // XINPUT_KEYSTROKE_VALIDUNICODE
      }
    }

    result = X_ERROR_SUCCESS;
  }

  out_keystroke->virtual_key = static_cast<uint16_t>(xinput_virtual_key);
  out_keystroke->unicode = unicode;
  out_keystroke->flags = keystroke_flags;
  out_keystroke->user_index = user_index;
  out_keystroke->hid_code = hid_code;

  // X_ERROR_EMPTY if no new keys
  // X_ERROR_DEVICE_NOT_CONNECTED if no device
  // X_ERROR_SUCCESS if key
  return result;
}

void KeyboardInputDriver::KeyboardWindowInputListener::OnKeyDown(
    ui::KeyEvent& e) {
  driver_.OnKey(e, true);
}

void KeyboardInputDriver::KeyboardWindowInputListener::OnKeyUp(
    ui::KeyEvent& e) {
  driver_.OnKey(e, false);
}

void KeyboardInputDriver::KeyboardWindowInputListener::OnKeyChar(
    ui::KeyEvent& e) {
  driver_.OnChar(e);
}

void KeyboardInputDriver::OnKey(ui::KeyEvent& e, bool is_down) {
  if (static_cast<KeyboardMode>(cvars::keyboard_mode) ==
      KeyboardMode::Disabled) {
    return;
  }

  KeyEvent key;
  key.virtual_key = e.virtual_key();
  key.transition = is_down;
  key.prev_state = e.prev_state();
  key.repeat_count = e.repeat_count();
  key.shift_pressed = e.is_shift_pressed();
  key.ctrl_pressed = e.is_ctrl_pressed();
  key.alt_pressed = e.is_alt_pressed();
  key.capital_pressed = e.is_capital_pressed();

  auto global_lock = global_critical_region_.Acquire();
  key_events_.push_back(key);

  bool uppercase = key.capital_pressed || key.shift_pressed;

  // Update key binding state for the correct input case, otherwise we will
  // trigger both inputs for uppercase and lowercase causing input to be
  // registered twice.
  for (auto& key_binding : key_bindings_) {
    if (key_binding.input_key != key.virtual_key) {
      continue;
    }

    if (key_binding.uppercase && uppercase) {
      key_binding.is_pressed = is_down;
      break;
    }

    if (key_binding.lowercase && !uppercase) {
      key_binding.is_pressed = is_down;
      break;
    }

    if (!key_binding.uppercase && !key_binding.lowercase) {
      key_binding.is_pressed = is_down;
      break;
    }
  }
}

void KeyboardInputDriver::OnChar(ui::KeyEvent& e) {
  if (!IsPassthroughEnabled()) {
    return;
  }

  auto global_lock = global_critical_region_.Acquire();
  for (auto& key_event : key_events_) {
    if (key_event.virtual_key == e.virtual_key() && key_event.transition &&
        key_event.unicode == 0) {
      key_event.unicode = e.unicode();
      break;
    }
  }
}

InputType KeyboardInputDriver::GetInputType() const {
  switch (static_cast<KeyboardMode>(cvars::keyboard_mode)) {
    case KeyboardMode::Disabled:
      return InputType::None;
    case KeyboardMode::Enabled:
      return InputType::Controller;
    case KeyboardMode::Passthrough:
      return InputType::Keyboard;
    default:
      break;
  }
  return InputType::Controller;
}

void KeyboardInputDriver::KeyboardWindowInputListener::OnRawKeyboard(
    ui::KeyEvent& e) {
  driver_.OnRawKeyboard(e);
}

void KeyboardInputDriver::OnRawKeyboard(ui::KeyEvent& e) {
  if (!is_active()) {
    return;
  }

  const auto key = static_cast<uint16_t>(e.virtual_key());

  key_states_[key] = e.prev_state();
}

void KeyboardInputDriver::KeyboardWindowInputListener::OnRawMouse(
    ui::MouseEvent& e) {
  driver_.OnRawMouse(e);
}

void KeyboardInputDriver::OnRawMouse(ui::MouseEvent& evt) {
  if (!is_active()) {
    return;
  }

  MouseEvent mouse;
  mouse.x_delta = evt.x();
  mouse.y_delta = evt.y();
  mouse.buttons = evt.scroll_x();
  mouse.wheel_delta = evt.scroll_y();
  mouse_events_.push(mouse);

  {
    if (mouse.buttons & RI_MOUSE_LEFT_BUTTON_DOWN) {
      key_states_[VK_LBUTTON] = true;
    }
    if (mouse.buttons & RI_MOUSE_LEFT_BUTTON_UP) {
      key_states_[VK_LBUTTON] = false;
    }
    if (mouse.buttons & RI_MOUSE_RIGHT_BUTTON_DOWN) {
      key_states_[VK_RBUTTON] = true;
    }
    if (mouse.buttons & RI_MOUSE_RIGHT_BUTTON_UP) {
      key_states_[VK_RBUTTON] = false;
    }
    if (mouse.buttons & RI_MOUSE_MIDDLE_BUTTON_DOWN) {
      key_states_[VK_MBUTTON] = true;
    }
    if (mouse.buttons & RI_MOUSE_MIDDLE_BUTTON_UP) {
      key_states_[VK_MBUTTON] = false;
    }
    if (mouse.buttons & RI_MOUSE_BUTTON_4_DOWN) {
      key_states_[VK_XBUTTON1] = true;
    }
    if (mouse.buttons & RI_MOUSE_BUTTON_4_UP) {
      key_states_[VK_XBUTTON1] = false;
    }
    if (mouse.buttons & RI_MOUSE_BUTTON_5_DOWN) {
      key_states_[VK_XBUTTON2] = true;
    }
    if (mouse.buttons & RI_MOUSE_BUTTON_5_UP) {
      key_states_[VK_XBUTTON2] = false;
    }
    if (mouse.wheel_delta != 0) {
      if (!cvars::swap_wheel) {
        if (mouse.wheel_delta > 0) {
          key_states_[VK_BIND_MWHEELUP] = true;
        } else {
          key_states_[VK_BIND_MWHEELDOWN] = true;
        }
      } else {
        if (mouse.wheel_delta > 0) {
          key_states_[VK_BIND_MWHEELDOWN] = true;
        } else {
          key_states_[VK_BIND_MWHEELUP] = true;
        }
      }
    }
    if (mouse.wheel_delta == 0) {
      key_states_[VK_BIND_MWHEELUP] = false;
      key_states_[VK_BIND_MWHEELDOWN] = false;
    }
  }
}

}  // namespace keyboard
}  // namespace hid
}  // namespace xe
