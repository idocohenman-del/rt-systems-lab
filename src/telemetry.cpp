#include "rtlab/telemetry.hpp"

#include <arpa/inet.h>   // htons, htonl, ntohs, ntohl
#include <cstring>

namespace rtlab {

namespace {
// Write/read helpers. memcpy avoids misaligned-access problems on some CPUs.
void put16(std::uint8_t* p, std::uint16_t v) { v = htons(v); std::memcpy(p, &v, 2); }
void put32(std::uint8_t* p, std::uint32_t v) { v = htonl(v); std::memcpy(p, &v, 4); }
std::uint16_t get16(const std::uint8_t* p) { std::uint16_t v; std::memcpy(&v, p, 2); return ntohs(v); }
std::uint32_t get32(const std::uint8_t* p) { std::uint32_t v; std::memcpy(&v, p, 4); return ntohl(v); }

// There's no standard htonll for 48 bits, so write big-endian by hand: most significant byte first.
void put48(std::uint8_t* p, std::uint64_t v) {
    for (int i = 5; i >= 0; --i) { p[i] = static_cast<std::uint8_t>(v & 0xFF); v >>= 8; }
}
std::uint64_t get48(const std::uint8_t* p) {
    std::uint64_t v = 0;
    for (int i = 0; i < 6; ++i) v = (v << 8) | p[i];
    return v;
}
}  // namespace

void encode_header(const FrameHeader& h, std::uint8_t out[kHeaderSize]) {
    put16(out + 0, h.magic);
    out[2] = h.version;
    out[3] = static_cast<std::uint8_t>(h.type);
    put32(out + 4, h.sequence);
    put48(out + 8, h.timestamp_us);
    put16(out + 14, h.payload_len);
}

std::optional<FrameHeader> decode_header(const std::uint8_t in[kHeaderSize]) {
    FrameHeader h;
    h.magic = get16(in + 0);
    h.version = in[2];
    std::uint8_t type = in[3];
    if (h.magic != kMagic || h.version != kVersion) return std::nullopt;   // not our protocol
    if (type != 1 && type != 2) return std::nullopt;
    h.type = static_cast<FrameType>(type);
    h.sequence = get32(in + 4);
    h.timestamp_us = get48(in + 8);
    h.payload_len = get16(in + 14);
    return h;
}

std::vector<std::uint8_t> encode_reading(const SensorReading& r) {
    std::vector<std::uint8_t> out(kReadingSize);
    put16(out.data(), r.sensor_id);
    put32(out.data() + 2, static_cast<std::uint32_t>(r.value_milli));   // signed -> same bits
    out[6] = r.status;
    return out;
}

std::optional<SensorReading> decode_reading(const std::vector<std::uint8_t>& in) {
    if (in.size() != kReadingSize) return std::nullopt;
    SensorReading r;
    r.sensor_id = get16(in.data());
    r.value_milli = static_cast<std::int32_t>(get32(in.data() + 2));
    r.status = in[6];
    return r;
}

std::vector<std::uint8_t> make_telemetry_frame(std::uint32_t seq, std::uint64_t ts_us, const SensorReading& r) {
    auto payload = encode_reading(r);
    FrameHeader h;
    h.type = FrameType::Telemetry;
    h.sequence = seq;
    h.timestamp_us = ts_us;
    h.payload_len = static_cast<std::uint16_t>(payload.size());
    std::vector<std::uint8_t> frame(kHeaderSize);
    encode_header(h, frame.data());
    frame.insert(frame.end(), payload.begin(), payload.end());
    return frame;
}

std::vector<std::uint8_t> make_ack_frame(std::uint32_t seq, std::uint64_t ts_us) {
    FrameHeader h;
    h.type = FrameType::Ack;
    h.sequence = seq;
    h.timestamp_us = ts_us;
    std::vector<std::uint8_t> frame(kHeaderSize);
    encode_header(h, frame.data());
    return frame;
}

}  // namespace rtlab
