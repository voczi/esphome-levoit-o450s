#include "esphome/core/log.h"
#include "esphome/components/network/util.h"
#include "levoit.h"

namespace esphome
{
  namespace levoit
  {

    static const char *TAG = "levoit.component";

    uint8_t Levoit::calculateChecksum(std::vector<uint8_t> packet)
    {
      uint8_t checksum = 255;

      for (uint8_t i = 0; i < packet.size(); i++)
      {
        if (i != 5)
        {
          checksum -= packet[i];
        }
      }

      return checksum;
    }

    bool Levoit::verifyResponse(uint8_t *partialPacket, std::vector<uint8_t> packet)
    {
      ESP_LOGD(TAG, "Verifying response stage 1..");
      if (packet.size() < 10)
        return false;

      ESP_LOGD(TAG, "Verifying response stage 2..");
      if (packet[0] != 0xA5)
        return false;

      ESP_LOGD(TAG, "Verifying response stage 3..");
      if (packet[1] != 0x02 && packet[1] != 0x12)
        return false;

      ESP_LOGD(TAG, "Verifying response stage 4..");
      if (packet[2] > sequenceNum)
        return false;

      ESP_LOGD(TAG, "Verifying response stage 5..");
      if (packet.size() != 6 + packet[3])
        return false;

      ESP_LOGD(TAG, "Verifying response stage 6..");
      if (packet[4] != 0x00)
        return false;

      ESP_LOGD(TAG, "Verifying response stage 7..");
      if (packet[5] != calculateChecksum(packet))
        return false;

      if (partialPacket != NULL)
      {
        ESP_LOGD(TAG, "Verifying response stage 8..");
        if (packet[1] == 0x12 && packet.size() == 10)
        {
          for (int i = 0; i < packet[3]; i++)
          {
            if (packet[6 + i] != partialPacket[i])
              return false;
          }
        }
      }
      else
      {
        ESP_LOGD(TAG, "Skipping verifying response stage 8..");
      }

      ESP_LOGD(TAG, "Verifying response stage 9..");
      if (packet[1] == 0x12 && packet.size() != 38 && packet.size() != 10)
        return false;

      ESP_LOGD(TAG, "Verifying response stage 10..");
      if (packet[1] == 0x02 && packet.size() != 38)
        return false;

      return true;
    }

    void Levoit::sendPacket(uint8_t *partialPacket, size_t packetSize,
                            std::function<bool(std::vector<uint8_t>)> &&Callback)
    {
      std::vector<uint8_t> fullPacket(packetSize + 6);

      for (int i = 0; i < packetSize; i++)
      {
        fullPacket[6 + i] = partialPacket[i];
      }

      auto realCallback = [partialPacket, Callback, this](std::vector<uint8_t> responsePacket) -> bool
      {
        if (!verifyResponse(partialPacket, responsePacket))
        {
          ESP_LOGW(TAG, "Response failed to validate");
          return false;
        }

        if (Callback != NULL && !Callback(responsePacket))
        {
          ESP_LOGW(TAG, "Callback failed to validate");
          return false;
        }

        if (responsePacket.size() == 38 && responsePacket[1] == 0x02)
        {
          ESP_LOGI(TAG, "Processing new state from response..");
          this->updateState(responsePacket);
        }

        return true;
      };

      queueMutex.lock();

      fullPacket[0] = 0xA5;
      fullPacket[1] = 0x22;
      fullPacket[2] = sequenceNum;
      fullPacket[3] = packetSize;
      fullPacket[4] = 0x00;
      fullPacket[5] = calculateChecksum(fullPacket);

      if (packetQueue.count(sequenceNum))
        packetQueue.erase(sequenceNum);

      pendingResponse = true;
      packetQueue.insert({sequenceNum, realCallback});
      this->write_array(fullPacket);
      ESP_LOGD(TAG, "Sent packet, sequence %d and checksum %d", sequenceNum, fullPacket[5]);

      queueMutex.unlock();
    }

    void Levoit::processPacket(std::vector<uint8_t> packet)
    {
      if (packet.size() < 10)
        return;

      uint8_t packetSequence = packet[2];
      queueMutex.lock();

      if (packetQueue.count(packetSequence) && packetQueue[packetSequence](packet))
      {
        ESP_LOGD(TAG, "Response received for sequence %d and checksum %d", packetSequence, packet[5]);
        packetQueue.erase(packetSequence);
        sequenceNum++;
        pendingResponse = false;
      }
      else if (packet.size() == 38 && packet[1] == 0x02 && verifyResponse(NULL, packet))
      {
        sequenceNum++;
        ESP_LOGI(TAG, "Processing new state from heartbeat..");
        this->updateState(packet);
      }

      queueMutex.unlock();
    }

    void Levoit::setup()
    {
      slaveConnectionPacket[0] = 0x01;
      slaveConnectionPacket[1] = 0x10;
      slaveConnectionPacket[2] = 0x41;
      slaveConnectionPacket[3] = 0x00;

      masterStartingPacket[0] = 0x01;
      masterStartingPacket[1] = 0x29;
      masterStartingPacket[2] = 0xA1;
      masterStartingPacket[3] = 0x00;
      masterStartingPacket[4] = 0x00;
      masterStartingPacket[5] = 0x4B;
      masterStartingPacket[6] = 0x00;
      masterStartingPacket[7] = 0x4B;
      masterStartingPacket[8] = 0x00;
      masterStartingPacket[9] = 0x00;

      masterStartedPacket[0] = 0x01;
      masterStartedPacket[1] = 0x29;
      masterStartedPacket[2] = 0xA1;
      masterStartedPacket[3] = 0x00;
      masterStartedPacket[4] = 0x00;
      masterStartedPacket[5] = 0x7D;
      masterStartedPacket[6] = 0x00;
      masterStartedPacket[7] = 0x7D;
      masterStartedPacket[8] = 0x00;
      masterStartedPacket[9] = 0x00;

      masterNetConnectedPacket[0] = 0x01;
      masterNetConnectedPacket[1] = 0x29;
      masterNetConnectedPacket[2] = 0xA1;
      masterNetConnectedPacket[3] = 0x00;
      masterNetConnectedPacket[4] = 0x01;
      masterNetConnectedPacket[5] = 0x7D;
      masterNetConnectedPacket[6] = 0x00;
      masterNetConnectedPacket[7] = 0x7D;
      masterNetConnectedPacket[8] = 0x00;
      masterNetConnectedPacket[9] = 0x00;

      humidifierTogglePacket[0] = 0x01;
      humidifierTogglePacket[1] = 0x00;
      humidifierTogglePacket[2] = 0xA0;
      humidifierTogglePacket[3] = 0x00;
      humidifierTogglePacket[4] = 0x00;

      humidifierMistPacket[0] = 0x01;
      humidifierMistPacket[1] = 0x60;
      humidifierMistPacket[2] = 0xA2;
      humidifierMistPacket[3] = 0x00;
      humidifierMistPacket[4] = 0x00;
      humidifierMistPacket[5] = 0x01;
      humidifierMistPacket[6] = 0x01;

      humidifierWarmPacket[0] = 0x01;
      humidifierWarmPacket[1] = 0x12;
      humidifierWarmPacket[2] = 0x41;
      humidifierWarmPacket[3] = 0x00;
      humidifierWarmPacket[4] = 0x01;
      humidifierWarmPacket[5] = 0x00;
      humidifierWarmPacket[6] = 0x00;
      humidifierWarmPacket[7] = 0x00;
      humidifierWarmPacket[8] = 0x00;

      humidifierLightPacket[0] = 0x01;
      humidifierLightPacket[1] = 0xC2;
      humidifierLightPacket[2] = 0x40;
      humidifierLightPacket[3] = 0x00;
      humidifierLightPacket[4] = 0x00;
      humidifierLightPacket[5] = 0x01;
      humidifierLightPacket[6] = 0xFF;
      humidifierLightPacket[7] = 0xFF;
      humidifierLightPacket[8] = 0xFF;
    }

    void Levoit::loop()
    {
      if (last_rx_char_timestamp_ != 0 && millis() - last_rx_char_timestamp_ > RECEIVE_TIMEOUT)
      {
        ESP_LOGD(TAG, "Receive timeout reached. Clearing..");
        packet.clear();
        packetQueue.clear();
        last_rx_char_timestamp_ = 0;
        pendingResponse = false;
      }

      uint8_t data;

      while (this->available())
      {
        this->read_byte(&data);
        packet.push_back(data);
        last_rx_char_timestamp_ = millis();
      }

      if (packet.size() > 6)
      {
        uint8_t length = 6 + packet[3];

        if (packet.size() >= length)
        {
          std::vector<uint8_t> fullPacket(packet.begin(), packet.begin() + length);
          processPacket(fullPacket);
          packet.erase(packet.begin(), packet.begin() + length);
          ESP_LOGD(TAG, "Handled packet, length: %d", length);
        }
      }

      if (!pendingResponse)
      {
        initMutex.lock();
        switch (initState)
        {
        case 0x10:
          break;
        default:
        case 0x00:
          sendPacket(slaveConnectionPacket, 4, [this](std::vector<uint8_t> packet) -> bool
                     {
          if (packet.size() == 38 && packet[7] == 0x10) {
            initMutex.lock();
            initState = 0x01;
            initMutex.unlock();

            return true;
          }

          return false; });
          break;
        case 0x01:
          sendPacket(masterStartingPacket, 10, [this](std::vector<uint8_t> packet) -> bool
                     {
          if (packet.size() == 10) {
            initMutex.lock();
            initState = 0x02;
            initMutex.unlock();

            return true;
          }

          return false; });
          break;
        case 0x02:
          sendPacket(masterStartedPacket, 10, [this](std::vector<uint8_t> packet) -> bool
                     {
          if (packet.size() == 10) {
            initMutex.lock();
            initState = 0x03;
            initMutex.unlock();

            return true;
          }

          return false; });
          break;
        case 0x03:
          if (!network::is_connected())
            break;

          sendPacket(masterNetConnectedPacket, 10, [this](std::vector<uint8_t> packet) -> bool
                     {
          if (packet.size() == 10) {
            initMutex.lock();
            initState = 0x04;
            initMutex.unlock();

            return true;
          }

          return false; });

          break;
        case 0x04:
          register_service(&Levoit::toggle_humidifier, "toggle_humidifier", {"toggle"});
          register_service(&Levoit::toggle_nightlight, "toggle_nightlight", {"toggle"});
          register_service(&Levoit::change_nightlight, "change_nightlight", {"r", "g", "b"});
          register_service(&Levoit::change_warmth, "change_warmth", {"level"});
          register_service(&Levoit::change_mist, "change_mist", {"level"});

          initState = 0x10;
          break;
        }
        initMutex.unlock();
      }
    }

    void Levoit::change_warmth(int level)
    {
      if (level >= 1 && level <= 3)
      {
        cmdMutex.lock();
        humidifierWarmPacket[4] = (uint8_t)level;
        sendPacket(humidifierWarmPacket, 9);
        cmdMutex.unlock();
      }
    }

    void Levoit::change_mist(int level)
    {
      if (level >= 1 && level <= 9)
      {
        cmdMutex.lock();
        humidifierMistPacket[6] = (uint8_t)level;
        sendPacket(humidifierMistPacket, 7);
        cmdMutex.unlock();
      }
    }

    void Levoit::change_nightlight(int r, int g, int b)
    {
      if ((r >= 0 && r <= 255) && (g >= 0 && g <= 255) && (b >= 0 && b <= 255))
      {
        cmdMutex.lock();
        humidifierLightPacket[6] = r;
        humidifierLightPacket[7] = g;
        humidifierLightPacket[8] = b;
        sendPacket(humidifierLightPacket, 9);
        cmdMutex.unlock();
      }
    }

    void Levoit::toggle_nightlight(bool toggle)
    {
      cmdMutex.lock();
      if (toggle)
      {
        humidifierLightPacket[4] = 0x01;
        humidifierLightPacket[5] = 0x01;
      }
      else
      {
        humidifierLightPacket[4] = 0x00;
        humidifierLightPacket[5] = 0x01;
      }
      sendPacket(humidifierLightPacket, 9);
      cmdMutex.unlock();
    }

    void Levoit::toggle_humidifier(bool toggle)
    {
      cmdMutex.lock();
      if (toggle)
      {
        humidifierTogglePacket[4] = 0x01;
      }
      else
      {
        humidifierTogglePacket[4] = 0x00;
      }
      sendPacket(humidifierTogglePacket, 5);
      cmdMutex.unlock();
    }

    void Levoit::updateState(std::vector<uint8_t> packet)
    {
      // Binary
      humidifierOn = packet[14] == 0x01;
      tankLifted = packet[15] == 0x01;
      noWater = packet[16] == 0x01;
      nightlightOn = packet[26] == 0x01;

      // Float
      warmLevel = (float)packet[24];
      mistLevel = (float)packet[33];
      nightlightR = (float)packet[28];
      nightlightG = (float)packet[29];
      nightlightB = (float)packet[30];

      ESP_LOGI(TAG, "-Status report-");
      ESP_LOGI(TAG, "Humidifier on: %d. Tank lifted: %d. No water: %d. Nightlight on: %d.", humidifierOn, tankLifted, noWater, nightlightOn);
      ESP_LOGI(TAG, "Warmth level: %d. Mist level: %d.", (int)warmLevel, (int)mistLevel);
      ESP_LOGI(TAG, "Nightlight R: %d G: %d B: %d.", (int)nightlightR, (int)nightlightG, (int)nightlightB);
    }

    void Levoit::dump_config() { ESP_LOGCONFIG(TAG, "Levoit"); }

  } // namespace levoit
} // namespace esphome