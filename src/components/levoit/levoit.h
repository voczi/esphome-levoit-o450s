#pragma once

#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/core/helpers.h"
#include "esphome/components/uart/uart.h"
#include "esphome/components/api/custom_api_device.h"
#include <mutex>
#include <map>

namespace esphome
{
  namespace levoit
  {

    class Levoit : public Component, public uart::UARTDevice, api::CustomAPIDevice
    {
    private:
      void processPacket(std::vector<uint8_t> packet);
      void sendPacket(uint8_t *partialPacket, size_t packetSize,
                      std::function<bool(std::vector<uint8_t>)> &&Callback = NULL);
      void updateState(std::vector<uint8_t> packet);
      bool verifyResponse(uint8_t *partialPacket, std::vector<uint8_t> packet);
      uint8_t calculateChecksum(std::vector<uint8_t> packet);

      void toggle_humidifier(bool toggle);
      void toggle_nightlight(bool toggle);
      void change_nightlight(int r, int g, int b);
      void change_warmth(int level);
      void change_mist(int level);
      static const int RECEIVE_TIMEOUT = 5000;

      // Setup
      uint8_t slaveConnectionPacket[4];
      uint8_t masterStartingPacket[10];
      uint8_t masterStartedPacket[10];
      uint8_t masterNetConnectedPacket[10];

      // Humidifier actions
      uint8_t humidifierTogglePacket[5]; // [4] = 0x0n (0=stop,1=start)
      uint8_t humidifierMistPacket[7];   // [6] = 0x0n (n=1..9)
      uint8_t humidifierWarmPacket[9];   // [4] = 0x0n (n=1..3)
      uint8_t humidifierLightPacket[9];  // [4-5] = 0x0001(off) or 0x0101(on), [6] = R, [7] = G, [8] = B

      std::mutex initMutex;
      uint8_t initState = 0x00;

      uint8_t sequenceNum = 0x00;
      std::mutex queueMutex;
      std::map<uint8_t, std::function<bool(std::vector<uint8_t>)>> packetQueue;

      bool pendingResponse = false;

      uint32_t last_rx_char_timestamp_ = 0;
      std::vector<uint8_t> packet;

      std::mutex cmdMutex;
      bool queuedToggle = false;
      bool desiredToggle = false;

    public:
      bool humidifierOn = false;
      bool tankLifted = false;
      bool noWater = false;
      bool nightlightOn = false;

      float warmLevel = 0.0;
      float mistLevel = 0.0;
      float nightlightR = 0.0;
      float nightlightG = 0.0;
      float nightlightB = 0.0;

      void setup() override;
      void loop() override;
      void dump_config() override;
      // void update() override;
    };

  } // namespace levoit
} // namespace esphome