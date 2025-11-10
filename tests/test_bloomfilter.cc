#include "logger/internal_log.h"
#include "utils/bloom_filter.h"
#include "utils/files.h"
#include <filesystem>
#include <gtest/gtest.h>
#include <random>


class FileTest : public ::testing::Test 
{
protected:
    void SetUp() override 
    {
        if (!std::filesystem::exists("test_data")) 
        {
            std::filesystem::create_directory("test_data");
        }
    }

    void TearDown() override 
    {

        std::filesystem::remove_all("test_data");
    }

    std::vector<uint8_t> generate_random_data(size_t size)
    {
        std::vector<uint8_t> data(size);
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_int_distribution<> dis(0, 255);

        for (size_t i = 0; i < size; ++i)
        {
            data[i] = static_cast<uint8_t>(dis(gen));
        }
        return data;
    }
};

// 综合测试布隆过滤器的功能
TEST(BloomFilterTest, ComprehensiveTest) 
{
    // 创建布隆过滤器，预期插入1000个元素，假阳性率为0.01
    BloomFilter bf(100, 0.1);

    // 添加一些键
    for (int i = 0; i < 100; ++i) 
    {
        bf.add("key" + std::to_string(i));
    }

    // 检查存在的键
    for (int i = 0; i < 100; ++i) 
    {
        EXPECT_TRUE(bf.possibly_contains("key" + std::to_string(i)))
            << "Key key" << i << " should be found in the Bloom Filter";
    }

    // 检查不存在的键
    int false_positives = 0;
    for (int i = 100; i < 200; ++i) 
    {
        if (bf.possibly_contains("key" + std::to_string(i))) 
        {
            ++false_positives;
        }
    }

    // 计算假阳性率
    double false_positive_rate = static_cast<double>(false_positives) / 100;

    // 预期的假阳性率是0.1，允许一些误差（例如0.2）
    EXPECT_LE(false_positive_rate, 0.2)
        << "False positive rate should be less than or equal to 0.2, but got "
        << false_positive_rate;

    // 输出假阳性率
    #ifdef LSM_DEBUG
        std::cout << "False positive rate: " << false_positive_rate << std::endl;
    #endif
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}