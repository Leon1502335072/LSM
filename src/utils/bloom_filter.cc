#include "utils/bloom_filter.h"
#include "logger/internal_log.h"

BloomFilter::BloomFilter(size_t expected_elements, double false_positive_rate)
    : expected_elements_(expected_elements), false_positive_rate_(false_positive_rate)
{
    // 通过假阳性率和预期元素个数计算哈希函数个数和bits_的长度
    double m = -static_cast<double>(expected_elements) *
                std::log(false_positive_rate) / std::pow(std::log(2), 2);
    num_bits_ = static_cast<size_t>(std::ceil(m));

    // 计算哈希函数的数量
    num_hashs_ =
        static_cast<size_t>(std::ceil(std::log(2) * m / expected_elements));

    bits_.resize(num_bits_, false);

}

BloomFilter::~BloomFilter()
{
    clear();
}

void BloomFilter::clear()
{
    bits_.assign(bits_.size(), false);
}

void BloomFilter::add(const std::string &key)
{
    for (size_t i = 0; i < num_hashs_; ++i)
    {
        bits_[hash(key, i)] = true;
    }
}

bool BloomFilter::possibly_contains(const std::string &key) const
{
    for (size_t i = 0; i < num_hashs_; ++i)
    {
        if(bits_[hash(key, i)] == false)
        {
            return false;
        }
    }

    return true;
}

std::vector<uint8_t> BloomFilter::encode()
{
    std::vector<uint8_t> data;

    // expected_elements_
    data.insert(data.end(), reinterpret_cast<uint8_t*>(&expected_elements_),
            reinterpret_cast<uint8_t*>(&expected_elements_) + sizeof(expected_elements_));
                
    // false_positive_rate_     
    data.insert(data.end(), reinterpret_cast<uint8_t*>(&false_positive_rate_),
            reinterpret_cast<uint8_t*>(&false_positive_rate_) + sizeof(false_positive_rate_));
  
    // num_bits_ 
    data.insert(data.end(), reinterpret_cast<uint8_t*>(&num_bits_),
            reinterpret_cast<uint8_t*>(&num_bits_) + sizeof(num_bits_));
  
    // num_hashes
    data.insert(data.end(), reinterpret_cast<uint8_t*>(&num_hashs_),
            reinterpret_cast<uint8_t*>(&num_hashs_) + sizeof(num_hashs_));
  
    // bits_
    size_t need_num_bytes = (num_bits_ + 7) / 8;
    for (size_t i = 0; i < need_num_bytes; ++i)
    {
        uint8_t byte = 0;
        for (size_t j = 0; j < 8; ++j)
        {
            if(i * 8 + j < num_bits_)
            {
                byte |= bits_[i * 8 + j] << j;
            }
        }
        data.push_back(byte);
    }

    return data;
}

BloomFilter BloomFilter::decode(std::vector<uint8_t>& data)
{
    size_t index = 0;
    
    // decode expected_elements_
    size_t expected_elements;
    memcpy(&expected_elements, &data[index], sizeof(expected_elements));
    index += sizeof(expected_elements);
    
    // decode false_positive_rate_
    double false_positive_rate;
    memcpy(&false_positive_rate, &data[index], sizeof(false_positive_rate));
    index += sizeof(false_positive_rate);

    // decode num_bits_
    size_t num_bits;
    memcpy(&num_bits, &data[index], sizeof(num_bits));
    index += sizeof(num_bits);

    // decode num_hashs_
    size_t num_hashs;
    memcpy(&num_hashs, &data[index], sizeof(num_hashs));
    index += sizeof(num_hashs);

    // decode bits_
    std::vector<bool> bits(num_bits, false);
    size_t need_num_bytes = (num_bits + 7) / 8;
    for (size_t i = 0; i < need_num_bytes; ++i)
    {
        uint8_t byte = data[index++];
        for (size_t j = 0; j < 8; ++j)
        {
            if(i * 8 + j < num_bits)
            {
                bits[i * 8 + j] = (byte >> j) & 1;
            }
        }
    }

    BloomFilter bf;
    bf.expected_elements_ = expected_elements;
    bf.false_positive_rate_ = false_positive_rate;
    bf.num_bits_ = num_bits;
    bf.num_hashs_ = num_hashs;
    bf.bits_ = bits;

    return bf;
}

size_t BloomFilter::hash1(const std::string &key) const
{
    std::hash<std::string> hasher;
    return hasher(key);
}
size_t BloomFilter::hash2(const std::string &key) const
{
    std::hash<std::string> hasher;
    return hasher(key + "salt");
}

size_t BloomFilter::hash(const std::string &key, size_t index) const
{
    auto h1 = hash1(key);
    auto h2 = hash2(key);
    return (h1 + index * h2) % num_bits_;
}