#ifndef SKYBLIP_CORE_COMMS_REPORT_PAGER_H
#define SKYBLIP_CORE_COMMS_REPORT_PAGER_H

#include <cstdint>

#include "core/comms/link_registry.h"

namespace skyblip::comms {

enum class ReportFieldKind : uint8_t { Unsigned, Integer, Boolean, Text, UnsignedArray };

struct ReportSchema {
    link::Command command;
    uint8_t part_key;
    uint8_t more_key;
    bool grouped{false};
    uint8_t group_key{0};
    uint8_t max_group{0};
};

struct ReportField {
    uint8_t key;
    ReportFieldKind kind;
    uint8_t group;
    union {
        uint32_t unsigned_value;
        int32_t integer_value;
        const char* text;
        struct {
            uint16_t offset;
            uint16_t count;
        } array;
    };
};

bool report_fits(const ReportSchema& schema, const ReportField* fields, int count,
                 const uint32_t* values, int payload_bytes);
int report_next_frame(const ReportSchema& schema, const ReportField* fields, int count,
                      const uint32_t* values, int& at, int& part, int payload_bytes, uint8_t* out,
                      int capacity);

template <int MaxFields, int MaxValues>
class ReportPager {
   public:
    explicit ReportPager(const ReportSchema& schema) : schema_(schema) {}

    bool exhausted() const { return at_ >= count_; }

    bool fits(int payload_bytes) const {
        return report_fits(schema_, fields_, count_, values_, payload_bytes);
    }

    int next_frame(int payload_bytes, uint8_t* out, int capacity) {
        return report_next_frame(schema_, fields_, count_, values_, at_, part_, payload_bytes, out,
                                 capacity);
    }

    template <class Group>
    void set_group(Group group) {
        group_ = static_cast<uint8_t>(group);
    }

    void add_unsigned(uint8_t key, uint32_t value) {
        if (ReportField* field = append(key, ReportFieldKind::Unsigned))
            field->unsigned_value = value;
    }

    template <class Code>
    void add_code(uint8_t key, Code code) {
        add_unsigned(key, static_cast<uint32_t>(code));
    }

    void add_integer(uint8_t key, int32_t value) {
        if (ReportField* field = append(key, ReportFieldKind::Integer))
            field->integer_value = value;
    }

    void add_boolean(uint8_t key, bool value) {
        if (ReportField* field = append(key, ReportFieldKind::Boolean))
            field->unsigned_value = value ? 1u : 0u;
    }

    void add_text(uint8_t key, const char* text) {
        if (ReportField* field = append(key, ReportFieldKind::Text)) field->text = text;
    }

    void add_array(uint8_t key, const uint32_t* items, int length) {
        if (length < 0 || length > MaxValues - value_count_) return;
        ReportField* field = append(key, ReportFieldKind::UnsignedArray);
        if (field == nullptr) return;
        field->array = {static_cast<uint16_t>(value_count_), static_cast<uint16_t>(length)};
        for (int i = 0; i < length; i++) values_[value_count_++] = items[i];
    }

   private:
    ReportField* append(uint8_t key, ReportFieldKind kind) {
        if (count_ >= MaxFields) return nullptr;
        ReportField& field = fields_[count_++];
        field.key = key;
        field.kind = kind;
        field.group = group_;
        return &field;
    }

    ReportSchema schema_;
    uint32_t values_[MaxValues]{};
    ReportField fields_[MaxFields]{};
    int count_{0};
    int value_count_{0};
    int at_{0};
    int part_{0};
    uint8_t group_{0};
};

}

#endif
