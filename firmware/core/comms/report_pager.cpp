#include "core/comms/report_pager.h"

#include <algorithm>

#include "core/util/cbor.h"

namespace skyblip::comms {

namespace {

int field_bytes(const ReportField& field, const uint32_t* values) {
    switch (field.kind) {
        case ReportFieldKind::Unsigned:
            return cbor::unsigned_entry_bytes(field.key, field.unsigned_value);
        case ReportFieldKind::Integer:
            return cbor::integer_entry_bytes(field.key, field.integer_value);
        case ReportFieldKind::Boolean: return cbor::boolean_entry_bytes(field.key);
        case ReportFieldKind::Text: return cbor::text_entry_bytes(field.key, field.text);
        case ReportFieldKind::UnsignedArray:
            return cbor::unsigned_array_entry_bytes(field.key, values + field.array.offset,
                                                    field.array.count);
    }
    return 0;
}

void write_field(cbor::Writer& writer, const ReportField& field, const uint32_t* values) {
    switch (field.kind) {
        case ReportFieldKind::Unsigned: writer.add_unsigned(field.key, field.unsigned_value); break;
        case ReportFieldKind::Integer: writer.add_integer(field.key, field.integer_value); break;
        case ReportFieldKind::Boolean:
            writer.add_boolean(field.key, field.unsigned_value != 0);
            break;
        case ReportFieldKind::Text: writer.add_text(field.key, field.text); break;
        case ReportFieldKind::UnsignedArray:
            writer.add_unsigned_array(field.key, values + field.array.offset, field.array.count);
            break;
    }
}

bool take_header(cbor::MapBudget& budget, const ReportSchema& schema, uint8_t group, int part) {
    return budget.take(cbor::unsigned_entry_bytes(link::kCommandKey,
                                                  static_cast<uint8_t>(schema.command))) &&
           (!schema.grouped || budget.take(cbor::unsigned_entry_bytes(schema.group_key, group))) &&
           budget.take(cbor::unsigned_entry_bytes(schema.part_key, static_cast<uint64_t>(part))) &&
           budget.take(cbor::boolean_entry_bytes(schema.more_key));
}

}

bool report_fits(const ReportSchema& schema, const ReportField* fields, int count,
                 const uint32_t* values, int payload_bytes) {
    int widest = 0;
    for (int i = 0; i < count; i++) widest = std::max(field_bytes(fields[i], values), widest);
    cbor::MapBudget budget(payload_bytes);
    return take_header(budget, schema, schema.max_group, count) && budget.take(widest);
}

int report_next_frame(const ReportSchema& schema, const ReportField* fields, int count,
                      const uint32_t* values, int& at, int& part, int payload_bytes, uint8_t* out,
                      int capacity) {
    if (at >= count) return 0;

    const int room = std::min(payload_bytes, capacity);
    const uint8_t group = fields[at].group;
    cbor::MapBudget budget(room);
    if (!take_header(budget, schema, group, part)) return 0;
    int packed = 0;
    while (at + packed < count && (!schema.grouped || fields[at + packed].group == group) &&
           budget.take(field_bytes(fields[at + packed], values))) {
        packed++;
    }
    if (packed == 0) return 0;

    cbor::Writer writer(out, room);
    writer.add_code(link::kCommandKey, schema.command);
    if (schema.grouped) writer.add_unsigned(schema.group_key, group);
    writer.add_unsigned(schema.part_key, static_cast<uint64_t>(part));
    writer.add_boolean(schema.more_key, at + packed < count);
    for (int i = 0; i < packed; i++) write_field(writer, fields[at + i], values);
    const int bytes = writer.finish();
    if (bytes == 0) return 0;

    at += packed;
    part++;
    return bytes;
}

}
