#include "block/block_meta.h"
#include "logger/internal_log.h"
#include <cstring>



BlockMeta::BlockMeta() 
    : offset_(0), first_key_(""), last_key_(""){ }
BlockMeta::BlockMeta(size_t offset, const std::string &first_key, 
                                    const std::string &last_key)
                                    : offset_(offset)
                                    , first_key_(first_key)
                                    , last_key_(last_key){ }

void BlockMeta::encode_meta_to_slice(std::vector<BlockMeta> &meta_entries,
                                std::vector<uint8_t>& metadata)
{
    // 1 total size
    uint32_t num_meta_entries = meta_entries.size();
    size_t total_size = sizeof(uint32_t);
    
    for(const auto& meta : meta_entries)
    {
        total_size += sizeof(uint32_t)              // offset
                    + sizeof(uint16_t)              // first key len
                    + meta.first_key_.size()        // first key
                    + sizeof(uint16_t)              // last key len
                    + meta.last_key_.size();        // last key 
    }

    // hash space
    total_size += sizeof(uint32_t);

    // 2 resize space
    metadata.resize(total_size);
    uint8_t *destptr = metadata.data();
    
    // 3 write num_meta_entries -> metadata
    memcpy(destptr, &num_meta_entries, sizeof(uint32_t));
    destptr += sizeof(uint32_t);
    
    // meta_entries -> metadata
    for(const auto& meta : meta_entries)
    {
        // offset
        uint32_t offset32 = static_cast<uint32_t>(meta.offset_);
        memcpy(destptr, &offset32, sizeof(uint32_t));
        destptr += sizeof(uint32_t);

        // first key len
        uint16_t first_len = static_cast<uint16_t>(meta.first_key_.size());
        memcpy(destptr, &first_len, sizeof(uint16_t));
        destptr += sizeof(uint16_t);

        // first key
        memcpy(destptr, meta.first_key_.data(), first_len);
        destptr += first_len;

        // last key len
        uint16_t last_len = static_cast<uint16_t>(meta.last_key_.size());
        memcpy(destptr, &last_len, sizeof(uint16_t));
        destptr += sizeof(uint16_t);

        // last key
        memcpy(destptr, meta.last_key_.data(), last_len);
        destptr += last_len;
    }

    // hash
    const uint8_t *data_start = metadata.data() + sizeof(uint32_t);

    const uint8_t *data_end = destptr;
    size_t data_len = data_end - data_start;

    uint32_t computed_hash = std::hash<std::string_view>{}(
        std::string_view(reinterpret_cast<const char *>(data_start), data_len)
    );

    memcpy(destptr, &computed_hash, sizeof(uint32_t));

}

std::vector<BlockMeta> BlockMeta::BlockMeta::decode_meta_from_slice(std::vector<uint8_t> &metadata)
{
    std::vector<BlockMeta> meta_entries;
    
    if(metadata.size() < sizeof(uint32_t) * 2)
    {
        LOG_ERROR("Invalid metadata size\n");
        throw std::runtime_error("Invalid metadata size");
    }
    const uint8_t *srcptr = metadata.data();

    // num of entries
    uint32_t num_meta_entries;
    memcpy(&num_meta_entries, srcptr, sizeof(uint32_t));
    srcptr += sizeof(uint32_t);

    // every meta entry
    for (uint32_t i = 0; i < num_meta_entries; ++i)
    {
        BlockMeta meta;
        
        // read offset
        uint32_t offset;
        memcpy(&offset, srcptr, sizeof(uint32_t));
        meta.offset_ = offset;                      // ! 忘记赋值了
        srcptr += sizeof(uint32_t);

        // read first key len
        uint16_t first_key_len;
        memcpy(&first_key_len, srcptr, sizeof(uint16_t));
        srcptr += sizeof(uint16_t);

        // read first key
        meta.first_key_.assign(reinterpret_cast<const char *>(srcptr), first_key_len);
        srcptr += first_key_len;

        // read last key len
        uint16_t last_key_len;
        memcpy(&last_key_len, srcptr, sizeof(uint16_t));
        srcptr += sizeof(uint16_t);
        
        // read last key 
        meta.last_key_.assign(reinterpret_cast<const char *>(srcptr), last_key_len);
        srcptr += last_key_len;

        meta_entries.push_back(meta);
    }

    // read hash and check
    uint32_t stored_hash;
    memcpy(&stored_hash, srcptr, sizeof(uint32_t));

    const uint8_t *data_start = metadata.data() + sizeof(uint32_t);

    const uint8_t *data_end = srcptr;
    size_t data_len = data_end - data_start;

    // 手动计算哈希
    uint32_t computed_hash = std::hash<std::string_view>{}(
        std::string_view(reinterpret_cast<const char *>(data_start), data_len)
    );

    if (stored_hash != computed_hash) 
    {
        LOG_ERROR("Invalid metadata hash\n");
        throw std::runtime_error("Invalid metadata hash");
    }

    return meta_entries;
}