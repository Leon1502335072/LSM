#include <gtest/gtest.h>
#include <vector>
#include <string>
#include <tuple>
#include <memory>
#include <iostream>
#include "wal/record.h"

class RecordTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        // 测试数据准备
        tranc_id_ = 1;
        test_key_ = "test_key";
        test_value_ = "test_value";
    }

    void TearDown() override
    {
    }

    uint64_t tranc_id_;
    std::string test_key_;
    std::string test_value_;
};

// 1 测试创建记录
TEST_F(RecordTest, CreateRecord)
{
    Record record = Record::createRecord(tranc_id_);
    EXPECT_EQ(record.tranc_id_, tranc_id_);
    EXPECT_EQ(record.op_type_, OperationType::kCreate);
    EXPECT_TRUE(record.key_.empty());
    EXPECT_TRUE(record.value_.empty());
    EXPECT_EQ(record.record_len_, sizeof(record.record_len_) + sizeof(record.tranc_id_) + sizeof(uint8_t));
}

// 2 测试Put记录
TEST_F(RecordTest, PutRecord)
{
    Record record = Record::putRecord(tranc_id_, test_key_, test_value_);
    EXPECT_EQ(record.tranc_id_, tranc_id_);
    EXPECT_EQ(record.op_type_, OperationType::kPut);
    EXPECT_EQ(record.key_, test_key_);
    EXPECT_EQ(record.value_, test_value_);
    EXPECT_EQ(record.record_len_, sizeof(record.record_len_) + sizeof(record.tranc_id_) + sizeof(uint8_t) +
                                 sizeof(uint16_t) + test_key_.size() +
                                 sizeof(uint16_t) + test_value_.size());
}

// 3 测试Delete记录
TEST_F(RecordTest, DeleteRecord)
{
    Record record = Record::deleteRecord(tranc_id_, test_key_);
    EXPECT_EQ(record.tranc_id_, tranc_id_);
    EXPECT_EQ(record.op_type_, OperationType::kDelete);
    EXPECT_EQ(record.key_, test_key_);
    EXPECT_TRUE(record.value_.empty());
    EXPECT_EQ(record.record_len_, sizeof(record.record_len_) + sizeof(record.tranc_id_) + sizeof(uint8_t) +
                                 sizeof(uint16_t) + test_key_.size());
}

// 4 测试Commit记录
TEST_F(RecordTest, CommitRecord)
{
    Record record = Record::commitRecord(tranc_id_);
    EXPECT_EQ(record.tranc_id_, tranc_id_);
    EXPECT_EQ(record.op_type_, OperationType::kCommit);
    EXPECT_TRUE(record.key_.empty());
    EXPECT_TRUE(record.value_.empty());
    EXPECT_EQ(record.record_len_, sizeof(record.record_len_) + sizeof(record.tranc_id_) + sizeof(uint8_t));
}

// 5 测试Rollback记录
TEST_F(RecordTest, RollbackRecord)
{
    Record record = Record::rollbackRecord(tranc_id_);
    EXPECT_EQ(record.tranc_id_, tranc_id_);
    EXPECT_EQ(record.op_type_, OperationType::kRollback);
    EXPECT_TRUE(record.key_.empty());
    EXPECT_TRUE(record.value_.empty());
    EXPECT_EQ(record.record_len_, sizeof(record.record_len_) + sizeof(record.tranc_id_) + sizeof(uint8_t));
}

// 6 测试编码和解码 - Put记录
TEST_F(RecordTest, EncodeDecodePut)
{
    Record original = Record::putRecord(tranc_id_, test_key_, test_value_);
    std::vector<uint8_t> encoded = original.encode();
    std::vector<Record> decoded = Record::decode(encoded);
    
    EXPECT_EQ(decoded.size(), 1);
    Record& result = decoded[0];
    EXPECT_EQ(result.tranc_id_, original.tranc_id_);
    EXPECT_EQ(result.op_type_, original.op_type_);
    EXPECT_EQ(result.key_, original.key_);
    EXPECT_EQ(result.value_, original.value_);
    EXPECT_EQ(result.record_len_, original.record_len_);
}

// 7 测试编码和解码 - Delete记录
TEST_F(RecordTest, EncodeDecodeDelete)
{
    Record original = Record::deleteRecord(tranc_id_, test_key_);
    std::vector<uint8_t> encoded = original.encode();
    std::vector<Record> decoded = Record::decode(encoded);
    
    EXPECT_EQ(decoded.size(), 1);
    Record& result = decoded[0];
    EXPECT_EQ(result.tranc_id_, original.tranc_id_);
    EXPECT_EQ(result.op_type_, original.op_type_);
    EXPECT_EQ(result.key_, original.key_);
    EXPECT_EQ(result.value_, original.value_);
    EXPECT_EQ(result.record_len_, original.record_len_);
}

// 8 测试编码和解码 - 控制记录（Create, Commit, Rollback）
TEST_F(RecordTest, EncodeDecodeControlRecords)
{
    std::vector<Record> control_records = {
        Record::createRecord(tranc_id_),
        Record::commitRecord(tranc_id_),
        Record::rollbackRecord(tranc_id_)
    };
    
    for (const auto& original : control_records) 
    {
        std::vector<uint8_t> encoded = original.encode();
        std::vector<Record> decoded = Record::decode(encoded);
        
        EXPECT_EQ(decoded.size(), 1);
        Record& result = decoded[0];
        EXPECT_EQ(result.tranc_id_, original.tranc_id_);
        EXPECT_EQ(result.op_type_, original.op_type_);
        EXPECT_EQ(result.key_, original.key_);
        EXPECT_EQ(result.value_, original.value_);
        EXPECT_EQ(result.record_len_, original.record_len_);
    }
}

// 9 测试多个记录的编码和解码
TEST_F(RecordTest, MultipleRecordsEncodeDecode)
{
    std::vector<Record> original_records = {
        Record::createRecord(tranc_id_),
        Record::putRecord(tranc_id_, test_key_, test_value_),
        Record::deleteRecord(tranc_id_, test_key_),
        Record::commitRecord(tranc_id_)
    };
    
    // 合并所有记录的编码
    std::vector<uint8_t> all_encoded;
    for (const auto& record : original_records) 
    {
        std::vector<uint8_t> encoded = record.encode();
        all_encoded.insert(all_encoded.end(), encoded.begin(), encoded.end());
    }
    
    // 解码
    std::vector<Record> decoded = Record::decode(all_encoded);
    
    // 验证
    EXPECT_EQ(decoded.size(), original_records.size());
    for (size_t i = 0; i < original_records.size(); ++i) 
    {
        const auto& original = original_records[i];
        const auto& result = decoded[i];
        EXPECT_EQ(result.tranc_id_, original.tranc_id_);
        EXPECT_EQ(result.op_type_, original.op_type_);
        EXPECT_EQ(result.key_, original.key_);
        EXPECT_EQ(result.value_, original.value_);
    }
}

// 10 测试边界情况 - 空数据
TEST_F(RecordTest, EmptyDataDecode)
{
    std::vector<uint8_t> empty_data;
    std::vector<Record> decoded = Record::decode(empty_data);
    EXPECT_TRUE(decoded.empty());
}

// 11 测试边界情况 - 不完整数据
TEST_F(RecordTest, IncompleteDataDecode)
{
    std::vector<uint8_t> incomplete_data(5);  // 小于最小记录大小
    std::vector<Record> decoded = Record::decode(incomplete_data);
    EXPECT_TRUE(decoded.empty());
}

// 12 测试边界情况 - 空键和空值
TEST_F(RecordTest, EmptyKeyAndValue)
{
    std::string empty_key = "";
    std::string empty_value = "";
    
    Record put_record = Record::putRecord(tranc_id_, empty_key, empty_value);
    std::vector<uint8_t> encoded = put_record.encode();
    std::vector<Record> decoded = Record::decode(encoded);
    
    EXPECT_EQ(decoded.size(), 1);
    EXPECT_EQ(decoded[0].key_, empty_key);
    EXPECT_EQ(decoded[0].value_, empty_value);
    
    Record delete_record = Record::deleteRecord(tranc_id_, empty_key);
    encoded = delete_record.encode();
    decoded = Record::decode(encoded);
    
    EXPECT_EQ(decoded.size(), 1);
    EXPECT_EQ(decoded[0].key_, empty_key);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}