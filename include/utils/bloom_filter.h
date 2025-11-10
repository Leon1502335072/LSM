#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

class BloomFilter 
{

public:
    BloomFilter() = default;
    BloomFilter(size_t expected_elements, double false_positive_rate);
    ~BloomFilter();

    void add(const std::string &key);
    bool possibly_contains(const std::string &key) const;
    std::vector<uint8_t> encode();
    static BloomFilter decode(std::vector<uint8_t>& data);

    void clear();

private:
    size_t hash1(const std::string &key) const;
    size_t hash2(const std::string &key) const;

    size_t hash(const std::string &key, size_t index) const;
private:
    size_t expected_elements_;
    double false_positive_rate_;
    size_t num_hashs_;
    size_t num_bits_;
    // 底层是用一个一个的bit位存的
    std::vector<bool> bits_;
};
