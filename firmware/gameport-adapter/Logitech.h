// This file is part of Necroware's GamePort adapter firmware.
// Copyright (C) 2021 Necroware
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <https://www.gnu.org/licenses/>.

#pragma once

#include "DigitalPin.h"
#include "GamePort.h"
#include "Joystick.h"
#include "Utilities.h"

class Logitech : public Joystick {
public:
  bool init() override {
    enableDigitalMode();
    if (!readMetaData()) {
      log("init: metadata read FAILED");
      return false;
    }
    log("meta: name=%s id=%d pkgSize=%d axes10=%d axes8=%d btn=%d secBtn=%d hat=%d secHats=%d hatDirs=%d",
        m_metaData.deviceName, m_metaData.deviceID, m_metaData.packageSize,
        m_metaData.num10bitAxes, m_metaData.num8bitAxes, m_metaData.numPrimaryButtons,
        m_metaData.numSecondaryButtons, m_metaData.hasHat, m_metaData.numSecondaryHats,
        m_metaData.numHatDirections);

    // Create joystick description
    m_description.name = m_metaData.deviceName;
    m_description.numAxes = min(Joystick::MAX_AXES,
                                m_metaData.num10bitAxes + m_metaData.num8bitAxes +
                                    m_metaData.numSecondaryHats * 2); // Each hat is mapped to two axes
    m_description.numButtons = m_metaData.numPrimaryButtons + m_metaData.numSecondaryButtons;
    m_description.hasHat = m_metaData.hasHat;

    // If the device is a Logitech ThunderPad Digital, manually redefine the gamepad layout to 2 axes and 8 buttons
    if (m_metaData.deviceID == DEVICE_THUNDERPAD_DIGITAL) {
      m_description.numAxes = 2;
      m_description.numButtons = 8;
      m_description.hasHat = 0;
    }
    // If the device is a Logitech WingMan Gamepad, manually redefine the gamepad layout to 2 axes and 11 buttons
    else if (m_metaData.deviceID == DEVICE_WINGMAN_GAMEPAD) {
      m_description.numAxes = 2;
      m_description.numButtons = 11;
      m_description.hasHat = 0;
    }

    // Initialize axes centers
    uint8_t axis = 0u;
    for (auto i = 0u; i < m_metaData.num10bitAxes; i++, axis++) {
      m_limits[axis] = {512 - 256, 512 + 256};
    }
    for (auto i = 0u; i < m_metaData.num8bitAxes; i++, axis++) {
      m_limits[axis] = {128 - 64, 128 + 64};
    }

    return true;
  }

  bool update() override {

    // === Status packet format ===
    //
    // Offset Bits  Description
    // --------------------------------------------------------
    // 0      4     Low nibble of the Device ID
    // 4      4     High nibble of the Device ID
    // 8      10*N  10bit axes (N is number of axes)
    // ?      8*N   8bit axes (N is number of axes)
    // ?      1*N   Buttons (N is number of buttons)
    // ?      R*N   Hats (R is resolution, N is number of hats)
    // ?      1*N   Secondary buttons (N is number of buttons)

    // Cyberman 2 seems not to work properly if the packets are
    // read too fast. Following delay will ensure, that after the
    // last read at least 5ms passed to ensure, that the joystick
    // cooled down again.
    delayMicroseconds(4000);

    const auto packet = readPacket();

    if (packet.size < m_metaData.packageSize) {
      log("update: size mismatch, expected %d got %d", m_metaData.packageSize, packet.size);
      return false;
    }

    const auto packetID = getBits(packet, 0, 4) | getBits(packet, 4, 4) << 4;
    if (packetID != m_metaData.deviceID) {
      log("update: ID mismatch, expected %d got %d", m_metaData.deviceID, packetID);
      return false;
    }

    State state;
    uint16_t offset = 8u;

    uint8_t axis = 0u;
    for (auto i = 0u; i < m_metaData.num10bitAxes; i++, axis++) {
      state.axes[axis] = mapAxisValue(axis, getBits(packet, offset, 10));
      offset += 10;
    }

    for (auto i = 0u; i < m_metaData.num8bitAxes; i++, axis++) {
      state.axes[axis] = mapAxisValue(axis, getBits(packet, offset, 8));
      offset += 8;
    }

    uint16_t button = 0u;
    for (auto i = 0u; i < m_metaData.numPrimaryButtons; i++) {
      state.buttons |= getBits(packet, offset++, 1) << button++;
    }

    if (m_metaData.hasHat) {

      const auto hatResolution = getHatResolution();
      state.hat = mapHatValue(getBits(packet, offset, hatResolution));
      offset += hatResolution;

      // Secondary hats are all shown as dual axes
      for (auto i = 0u; i < m_metaData.numSecondaryHats; i++, axis += 2) {
        const auto value = mapHatValue(getBits(packet, offset, hatResolution));
        offset += hatResolution;
        static constexpr uint16_t dx[] = {511, 511, 1023, 1023, 1023, 511, 0, 0, 0};
        static constexpr uint16_t dy[] = {511, 0, 0, 511, 1023, 1023, 1023, 511, 0};
        state.axes[axis + 0] = dx[value];
        state.axes[axis + 1] = dy[value];
      }
    }

    for (auto i = 0u; i < m_metaData.numSecondaryButtons; i++) {
      state.buttons |= getBits(packet, offset++, 1) << button++;
    }

    // If the device is a Logitech ThunderPad Digital, manually remap up, down, left and right buttons to X and Y axes
    if (m_metaData.deviceID == DEVICE_THUNDERPAD_DIGITAL) {
      const auto value = getBits(packet, 12, 4);
      static constexpr uint16_t dx[] = {511, 0, 511, 0, 1023, 511, 1023, 511, 511, 0, 511, 0, 1023, 511, 1023, 511};
      static constexpr uint16_t dy[] = {511, 511, 1023, 1023, 511, 511, 1023, 1023, 0, 0, 511, 511, 0, 0, 511, 511};
      state.axes[0] = dx[value];
      state.axes[1] = dy[value];

      state.buttons &= 0xFF0F;
      state.buttons |= (state.buttons & 0x0F00) >> 4;
    }
    // If the device is a Logitech WingMan Gamepad, manually remap up, down, left and right buttons to X and Y axes
    else if (m_metaData.deviceID == DEVICE_WINGMAN_GAMEPAD) {
      const auto value = getBits(packet, 8, 4);
      static constexpr uint16_t dx[] = {511, 0, 511, 0, 1023, 511, 1023, 511, 511, 0, 511, 0, 1023, 511, 1023, 511};
      static constexpr uint16_t dy[] = {511, 511, 1023, 1023, 511, 511, 1023, 1023, 0, 0, 511, 511, 0, 0, 511, 511};
      state.axes[0] = dx[value];
      state.axes[1] = dy[value];

      state.buttons >>= 4;
    }

    m_state = state;
    return true;
  }

  const State &getState() const override {
    return m_state;
  }

  const Description &getDescription() const override {
    return m_description;
  }

private:
  struct MetaData {
    char deviceName[32]{};
    uint8_t deviceID{};
    uint8_t packageSize{};
    uint8_t num8bitAxes{};
    uint8_t num10bitAxes{};
    uint8_t numPrimaryButtons{};
    uint8_t numSecondaryButtons{};
    uint8_t numSecondaryHats{};
    uint8_t hasHat{};
    uint8_t numHatDirections{};
  };

  struct Limits {
    uint16_t min, max;
  };

  // Logitech Device ID constants, taken from the Linux Kernel ADI driver
  enum LogitechDevices {
    DEVICE_WINGMAN_EXTREME_DIGITAL = 0x00,
    DEVICE_THUNDERPAD_DIGITAL = 0x01,
    DEVICE_SIDECAR = 0x02,
    DEVICE_CYBERMAN2 = 0x03,
    DEVICE_WINGMAN_INTERCEPTOR = 0x04,
    DEVICE_WINGMAN_FORMULA = 0x05,
    DEVICE_WINGMAN_GAMEPAD = 0x06,
    DEVICE_WINGMAN_EXTREME_DIGITAL_3D = 0x07,
    DEVICE_WINGMAN_GAMEPAD_EXTREME = 0x08,
    DEVICE_WINGMAN_GAMEPAD_USB = 0x09
  };

  uint16_t mapAxisValue(uint8_t axis, uint16_t value) {
    if (value < m_limits[axis].min) {
      m_limits[axis].min = value;
    } else if (value > m_limits[axis].max) {
      m_limits[axis].max = value;
    }
    auto mapped = map(value, m_limits[axis].min, m_limits[axis].max, 0, 1023);
    if (axis == 2) {
      mapped = 1023 - mapped; // invert Z axis (WingMan Interceptor)
    }
    return mapped;
  }

  uint8_t mapHatValue(uint16_t value) const {
    return map(value, 0, m_metaData.numHatDirections, 0, 8);
  }

  uint8_t getHatResolution() const {
    uint8_t result = 0u;
    for (auto value = m_metaData.numHatDirections; value; value >>= 1) {
      result++;
    }
    return result;
  }

  /// Internal bit structure which is filled by reading from the joystick.
  using Packet = Buffer<255>;

  static uint16_t getBits(const Packet &packet, uint8_t offset, uint8_t count) {
    uint16_t result = 0u;
    if (offset < packet.size && count <= (packet.size - offset)) {
      for (auto i = 0u; i < count; i++) {
        result = (result << 1) | packet.data[offset + i];
      }
    }
    return result;
  }

  DigitalOutput<GamePort<3>::pin> m_trigger;
  // WingMan Interceptor carries ADI data on gameport pins 10/14 (not 2/7)
  DigitalInput<GamePort<2>::pin, true> m_data0;
  DigitalInput<GamePort<7>::pin, true> m_data1;
  MetaData m_metaData;
  Description m_description;
  State m_state;
  Limits m_limits[Joystick::MAX_AXES];

  void enableDigitalMode() const {
    static constexpr uint16_t seq[] = {4, 2, 3, 10, 6, 11, 7, 9, 11, 0};

    // Some devices, as the Logitech ThunderPad Digital, require some time for its
    // microcontroller to initialize; otherwise the enableDigitalMode command is skipped
    // and the device stays in analog mode. Don't use values higher than 100ms, they could
    // interfere with the USB initialization
    delay(100);

    for (auto i = 0u; seq[i]; i++) {
      m_trigger.pulse(20u);
      delay(seq[i]);
    }
  }

  byte readData() const {
    const auto b0 = m_data0.read();
    const auto b1 = m_data1.read();
    return bool(b0) | bool(b1) << 1;
  }

  Packet readPacket() const {
    // Interceptor needs a longer timeout than other ADI devices (see issue #29)
    static constexpr auto TIMEOUT = 100u;
    auto timeout = TIMEOUT;
    auto first = true;
    Packet packet;
    const InterruptStopper noirq;
    auto last = readData();
    m_trigger.setHigh();
    while (timeout-- && packet.size < Packet::MAX_SIZE) {
      const auto next = readData();
      const auto edge = last ^ next;
      if (edge) {
        if (first) {
          first = false;
        } else {
          // Normally both data bits should never flip simultaneously.
          // We should get either 10, when data1 has flipped, or 01,
          // when data0 has flipped. So if we just shift the edge to
          // the right once, we will get the needed 1 or 0 bit value.
          packet.data[packet.size++] = edge >> 1;
        }
        last = next;
        timeout = TIMEOUT;
      }
    }
    m_trigger.setLow();
    return packet;
  }

  bool readMetaData() {

    // === Metadata packet format ===
    //
    // Offset Bits Description
    // --------------------------------------------------------
    // 0      10   Metadata package size
    // 10     4    Low nibble of the Device ID
    // 14     4    High nibble of the Device ID
    // 18     4    Feature flags
    // 22     10   Status package size
    // 32     4    Number of axes (0..15)
    // 36     6    Number of buttons (0..63)
    // 42     6    Number of hat directions (0..63)
    // 48     6    Number of secondary buttons (0..63)
    // 54     4    Number of secondary hats (0..15)
    // 58     4    Number of 8-bit axes (0..15)
    // 62     4    Length of the cname in bytes (0..15)
    // 66     8*N  Characters of the cname (N is the length)

    // === Flags ===
    //
    // Bit Description
    // ---------------------
    // 1   Reserved
    // 2   Reserved
    // 3   Has Hat
    // 4   Has 10-bit axes

    const auto packet = readPacket();

    if (packet.size == 0) {
      log("init: empty metadata packet - no response from joystick");
      return false;
    }

    const auto metaSize = getBits(packet, 0, 10);
    if (metaSize < 20 || metaSize > packet.size) {
      log("Meta data package size mismatch, expected %d but got %d", packet.size, metaSize);
      return false;
    }

    m_metaData.deviceID = getBits(packet, 10, 4) | getBits(packet, 14, 4) << 4;
    const auto flags = getBits(packet, 18, 4);
    m_metaData.hasHat = flags & 0x4;
    m_metaData.packageSize = getBits(packet, 22, 10);
    const auto numTotalAxes = getBits(packet, 32, 4);
    m_metaData.numPrimaryButtons = getBits(packet, 36, 6);
    m_metaData.numHatDirections = getBits(packet, 42, 6);
    m_metaData.numSecondaryButtons = getBits(packet, 48, 6);
    m_metaData.numSecondaryHats = getBits(packet, 54, 4);
    const auto num8bitAxes = getBits(packet, 58, 4);
    if (flags & 0x8) {
      m_metaData.num10bitAxes = numTotalAxes - num8bitAxes;
      m_metaData.num8bitAxes = num8bitAxes;
    } else {
      m_metaData.num8bitAxes = numTotalAxes;
      m_metaData.num10bitAxes = 0u;
    }
    const auto cnameLength = getBits(packet, 62, 4);
    m_metaData.deviceName[cnameLength] = 0;
    for (auto i = 0u; i < cnameLength; i++) {
      m_metaData.deviceName[i] = getBits(packet, 66 + 8 * i, 8);
    }

    return true;
  }
};
