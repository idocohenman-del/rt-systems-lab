// telemetry.hpp
// A tiny binary message format ("frame") for sensor telemetry.
//
// Every frame = fixed 16-byte HEADER + variable PAYLOAD.
// All multi-byte numbers are sent in NETWORK BYTE ORDER (big-endian), so a
// sender and receiver with different CPUs still agree on what the bytes mean.
//
//  offset  size  field
//  0       2     magic        0x1D0C  (lets the receiver spot garbage / lost sync)
//  2       1     version      1
//  3       1     type         1 = telemetry, 2 = ack
//  4       4     sequence     counts up per message
//  8       6     timestamp_us microseconds, 48-bit (enough for ~8.9 years)
//  14      2     payload_len  bytes that follow the header
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace rtlab {

constexpr std::uint16_t kMagic = 0x1D0C;
constexpr std::uint8_t kVersion = 1;
constexpr std::size_t kHeaderSize = 16;

enum class FrameType : std::uint8_t { Telemetry = 1, Ack = 2 };

struct FrameHeader {
    std::uint16_t magic = kMagic;
    std::uint8_t version = kVersion;
    FrameType type = FrameType::Telemetry;
    std::uint32_t sequence = 0;
    std::uint64_t timestamp_us = 0;   // only the low 48 bits are sent
    std::uint16_t payload_len = 0;
};

// The payload of a telemetry frame: one sensor reading.
struct SensorReading {
    std::uint16_t sensor_id = 0;
    std::int32_t value_milli = 0;   // value * 1000, so we send integers, not floats
    std::uint8_t status = 0;        // 0 = OK
};
constexpr std::size_t kReadingSize = 7;

// Header <-> bytes
void encode_header(const FrameHeader& h, std::uint8_t out[kHeaderSize]);
std::optional<FrameHeader> decode_header(const std::uint8_t in[kHeaderSize]);   // nullopt if invalid

// Reading <-> bytes
std::vector<std::uint8_t> encode_reading(const SensorReading& r);
std::optional<SensorReading> decode_reading(const std::vector<std::uint8_t>& in);

// Convenience: a full telemetry frame (header + payload) ready to send.
std::vector<std::uint8_t> make_telemetry_frame(std::uint32_t seq, std::uint64_t ts_us, const SensorReading& r);
// A header-only ack frame that echoes the sequence number.
std::vector<std::uint8_t> make_ack_frame(std::uint32_t seq, std::uint64_t ts_us);

}  // namespace rtlab
