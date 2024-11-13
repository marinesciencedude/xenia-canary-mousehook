/**
 ******************************************************************************
 * Xenia : Xbox 360 Emulator Research Project                                 *
 ******************************************************************************
 * Copyright 2026 Xenia Canary. All rights reserved.                          *
 * Released under the BSD license - see LICENSE in the root for more details. *
 ******************************************************************************
 */

#ifndef XENIA_HID_KEYBOARD_KEYBOARD_INPUT_DRIVER_H_
#define XENIA_HID_KEYBOARD_KEYBOARD_INPUT_DRIVER_H_

#include <queue>

#include "xenia/base/mutex.h"
#include "xenia/hid/input.h"
#include "xenia/hid/input_driver.h"
#include "xenia/hid/keyboard/hookables/hookable_game.h"
#include "xenia/ui/virtual_key.h"

#define VK_BIND_MWHEELUP 0x0E
#define VK_BIND_MWHEELDOWN 0x0F

#define XINPUT_BUTTONS_MASK 0xFFFF

#define XINPUT_BIND_UP X_INPUT_GAMEPAD_BUTTON::X_INPUT_GAMEPAD_DPAD_UP
#define XINPUT_BIND_DOWN X_INPUT_GAMEPAD_BUTTON::X_INPUT_GAMEPAD_DPAD_DOWN
#define XINPUT_BIND_LEFT X_INPUT_GAMEPAD_BUTTON::X_INPUT_GAMEPAD_DPAD_LEFT
#define XINPUT_BIND_RIGHT X_INPUT_GAMEPAD_BUTTON::X_INPUT_GAMEPAD_DPAD_RIGHT

#define XINPUT_BIND_START X_INPUT_GAMEPAD_BUTTON::X_INPUT_GAMEPAD_START
#define XINPUT_BIND_BACK X_INPUT_GAMEPAD_BUTTON::X_INPUT_GAMEPAD_BACK

#define XINPUT_BIND_LS X_INPUT_GAMEPAD_BUTTON::X_INPUT_GAMEPAD_LEFT_THUMB
#define XINPUT_BIND_RS X_INPUT_GAMEPAD_BUTTON::X_INPUT_GAMEPAD_RIGHT_THUMB

#define XINPUT_BIND_LB X_INPUT_GAMEPAD_BUTTON::X_INPUT_GAMEPAD_LEFT_SHOULDER
#define XINPUT_BIND_RB X_INPUT_GAMEPAD_BUTTON::X_INPUT_GAMEPAD_RIGHT_SHOULDER

#define XINPUT_BIND_A X_INPUT_GAMEPAD_BUTTON::X_INPUT_GAMEPAD_A
#define XINPUT_BIND_B X_INPUT_GAMEPAD_BUTTON::X_INPUT_GAMEPAD_B
#define XINPUT_BIND_X X_INPUT_GAMEPAD_BUTTON::X_INPUT_GAMEPAD_X
#define XINPUT_BIND_Y X_INPUT_GAMEPAD_BUTTON::X_INPUT_GAMEPAD_Y

#define XINPUT_BIND_LEFT_TRIGGER (1 << 16)
#define XINPUT_BIND_RIGHT_TRIGGER (1 << 17)

#define XINPUT_BIND_LS_UP (1 << 18)
#define XINPUT_BIND_LS_DOWN (1 << 19)
#define XINPUT_BIND_LS_LEFT (1 << 20)
#define XINPUT_BIND_LS_RIGHT (1 << 21)

#define XINPUT_BIND_RS_UP (1 << 22)
#define XINPUT_BIND_RS_DOWN (1 << 23)
#define XINPUT_BIND_RS_LEFT (1 << 24)
#define XINPUT_BIND_RS_RIGHT (1 << 25)

#define XINPUT_BIND_MODIFIER (1 << 26)

#define XINPUT_BIND_WEAPON1 ((uint64_t)1 << 54)
#define XINPUT_BIND_WEAPON2 ((uint64_t)1 << 55)
#define XINPUT_BIND_WEAPON3 ((uint64_t)1 << 56)
#define XINPUT_BIND_WEAPON4 ((uint64_t)1 << 57)
#define XINPUT_BIND_WEAPON5 ((uint64_t)1 << 58)
#define XINPUT_BIND_WEAPON6 ((uint64_t)1 << 59)
#define XINPUT_BIND_WEAPON7 ((uint64_t)1 << 60)
#define XINPUT_BIND_WEAPON8 ((uint64_t)1 << 61)
#define XINPUT_BIND_WEAPON9 ((uint64_t)1 << 62)
#define XINPUT_BIND_WEAPON10 ((uint64_t)1 << 63)

namespace xe {
namespace hid {
namespace keyboard {

enum class KeyboardMode { Disabled, Enabled, Passthrough };

class KeyboardInputDriver final : public InputDriver {
 public:
  explicit KeyboardInputDriver(xe::ui::Window* window, size_t window_z_order);
  ~KeyboardInputDriver() override;

  uint8_t VirtualKeyToHIDUsage(uint16_t vk) const;

  bool IsPassthroughEnabled();

  bool IsKeyboardForUserEnabled(uint32_t user_index);

  X_STATUS Setup() override;

  X_RESULT GetCapabilities(uint32_t user_index, uint32_t flags,
                           X_INPUT_CAPABILITIES* out_caps) override;
  X_RESULT GetState(uint32_t user_index, X_INPUT_STATE* out_state) override;
  X_RESULT SetState(uint32_t user_index, X_INPUT_VIBRATION* vibration) override;

  X_RESULT GetKeystroke(uint32_t user_index, uint32_t flags,
                        X_INPUT_KEYSTROKE* out_keystroke) override;

  virtual InputType GetInputType() const override;

 protected:
  class KeyboardWindowInputListener final : public ui::WindowInputListener {
   public:
    explicit KeyboardWindowInputListener(KeyboardInputDriver& driver)
        : driver_(driver) {}

    void OnKeyDown(ui::KeyEvent& e) override;
    void OnKeyUp(ui::KeyEvent& e) override;
    void OnKeyChar(ui::KeyEvent& e) override;
    void OnRawKeyboard(ui::KeyEvent& e) override;
    void OnRawMouse(ui::MouseEvent& e) override;

   private:
    KeyboardInputDriver& driver_;
  };

  struct KeyEvent {
    ui::VirtualKey virtual_key = ui::VirtualKey::kNone;
    int repeat_count = 0;
    bool transition = false;  // going up(false) or going down(true)
    bool prev_state = false;  // down(true) or up(false)
    bool shift_pressed = false;
    bool ctrl_pressed = false;
    bool alt_pressed = false;
    bool capital_pressed = false;
    uint32_t unicode = 0;
  };

  struct KeyBinding {
    ui::VirtualKey input_key = ui::VirtualKey::kNone;
    ui::VirtualKey output_key = ui::VirtualKey::kNone;
    bool uppercase = false;
    bool lowercase = false;
    bool is_pressed = false;
  };

  void ParseKeyBinding(ui::VirtualKey virtual_key,
                       const std::string_view description,
                       const std::string_view binding);

  uint64_t ParseButtonCombination(const char* combo);

  void ParseCustomKeyBinding(const std::string_view bindings_file);

  void OnRawKeyboard(ui::KeyEvent& e);

  void OnKey(ui::KeyEvent& e, bool is_down);

  void OnChar(ui::KeyEvent& e);

  void OnRawMouse(ui::MouseEvent& e);

  KeyboardWindowInputListener window_input_listener_;

  xe::global_critical_region global_critical_region_;

  std::deque<KeyEvent> key_events_;
  std::vector<KeyBinding> key_bindings_;

  uint8_t key_map_[256];

  std::queue<MouseEvent> mouse_events_;

  uint8_t key_states_[256] = {};
  std::map<uint32_t, std::map<std::string, std::map<ui::VirtualKey, uint64_t>>>
      key_binds_;

  uint32_t packet_number_ = 1;

  std::vector<std::unique_ptr<HookableGame>> hookable_games_;
};

}  // namespace keyboard
}  // namespace hid
}  // namespace xe

#endif  // XENIA_HID_WINKEY_WINKEY_INPUT_DRIVER_H_
