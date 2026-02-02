#pragma once
#include <cstdint>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

// offset, first_key, last_key
class BlockMeta
{
public:
    size_t offset_;             // block int sst
    std::string first_key_;     // in one block
    std::string last_key_;      // in one block

public:
    BlockMeta();
    BlockMeta(size_t offset, const std::string &first_key, 
                            const std::string &last_key);
    static void encode_meta_to_slice(std::vector<BlockMeta> &meta_entries,
                                    std::vector<uint8_t>& metadata);

    static std::vector<BlockMeta> decode_meta_from_slice(std::vector<uint8_t> &metadata);
};