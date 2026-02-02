#include "wal/record.h"
#include "logger/internal_log.h"
#include <cstddef>
#include <cstring>

// ---------------------------------------------------------
// |record_len|tranc_id|op_type|key_len|key|value_len|value|
// ---------------------------------------------------------

bool Record::operator==(const Record &other) const
{
    if(tranc_id_ != other.tranc_id_ || op_type_ != other.op_type_) 
    {
        return false;
    }

    // 不需要key和value的record
    if((op_type_ == OperationType::kCreate &&  other.op_type_ == OperationType::kCreate) ||
       (op_type_ == OperationType::kCommit &&  other.op_type_ == OperationType::kCommit) ||
       (op_type_ == OperationType::kRollback &&  other.op_type_ == OperationType::kRollback))    
    {
        return true;
    }
    // 需要 key 比较的情况
    if (op_type_ == OperationType::kDelete) 
    {
        return key_ == other.key_;
    }

    // 需要 key 和 value 比较的情况
    return key_ == other.key_ && value_ == other.value_;
}

bool Record::operator!=(const Record &other) const
{
    return !(*this == other);
}

Record Record::createRecord(uint64_t tranc_id)
{
    Record record;
    record.tranc_id_ = tranc_id;
    record.op_type_ = OperationType::kCreate;
    record.record_len_ = sizeof(record_len_) + sizeof(tranc_id_) + sizeof(uint8_t);
    return record;
}

Record Record::putRecord(uint64_t tranc_id, 
                        const std::string& key,
                        const std::string& value)
{
    Record record;
    record.tranc_id_ = tranc_id;
    record.op_type_ = OperationType::kPut;
    record.key_ = key;
    record.value_ = value;
    record.record_len_ = sizeof(record_len_) + sizeof(tranc_id_) + sizeof(uint8_t) +
                         sizeof(uint16_t) + key.size() +
                         sizeof(uint16_t) + value.size();
    return record;
}
Record Record::deleteRecord(uint64_t tranc_id, const std::string& key)
{
    Record record;
    record.tranc_id_ = tranc_id;
    record.op_type_ = OperationType::kDelete;
    record.key_ = key;
    record.record_len_ = sizeof(record_len_) + sizeof(tranc_id_) + sizeof(uint8_t) + 
                         sizeof(uint16_t) + key.size();
    return record;
}

Record Record::commitRecord(uint64_t tranc_id)
{
    Record record;
    record.tranc_id_ = tranc_id;
    record.op_type_ = OperationType::kCommit;
    record.record_len_ = sizeof(record_len_) + sizeof(tranc_id_) + sizeof(uint8_t);
    return record;

}
Record Record::rollbackRecord(uint64_t tranc_id)
{
    Record record;
    record.tranc_id_ = tranc_id;
    record.op_type_ = OperationType::kRollback;
    record.record_len_ = sizeof(record_len_) + sizeof(tranc_id_) + sizeof(uint8_t);
    return record;

}
// ---------------------------------------------------------
// |record_len|tranc_id|op_type|key_len|key|value_len|value|
// ---------------------------------------------------------
std::vector<uint8_t> Record::encode() const
{
    std::vector<uint8_t> encoded_record(record_len_);
    size_t pos = 0;

    // record_len
    memcpy(encoded_record.data() + pos, &record_len_, sizeof(record_len_));
    pos += sizeof(record_len_);
    
    // tranc_id
    memcpy(encoded_record.data() + pos, &tranc_id_, sizeof(tranc_id_));
    pos += sizeof(tranc_id_);
    
    // op_type
    memcpy(encoded_record.data() + pos, &op_type_, sizeof(op_type_));
    pos += sizeof(op_type_);
    
    if(op_type_ == OperationType::kPut)
    {
        // key_len
        uint16_t key_len = key_.size();
        memcpy(encoded_record.data() + pos, &key_len, sizeof(key_len));
        pos += sizeof(key_len);
        
        // key
        memcpy(encoded_record.data() + pos, key_.data(), key_len);
        pos += key_len;
        
        // value_len
        uint16_t value_len = value_.size();
        memcpy(encoded_record.data() + pos, &value_len, sizeof(value_len));
        pos += sizeof(value_len);
        
        // value
        memcpy(encoded_record.data() + pos, value_.data(), value_len);
        pos += value_len;
    }
    else if(op_type_ == OperationType::kDelete)
    {
        // key_len
        uint16_t key_len = key_.size();
        memcpy(encoded_record.data() + pos, &key_len, sizeof(key_len));
        pos += sizeof(key_len);
        
        // key
        memcpy(encoded_record.data() + pos, key_.data(), key_len);
        pos += key_len;
    }

    return encoded_record;
}

std::vector<Record> Record::decode(const std::vector<uint8_t> &data)
{
    if(data.size() < sizeof(uint16_t) + sizeof(uint64_t) + sizeof(uint8_t))
    {
        LOG_INFO("data size too short\n")
        return {};
    }
    std::vector<Record> records;
    size_t pos = 0;
    while (pos < data.size())
    {
        // read record_len_
        uint16_t record_len;
        std::memcpy(&record_len, data.data() + pos, sizeof(record_len));
        pos += sizeof(record_len);

        // read tranc_id_
        uint64_t tranc_id;
        std::memcpy(&tranc_id, data.data() + pos, sizeof(tranc_id));
        pos += sizeof(tranc_id);

        // read op_type_
        OperationType op_type;
        std::memcpy(&op_type, data.data() + pos, sizeof(op_type));
        pos += sizeof(op_type);

        Record record;
        record.record_len_ = record_len;
        record.tranc_id_ = tranc_id;
        record.op_type_ = op_type;

        if(op_type == OperationType::kPut)
        {
            // read key_len
            uint16_t key_len;
            std::memcpy(&key_len, data.data() + pos, sizeof(key_len));
            pos += sizeof(key_len);

            // read key
            record.key_ = std::string(
                reinterpret_cast<const char *>(data.data() + pos), key_len);
            pos += key_len;

            // read value_len
            uint16_t value_len;
            std::memcpy(&value_len, data.data() + pos, sizeof(value_len));
            pos += sizeof(value_len);

            // read value
            record.value_ = std::string(
                reinterpret_cast<const char *>(data.data() + pos), value_len);
            pos += value_len;
        }
        else if(op_type == OperationType::kDelete)
        {
            // read key_len
            uint16_t key_len;
            std::memcpy(&key_len, data.data() + pos, sizeof(key_len));
            pos += sizeof(key_len);

            // read key
            record.key_ = std::string(
                reinterpret_cast<const char *>(data.data() + pos), key_len);
            pos += key_len;
        }
        records.push_back(record);
    }
    return records;
}