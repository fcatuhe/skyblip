#include "hardware/parts/lr2021/bytes.h"
#include "hardware/parts/lr2021/lr2021.h"

namespace skyblip::parts {

using lr2021::be16;
using lr2021::put_be16;
using lr2021::put_be32;

namespace {

uint16_t rssi_avg_raw(const uint8_t* status) {
    return static_cast<uint16_t>((status[2] << 1) | ((status[4] >> 2) & 0x01));
}

uint16_t rssi_high_raw(const uint8_t* status) {
    return static_cast<uint16_t>((status[3] << 1) | (status[4] & 0x01));
}

int8_t dbm_of(uint16_t raw) {
    const int dbm = -(raw / 2);
    return static_cast<int8_t>(dbm < -128 ? -128 : dbm);
}

}

Lr2021Event Lr2021::poll(uint8_t* frames, size_t capacity) {
    Lr2021Event event{};
    if (mode_ != Lr2021Mode::Receive || capacity < lr2021::kFifoFrameBytes) return event;
    if (frames_waiting_ == 0 && take_snapshot() != Status::Ok) {
        event.type = Lr2021EventType::Fault;
        return event;
    }
    const size_t room = capacity / lr2021::kFifoFrameBytes;
    const uint8_t count = static_cast<uint8_t>(frames_waiting_ < room ? frames_waiting_ : room);
    if (count == 0) return event;
    if (read_frames(frames, count, event) != Status::Ok) {
        event.type = Lr2021EventType::Fault;
        return event;
    }
    frames_waiting_ = static_cast<uint8_t>(frames_waiting_ - count);
    frames_since_clear_ = static_cast<uint16_t>(frames_since_clear_ + count);
    since_frame_ms_ = 0;
    event.type = Lr2021EventType::Frame;
    event.frames = count;
    return event;
}

Status Lr2021::take_snapshot() {
    uint16_t packets_before = 0;
    Status status = read_packets(packets_before);
    if (status != Status::Ok) return status;
    const uint16_t whole =
        static_cast<uint16_t>(packets_before - packets_at_clear_ - frames_since_clear_);
    if (whole == 0) return Status::Ok;
    uint8_t packet[6] = {};
    uint8_t level[2] = {};
    uint8_t fifo_flags[2] = {};
    uint16_t packets_after = 0;
    uint8_t clear[4];
    put_be32(clear, lr2021::kIrqAll);
    status = read(lr2021::kGetOokPacketStatus, packet, sizeof(packet));
    if (status == Status::Ok) status = read(lr2021::kGetRxFifoLevel, level, sizeof(level));
    if (status == Status::Ok)
        status = read(lr2021::kGetAndClearFifoIrqFlags, fifo_flags, sizeof(fifo_flags));
    if (status == Status::Ok) status = read_packets(packets_after);
    if (status == Status::Ok) status = command(lr2021::kClearIrq, clear, sizeof(clear));
    if (status != Status::Ok) return status;
    if ((fifo_flags[0] & lr2021::kFifoOverflow) != 0) {
        const uint32_t lost =
            (be16(level) + lr2021::kFifoFrameBytes - 1u) / lr2021::kFifoFrameBytes;
        overflow_drops_ += lost != 0 ? lost : 1;
        return restart_receive();
    }
    newest_rssi_valid_ = packets_before == packets_after;
    newest_rssi_high_raw_ = rssi_high_raw(packet);
    newest_rssi_avg_raw_ = rssi_avg_raw(packet);
    newest_lqi_raw_ = packet[5];
    if (packets_before != packets_after) {
        split_counts_++;
        const uint16_t landed = be16(level) / lr2021::kFifoFrameBytes;
        frames_waiting_ = static_cast<uint8_t>(whole < landed ? whole : landed);
        return Status::Ok;
    }
    return check_framing(whole, be16(level));
}

Status Lr2021::check_framing(uint16_t whole, uint16_t level) {
    const int32_t excess =
        static_cast<int32_t>(level) - static_cast<int32_t>(whole) * lr2021::kFifoFrameBytes;
    if (excess > 0 && excess < lr2021::kFifoFrameBytes) {
        uint16_t packets = 0;
        uint8_t again[2] = {};
        delay_.wait_at_least_us(lr2021::kInFlightGrowthUs);
        Status status = read_packets(packets);
        if (status == Status::Ok) status = read(lr2021::kGetRxFifoLevel, again, sizeof(again));
        if (status != Status::Ok) return status;
        const uint16_t counted =
            static_cast<uint16_t>(packets - packets_at_clear_ - frames_since_clear_);
        if (counted != whole || be16(again) != level) {
            in_flight_++;
            frames_waiting_ = static_cast<uint8_t>(whole);
            return Status::Ok;
        }
        stranded_resyncs_++;
    }
    if (excess < 0) short_resyncs_++;
    if (excess != 0) return resync_framing(whole);
    frames_waiting_ = static_cast<uint8_t>(whole);
    return Status::Ok;
}

Status Lr2021::resync_framing(uint16_t whole) {
    framing_resyncs_++;
    resync_drops_ += whole;
    return restart_receive();
}

Status Lr2021::read_frames(uint8_t* frames, uint8_t count, Lr2021Event& event) {
    if (wait_busy_low(lr2021::kCommandBusyCeilingUs) != Status::Ok) {
        reset_owed_ = true;
        return Status::Timeout;
    }
    uint8_t opcode[2] = {};
    uint8_t status[2] = {};
    put_be16(opcode, lr2021::kReadRadioRxFifo);
    spi_.select(true);
    transactions_++;
    const bool moved =
        spi_.transfer(opcode, status, sizeof(opcode)) &&
        spi_.transfer(nullptr, frames, static_cast<size_t>(count) * lr2021::kFifoFrameBytes);
    spi_.select(false);
    if (!moved) {
        reset_owed_ = true;
        return Status::Down;
    }
    note_status(status);
    last_opcode_ = lr2021::kReadRadioRxFifo;
    event.rssi_valid = frames_waiting_ == count && newest_rssi_valid_;
    if (event.rssi_valid) {
        event.rssi_dbm = dbm_of(newest_rssi_high_raw_);
        event.rssi_high_raw = newest_rssi_high_raw_;
        event.rssi_avg_raw = newest_rssi_avg_raw_;
        event.lqi_raw = newest_lqi_raw_;
    }
    return Status::Ok;
}

}
