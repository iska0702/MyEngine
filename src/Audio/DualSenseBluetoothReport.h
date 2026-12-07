#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace EngineAudio {
// DualSense report layout documented by DS5Dongle (MIT) and exercised by KytyPS5.
// https://github.com/awalol/DS5Dongle
struct DualSenseBluetoothReport {
    static constexpr int FramesPerPacket = 480;
    static constexpr int Frames = 2 * FramesPerPacket;
    static constexpr int BytesPerPacket = 200;
    static constexpr std::size_t Bytes = 547;
    static constexpr std::size_t AudioOffset = 142;
    using Buffer = std::array<uint8_t, Bytes>;

    static Buffer Begin(uint8_t sequence, uint8_t counter) {
        Buffer packet{};
        packet[0] = 0x39;
        packet[1] = static_cast<uint8_t>((sequence & 0x0f) << 4);
        packet[2] = 0x91;
        packet[3] = 6;
        packet[4] = 0x7e;
        for (std::size_t i = 5; i < 9; ++i) packet[i] = 48;
        packet[9] = counter;
        packet[10] = 0xd2;
        packet[11] = 64;
        packet[140] = 0xd3;
        packet[141] = BytesPerPacket;
        return packet;
    }

    static void Finish(Buffer& packet) {
        auto add = [](uint32_t crc, uint8_t byte) {
            crc ^= byte;
            for (int bit = 0; bit < 8; ++bit)
                crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
            return crc;
        };
        uint32_t crc = add(0xffffffffu, 0xa2);
        for (std::size_t i = 0; i < Bytes - 4; ++i) crc = add(crc, packet[i]);
        crc = ~crc;
        for (std::size_t byte = 0; byte < 4; ++byte)
            packet[Bytes - 4 + byte] = static_cast<uint8_t>(crc >> (byte * 8));
    }
};
}
