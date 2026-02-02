#pragma once
#include <cstdint>
#include <string>
#include <vector>

enum class OperationType : uint8_t
{
    kPut = 1,
    kDelete,
    kCommit,
    kRollback, 
    kCreate
};

class Record
{
public:
    static Record createRecord(uint64_t tranc_id);
    static Record putRecord(uint64_t tranc_id, const std::string& key,
                                    const std::string& value);
    static Record deleteRecord(uint64_t tranc_id, const std::string& key);
    static Record commitRecord(uint64_t tranc_id);
    static Record rollbackRecord(uint64_t tranc_id);

    std::vector<uint8_t> encode() const;
    static std::vector<Record> decode(const std::vector<uint8_t> &data);

    bool operator==(const Record &other) const;
    bool operator!=(const Record &other) const;

public:
    uint64_t tranc_id_;
    OperationType op_type_;
    std::string key_;
    std::string value_;
    uint16_t record_len_;
};
