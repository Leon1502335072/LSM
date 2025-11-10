#include <gtest/gtest.h>
#include <vector>
#include <string>
#include <tuple>
#include <memory>
#include <iostream>
#include "skiplist/skiplist.h"
#include "logger/internal_log.h"

class SkipListTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        skiplist = std::make_unique<SkipList>(16);
    }

    void TearDown() override
    {
        skiplist.reset();
    }
    std::unique_ptr<SkipList> skiplist;
};

TEST_F(SkipListTest, PutAndGet) 
{
    skiplist->put("key1", "value1", 1);
    skiplist->put("key2", "value2", 1);
    
    auto iter1 = skiplist->get("key1", 0);
    auto iter2 = skiplist->get("key2", 0);
    auto iter3 = skiplist->get("key3", 0);  // 不存在的key
    
    EXPECT_FALSE(iter1.is_end());
    EXPECT_FALSE(iter2.is_end());
    EXPECT_TRUE(iter3.is_end());  // 不存在的key应该返回end迭代器
    
    if (!iter1.is_end()) {
        EXPECT_EQ(iter1.get_key(), "key1");
        EXPECT_EQ(iter1.get_value(), "value1");
    }
    
    if (!iter2.is_end()) {
        EXPECT_EQ(iter2.get_key(), "key2");
        EXPECT_EQ(iter2.get_value(), "value2");
    }
}

// 测试删除功能
TEST_F(SkipListTest, Remove) 
{
    skiplist->put("key1", "value1", 1);
    skiplist->put("key2", "value2", 1);
    
    skiplist->remove("key1");
    
    auto iter1 = skiplist->get("key1", 0);
    auto iter2 = skiplist->get("key2", 0);
    
    EXPECT_TRUE(iter1.is_end());
    EXPECT_FALSE(iter2.is_end());
}

// 测试事务ID功能
TEST_F(SkipListTest, TransactionId) 
{
    skiplist->put("key1", "value1", 1);
    skiplist->put("key1", "value2", 2);
    skiplist->put("key1", "value3", 3);
    
    // 查询事务ID为2的记录
    auto iter = skiplist->get("key1", 2);
    
    EXPECT_FALSE(iter.is_end());
    EXPECT_EQ(iter.get_value(), "value2");
    EXPECT_EQ(iter.get_tranc_id(), 2);
}

// 测试迭代器的功能
TEST_F(SkipListTest, Iterator)
{
    std::vector<std::string> keys{"a", "b", "c"};
    std::vector<std::string> values{"val_a", "val_b", "val_c"};
    for (size_t i = 0; i < keys.size(); ++i) 
    {
        skiplist->put(keys[i], values[i], 1);
    }

    auto it = skiplist->begin();
    std::vector<std::string> res;
    while (!it.is_end())
    {
        res.push_back(it.get_key());
        ++it;
    }

    EXPECT_EQ(res, keys);
}

// 测试Flush功能
TEST_F(SkipListTest, Flush) 
{
    skiplist->put("key1", "value1", 1);
    skiplist->put("key2", "value2", 2);
    
    auto result = skiplist->flush();
    
    EXPECT_EQ(result.size(), 2);
    EXPECT_EQ(std::get<0>(result[0]), "key1");
    EXPECT_EQ(std::get<1>(result[0]), "value1");
    EXPECT_EQ(std::get<2>(result[0]), 1);
    EXPECT_EQ(std::get<0>(result[1]), "key2");
    EXPECT_EQ(std::get<1>(result[1]), "value2");
    EXPECT_EQ(std::get<2>(result[1]), 2);
}

// 更安全的测试用例
TEST_F(SkipListTest, MonotonyPredicate) 
{
    // 先插入一些测试数据
    skiplist->put("apple", "value1", 1);
    skiplist->put("banana", "value2", 1);
    skiplist->put("cherry", "value3", 1);
    skiplist->put("date", "value4", 1);
    
    // 简单的谓词函数 - 查找key等于"banana"
    auto result = skiplist->iters_monotony_predicate([](const std::string& key) {
        if (key == "banana") return 0;
        if (key < "banana") return 1;  // 还需要向右找
        return -1;  // 已经过了，需要向左找
    });
    
    EXPECT_TRUE(result.has_value());
    
    if (result.has_value()) 
    {
        auto [begin_iter, end_iter] = result.value();
        // LOG_INFO("{}\n", begin_iter.get_key());
        // if(end_iter.is_valid())
        // {
        //     LOG_INFO("{}\n", end_iter.get_key());
        // }

        // 检查begin_iter是否有效
        EXPECT_FALSE(begin_iter.is_end());
        
        std::vector<std::string> result_keys;
        auto current = begin_iter;
        
        while (current != end_iter && !current.is_end())
        {
            result_keys.push_back(current.get_key());
            ++current;
        }
        // 添加调试信息
        // LOG_INFO("Found {} keys:\n", result_keys.size());
        // for (const auto& key : result_keys) 
        // {
        //     LOG_INFO("{}\n", key);
        // }
        EXPECT_EQ(result_keys.size(), 1);
        if (!result_keys.empty()) 
        {
            EXPECT_EQ(result_keys[0], "banana");
        }
    }
}
// 测试空跳表
TEST_F(SkipListTest, EmptySkipList) {
    auto iter = skiplist->begin();
    EXPECT_TRUE(iter.is_end());
    
    auto result = skiplist->flush();
    EXPECT_TRUE(result.empty());
}

// 测试重复插入相同key
TEST_F(SkipListTest, DuplicateKeys) 
{
    skiplist->put("key1", "value1", 1);
    skiplist->put("key1", "value2", 1); // 相同事务ID，应该更新
    
    auto iter = skiplist->get("key1", 1);
    EXPECT_FALSE(iter.is_end());
    EXPECT_EQ(iter.get_value(), "value2");
}

// 测试边界情况
TEST_F(SkipListTest, EdgeCases) 
{
    // 测试空key
    skiplist->put("", "empty_key_value", 1);
    auto iter = skiplist->get("", 0);
    EXPECT_FALSE(iter.is_end());
    EXPECT_EQ(iter.get_value(), "empty_key_value");
    
    // 测试空value
    skiplist->put("empty_value_key", "", 1);
    iter = skiplist->get("empty_value_key", 0);
    EXPECT_FALSE(iter.is_end());
    EXPECT_TRUE(iter.get_value().empty());
}

int main(int argc, char** argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}