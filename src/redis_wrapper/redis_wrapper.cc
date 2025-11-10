#include "redis_wrapper/redis_wrapper.h"
#include "consts.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <ctime>
#include <iomanip>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// 正常存储: key: value
// 过期时间: expire_key: expire_time
// return std::string(REDIS_EXPIRE_HEADER) + key;
inline std::string get_expire_key(const std::string &key)
{
    return std::string(REDIS_EXPIRE_HEADER) + key;
}

std::string get_expire_time(const std::string &second_counts)
{
    auto now_time = std::chrono::system_clock::now();
    auto now_time_t = std::chrono::system_clock::to_time_t(now_time);
    auto duration = std::stoll(second_counts);
    // 时间点 + duration
    auto expire_time = std::to_string(now_time_t + duration);
    return expire_time;
}
// 跳表存的key："REDIS_HASH_HEADER" + key + _  + field
// ex: REDIS_HASH_HEADER_student_name
inline std::string get_hash_field_key(const std::string &key, 
                                const std::string &field)
{
    return std::string(REDIS_HASH_HEADER) + key + "_" + field;
}

// return -> REDIS_SORTED_SET_PREFFIX_xxx_ xxx是大key
inline std::string get_zset_key_preffix(const std::string &key)
{
    return REDIS_SORTED_SET_PREFFIX + key + "_";
}

inline std::string get_zset_score_preffix(const std::string &key) 
{
    return REDIS_SORTED_SET_PREFFIX + key + "_SCORE_";
}

inline std::string get_zset_elem_preffix(const std::string &key)
{
    return REDIS_SORTED_SET_PREFFIX + key + "_ELEM_";
}

std::vector<std::string>
get_fields_from_hash_value(const std::optional<std::pair<std::string, uint64_t>> &field_list_opt)
{
    std::vector<std::string> fields;
    if(!field_list_opt.has_value())
    {
        return fields;
    }
    auto field_list = field_list_opt.value().first;
    if(!field_list.empty())
    {
        // 去除前缀
        std::string preffix = REDIS_HASH_VALUE_PREFFIX;
        field_list = field_list.substr(preffix.size(), 
                    field_list.size() - preffix.size());
    }
    
    std::istringstream iss(field_list);
    std::string token;
    while (std::getline(iss, token, REDIS_LIST_SEPARATOR))
    {
        fields.push_back(token);
    }
    // fields : f1 f2 f3 ...
    return fields;
}

std::string get_hash_value_from_fields(const std::vector<std::string> &fields)
{
    std::ostringstream oss;
    oss << REDIS_HASH_VALUE_PREFFIX;
    for (size_t i = 0; i < fields.size(); ++i)
    {
        if(i > 0)
        {
            oss << REDIS_LIST_SEPARATOR;
        }
        oss << fields[i];
    }
    return oss.str();
}

inline std::string get_set_key_preffix(const std::string& big_key)
{
    return REDIS_SET_PREFFIX + big_key + '_';
}

inline std::string get_set_elem_key(const std::string &big_key,
                                    const std::string &elem) 
{
    return REDIS_SET_PREFFIX + big_key + "_" + elem;
}

// ! 还没实现
inline bool is_value_hash(const std::string &key)
{
    return true;
}

bool is_expired(const std::optional<std::pair<std::string,
                 uint64_t>>&expire_str, std::time_t* now_time)
{
    if(!expire_str.has_value())
    {
        return false;
    }

    auto now = std::chrono::system_clock::now();
    auto now_time_t = std::chrono::system_clock::to_time_t(now);
    if(now_time != nullptr)
    {
        *now_time = now_time_t;
    }
    return std::stoll(expire_str.value().first) < now_time_t;
}

std::string get_zset_key_score(const std::string& key, 
                            const std::string& score)
{
    std::ostringstream oss;
    oss << std::setw(REDIS_SORTED_SET_SCORE_LEN) << std::setfill('0')
        << score;
    std::string formatted_score = oss.str();

    std::string res = get_zset_score_preffix(key) + formatted_score;
    return res;
}

std::string get_zset_key_elem(const std::string &key, 
                            const std::string &elem) 
{
    return get_zset_elem_preffix(key) + elem;
}

// 从带前缀的key_score中拿到score
std::string get_zset_score_item_32(const std::string& preffix_score_key)
{
    const std::string score_preffix = "_SCORE_";
    int score_pos = preffix_score_key.find(score_preffix);
    if (score_pos != std::string::npos)
    {
        return preffix_score_key.substr(score_pos + score_preffix.size());
    }
    else
    {
        return "";
    }
}

std::string get_zset_score_item(const std::string& preffix_score_key)
{
    size_t last_zero_pos = preffix_score_key.find_last_of('0');

    if (last_zero_pos != std::string::npos && 
        last_zero_pos + 1 < preffix_score_key.length())
    {
        return preffix_score_key.substr(last_zero_pos + 1);
    }
    else
    {
        return "";
    }
}


std::vector<std::string> split(const std::string& str, char delimiter)
{
    std::vector<std::string> tokens;
    std::istringstream iss(str);
    std::string token;
    while(std::getline(iss, token, delimiter))
    {
        tokens.push_back(token);
    }
    return tokens;
}

std::string join(const std::vector<std::string> &elements, char delimiter) {
    std::ostringstream oss;
    for (size_t i = 0; i < elements.size(); ++i) 
    {
        if (i > 0) 
        {
            oss << delimiter;
        }
        oss << elements[i];
    }
    return oss.str();
}


//-------------------------------------------------------------
RedisWrapper::RedisWrapper(const std::string& path)
{
    lsm_ = std::make_unique<LSMEngine>(path);
}

// ------------------------------------------------------------

// 基础操作
std::string RedisWrapper::set(std::vector<std::string> &args)
{
    std::unique_lock<std::shared_mutex> wlocker(redis_mtx_);
    // ! 这个点是在put中加了默认参数 tranc_id = 0
    lsm_->put(args[1], args[2]);
    std::string expire_key = get_expire_key(args[1]);
    if(lsm_->get(expire_key).has_value())
    {
        lsm_->remove(expire_key);
    }

    return "+OK\r\n";
}

std::string RedisWrapper::get(std::vector<std::string> &args)
{
    std::shared_lock<std::shared_mutex> rlocker(redis_mtx_);
    auto key_query = lsm_->get(args[1]);
    
    auto expire_key = get_expire_key(args[1]);
    auto expire_query = lsm_->get(expire_key);
    if(key_query.has_value())
    {
        if(expire_query.has_value())
        {
            if(is_expired(expire_query, nullptr))
            {
                rlocker.unlock();
                std::unique_lock<std::shared_mutex> wlocker(redis_mtx_);
                lsm_->remove(args[1]);
                lsm_->remove(expire_key);
                return "$-1\r\n";
            }
            else
            {
                return "$" + std::to_string(key_query.value().first.size()) 
                        + "\r\n" + key_query.value().first + "\r\n";
            }
        }
        else
        {
            return "$" + std::to_string(key_query.value().first.size()) 
                + "\r\n" + key_query.value().first + "\r\n";
        }
    }
    return "$-1\r\n";
}

// incr key
std::string RedisWrapper::incr(std::vector<std::string> &args)
{
    std::string key = args[1];
    std::unique_lock<std::shared_mutex> wlocker(redis_mtx_);
    auto original_value = lsm_->get(key);    
    if(!original_value.has_value())
    {
        lsm_->put(key, "1");
        return ":1\r\n";
    }
    auto new_value = std::to_string(std::stoll(original_value.value().first) + 1);
    lsm_->put(key, new_value);

    return ":" + new_value + "\r\n";
}

std::string RedisWrapper::decr(std::vector<std::string> &args)
{
    auto key = args[1];
    // 该操作需要原子性
    std::unique_lock<std::shared_mutex> wlocker(redis_mtx_); // 写锁
    auto original_vale = lsm_->get(key);
    if (!original_vale.has_value()) 
    {
        this->lsm_->put(key, "-1");
        return ":-1\r\n";
    }
    auto new_value = std::to_string(std::stoll(original_vale.value().first) - 1);
    this->lsm_->put(key, new_value);

    return ":" + new_value + "\r\n";
}

std::string RedisWrapper::expire(std::vector<std::string> &args)
{
    std::unique_lock<std::shared_mutex> locker(redis_mtx_);
    std::string expire_key = get_expire_key(args[1]);
    std::string expire_time = get_expire_time(args[2]);
    lsm_->put(expire_key, expire_time);
    return ":1\r\n";
}

std::string RedisWrapper::del(std::vector<std::string> &args)
{
    std::unique_lock<std::shared_mutex> locker(redis_mtx_);
    int del_count = 0;
    for (int idx = 1; idx < args.size(); ++idx)
    {
        std::string cur_key = args[idx];
        auto cur_value = lsm_->get(cur_key);

        if(cur_value.has_value())
        {
            // 需要判断这个key的value是不是哈希类型
            // if (is_value_hash(cur_value.value())) {
            // 如果是哈希等类型, 需要删除所有字段
            // TODO
            // }
            lsm_->remove(cur_key);
            del_count++;
        }
        auto cur_expire_key = get_expire_key(cur_key);
        auto cur_expire_value = lsm_->get(cur_expire_key);
        if(cur_expire_value.has_value())
        {
            lsm_->remove(cur_expire_key);
        }
    }
    return ":" + std::to_string(del_count) + "\r\n";
}

std::string RedisWrapper::ttl(std::vector<std::string> &args)
{
    std::shared_lock<std::shared_mutex> rlocker(redis_mtx_);
    std::string expire_key = get_expire_key(args[1]);

    auto key_query = lsm_->get(args[1]);
    auto expire_query = lsm_->get(expire_key);
    if (key_query.has_value())
    {
        if(expire_query.has_value())
        {
            std::time_t now_time;
            if (is_expired(expire_query, &now_time))
            {
                // 过期了, key不存在
                // 过期了也不在这里删除, 因为ttl设置为只读,
                // 删除在之后的查询key的时候惰性执行
                return ":-2\r\n"; // key过期了
            }
            else
            {
                // 没有过期
                auto now = std::chrono::system_clock::now();
                return ":" +
                    std::to_string(std::stoll(expire_query.value().first) - now_time) +
                    "\r\n";

            }
        }
        else
        {
            // 没有设置过期时间
            return ":-1\r\n";
        }
    }

    // key 不存在
    return ":-1\r\n";
}

// 每个field单独存一份
// 整个大key存一些元信息
// 大key: s1
// field:
//       name: zhangsan
//       age: 18
//       sex: male
//
// s1,
// REDIS_HASH_VALUE_PREFFIX_$REDIS_HASH_HEADER_s1_name$REDIS_HASH_HEADER_s1_age$
// REDIS_HASH_HEADER_s1_name, zhangsan
// REDIS_HASH_HEADER_s1_age, 18
// REDIS_HASH_HEADER_s1_sex, male
//
// hset s1 name zhangsan
//

// 哈希操作
std::string RedisWrapper::hset(std::vector<std::string> &args)
{
    std::shared_lock<std::shared_mutex> rlocker(redis_mtx_);
    std::string key = args[1];
    std::string field = args[2];
    bool is_expired = expire_hash_clean(key, rlocker);

    if(!is_expired)
    {
        rlocker.unlock();
    }
    std::unique_lock<std::shared_mutex> wlocker(redis_mtx_);

    std::string field_key = get_hash_field_key(key, field);
    lsm_->put(field_key, args[3]); // 添加小key

    // 更新字段列表 例如：大key是s1 s1$field1$field2$field3
    auto field_list_opt = lsm_->get(args[1]);
    auto field_list = get_fields_from_hash_value(field_list_opt);
    
    if(std::find(field_list.begin(), field_list.end(), args[2]) == field_list.end())
    {
        field_list.push_back(args[2]);
        auto new_value = get_hash_value_from_fields(field_list);
        lsm_->put(args[1], new_value);
    }
    return "+OK\r\n";
}
// hget key field1
std::string RedisWrapper::hget(std::vector<std::string> &args)
{
    std::shared_lock<std::shared_mutex> rlocker(redis_mtx_);
    std::string key = args[1];
    std::string field = args[2];
    bool is_expired = expire_hash_clean(key, rlocker);
    if(is_expired)
    {
        return "$-1\r\n";
    }

    std::string field_key = get_hash_field_key(key, field);
    auto value_opt = lsm_->get(field_key);
    if(value_opt.has_value())
    {
        return "$" + std::to_string(value_opt.value().first.size()) 
                + "\r\n" + value_opt.value().first + "\r\n";
    }
    else
    {
        return "$-1\r\n";
    }
}
std::string RedisWrapper::hdel(std::vector<std::string> &args)
{
    auto key = args[1];
    auto field = args[2];
    std::shared_lock<std::shared_mutex> rlock(redis_mtx_); // 读锁线判断是否过期
    bool is_expired = expire_hash_clean(key, rlock);
    if (is_expired) 
    {
        return ":0\r\n";
    }

    // 没有过期的话, expire_hash_clean 不会升级读锁, 这里需要手动解锁
    rlock.unlock();
    std::unique_lock<std::shared_mutex> lock(redis_mtx_); 

    int del_count = 0;
    // 删除字段值
    std::string field_key = get_hash_field_key(key, field);
    if (lsm_->get(field_key).has_value()) 
    {
        del_count++;
        lsm_->remove(field_key);
    }

    // 更新字段列表
    auto field_list_opt = lsm_->get(key);
    std::vector<std::string> field_list = 
            get_fields_from_hash_value(field_list_opt);

    auto find_res = std::find(field_list.begin(), field_list.end(), field);
    if (find_res != field_list.end()) 
    {
        // 存在则删除
        field_list.erase(find_res);
        if (field_list.empty()) 
        {
            // 如果字段列表为空, 则删除 key
            lsm_->remove(key);
        } 
        else 
        {
            // 否则更新字段列表
            auto new_value = get_hash_value_from_fields(field_list);
            lsm_->put(key, new_value);
        }
    }
    return ":" + std::to_string(del_count) + "\r\n";
}

std::string RedisWrapper::hkeys(std::vector<std::string> &args)
{
    auto key = args[1];
    std::shared_lock<std::shared_mutex> rlock(redis_mtx_); // 读锁
    bool is_expired = expire_hash_clean(key, rlock);
    if (is_expired) 
    {
        return "*0\r\n";
    }

    auto field_list_opt = lsm_->get(key);
    std::vector<std::string> fields;
    auto res_vec = get_fields_from_hash_value(field_list_opt);

    std::string res_str = "*";
    res_str += std::to_string(res_vec.size()) + "\r\n";
    for (const auto &field : res_vec) 
    {
        res_str += "$" + std::to_string(field.size()) + "\r\n" + field + "\r\n";
    }
    return res_str;
}

// 链表
std::string RedisWrapper::lpush(std::vector<std::string> &args)
{
    auto key = args[1];
    auto value = args[2];
    std::shared_lock<std::shared_mutex> rlock(redis_mtx_); // 读锁​
    bool is_expire = expire_list_clean(key, rlock);
    if (!is_expire)
    {
        // 如果过期了, 会执行清理操作, expire_list_clean 会升级读锁​
        // 没有过期的话, 读锁仍然存在, 需要手动释放​
        rlock.unlock();
    }
    std::unique_lock<std::shared_mutex> lock(redis_mtx_); // 写锁​
    auto list_opt = lsm_->get(key);
    std::string list_value;
    if(!list_opt.has_value())
    {
        list_value = value;
    }
    else
    {
        list_value = list_opt.value().first;
        if (!list_value.empty()) 
        {
            list_value = value + REDIS_LIST_SEPARATOR + list_value;
        } 
        else 
        {
            list_value = value;
        }
    }
    lsm_->put(key, list_value);  
    return ":" + std::to_string(split(list_value, REDIS_LIST_SEPARATOR).size()) +         
        "\r\n";
}
std::string RedisWrapper::rpush(std::vector<std::string> &args)
{
    auto key = args[1];
    auto value = args[2];
    std::shared_lock<std::shared_mutex> rlock(redis_mtx_); // 读锁​
    bool is_expire = expire_list_clean(key, rlock);
    if (!is_expire)
    {
        // 如果过期了, 会执行清理操作, expire_list_clean 会升级读锁​
        // 没有过期的话, 读锁仍然存在, 需要手动释放​
        rlock.unlock();
    }

    std::unique_lock<std::shared_mutex> lock(redis_mtx_); // 写锁​
    auto list_opt = lsm_->get(key);
    std::string list_value;
    
    if (!list_opt.has_value())
    {
        list_value = value;
    }
    else
    {
        list_value = list_opt.value().first;
        if (!list_value.empty()) 
        {
            list_value = list_value + REDIS_LIST_SEPARATOR + value;
        } 
        else 
        {
            list_value = value;
        }
    }
    lsm_->put(key, list_value);  
    return ":" + std::to_string(split(list_value, REDIS_LIST_SEPARATOR).size()) +         
        "\r\n";
}
std::string RedisWrapper::lpop(std::vector<std::string> &args)
{
    auto key = args[1];
    std::shared_lock<std::shared_mutex> rlock(redis_mtx_); // 读锁
    bool is_expire = expire_list_clean(key, rlock);

    if (is_expire) 
    {
        return "$-1\r\n";
    }

    // 没过期的情况, 需要手动释放读锁
    rlock.unlock();                                      // 升级锁
    std::unique_lock<std::shared_mutex> lock(redis_mtx_); // 写锁

    auto list_opt = lsm_->get(key);
    if (!list_opt.has_value()) 
    {
        return "$-1\r\n"; // 表示链表不存在
    }

    std::vector<std::string> elements =
            split(list_opt.value().first, REDIS_LIST_SEPARATOR);
    if (elements.empty())
    {
        return "$-1\r\n"; // 表示链表为空
    }

    std::string value = elements.front();
    elements.erase(elements.begin());

    if (elements.empty()) 
    {
        lsm_->remove(key);
    } 
    else 
    {
        lsm_->put(key, join(elements, REDIS_LIST_SEPARATOR));
    }
    return "$" + std::to_string(value.size()) + "\r\n" + value + "\r\n";
}
std::string RedisWrapper::rpop(std::vector<std::string> &args)
{
    auto key = args[1];
    std::shared_lock<std::shared_mutex> rlock(redis_mtx_); // 读锁
    bool is_expire = expire_list_clean(key, rlock);

    if (is_expire) 
    {
        return "$-1\r\n";
    }

    // 没过期的情况, 需要手动释放读锁
    rlock.unlock();                                      // 升级锁
    std::unique_lock<std::shared_mutex> lock(redis_mtx_); // 写锁

    auto list_opt = lsm_->get(key);
    if (!list_opt.has_value()) 
    {
        return "$-1\r\n"; // 表示链表不存在
    }

    std::vector<std::string> elements =
                split(list_opt.value().first, REDIS_LIST_SEPARATOR);
    if (elements.empty()) 
    {
        return "$-1\r\n"; // 表示链表为空
    }

    std::string value = elements.back();
    elements.pop_back();

    if (elements.empty()) 
    {
        lsm_->remove(key);
    } 
    else 
    {
        lsm_->put(key, join(elements, REDIS_LIST_SEPARATOR));
    }
    return "$" + std::to_string(value.size()) + "\r\n" 
            + value + "\r\n";
}
std::string RedisWrapper::llen(std::vector<std::string> &args)
{
    std::string key = args[1];
    std::shared_lock<std::shared_mutex> rlocker(redis_mtx_);
    bool is_expired = expire_list_clean(key, rlocker);
    if(is_expired)
    {
        return ":0\r\n";
    }
    auto list_opt = lsm_->get(key);
    if(!list_opt.has_value())
    {
        return ":0\r\n"; // 表示链表不存在
    }
    std::vector<std::string> elements =
        split(list_opt.value().first, REDIS_LIST_SEPARATOR);
    return ":" + std::to_string(elements.size()) + "\r\n";
}
std::string RedisWrapper::lrange(std::vector<std::string> &args)
{
    auto key = args[1];
    int start = std::stoi(args[2]);
    int stop = std::stoi(args[3]);
    std::shared_lock<std::shared_mutex> rlock(redis_mtx_); // 读锁
    bool is_expire = expire_list_clean(key, rlock);

    if (is_expire) 
    {
        return "*0\r\n";
    }

    auto list_opt = lsm_->get(key);
    if (!list_opt.has_value()) 
    {
        return "*0\r\n"; // 表示链表不存在
    }

    std::vector<std::string> elements =
        split(list_opt.value().first, REDIS_LIST_SEPARATOR);
    if (elements.empty()) 
    {
        return "*0\r\n"; // 表示链表为空
    }

    if (start < 0)
    {
        start += elements.size();
    }
    if (stop < 0)
    {
        stop += elements.size();
    }
    if (start < 0)
    {
        start = 0;
    }
    if (stop >= elements.size())
    {
        stop = elements.size() - 1;
    }   
    if (start > stop)
    {
        return "*0\r\n";
    }
        

    std::ostringstream oss;
    oss << "*" << (stop - start + 1) << "\r\n";
    for (int i = start; i <= stop; ++i) 
    {
        oss << "$" << elements[i].size() << "\r\n" << elements[i] << "\r\n";
    }
    return oss.str();
}


// 127.0.0.1:6379> ZADD z1 95 math
// (integer) 1
// 127.0.0.1:6379> ZADD z1 100 english

// 大key: (z1, xxx)
// 成员的存储: 每一个成员存储2次
// 前缀标记了这个键值对是 有序集合 的成员
// 1次存储的是 (preffix_z1_ELEM_xxxx, score)
// 2次存储的是 (preffix_z1_SCORE_yyyy, member)


// 有序集合
std::string RedisWrapper::zadd(std::vector<std::string> &args)
{
    std::shared_lock<std::shared_mutex> rlocker(redis_mtx_);
    // 无前缀原生key
    auto key = args[1];
    bool is_expired = expire_zset_clean(key, rlocker);
    if(!is_expired)
    {
        rlocker.unlock();
    }
    std::unique_lock<std::shared_mutex> wlocker(redis_mtx_);
    std::vector<std::pair<std::string, std::string>> put_kvs;
    auto value = get_zset_key_preffix(key); // 直接将前缀作为value
    if(!lsm_->get(value).has_value())
    {
        // 大 key 不存在
        put_kvs.emplace_back(key, value);
    }

    std::vector<std::string> remove_keys;
    int added_count = 0;
    for (int i = 2; i < args.size(); i += 2)
    {
        std::string score = args[i];
        std::string elem = args[i + 1];
        std::string key_score = get_zset_key_score(key, score);
        std::string key_elem = get_zset_key_elem(key, elem);

        auto query_elem = lsm_->get(key_elem);
        if(query_elem.has_value())
        {
            // 将以前的旧记录删除
            std::string origin_score = query_elem.value().first;
            if(origin_score == score)
            {
                // 不需要更新
                continue;
            }
            // 需要移除原来的key_score
            std::string original_key_score = get_zset_key_score(key, score);
            remove_keys.push_back(original_key_score);
        }

        put_kvs.emplace_back(key_score, elem);
        put_kvs.emplace_back(key_elem, score);
        added_count++;
    }
    lsm_->remove_batch(remove_keys, 0);
    lsm_->put_batch(put_kvs, 0);

    return ":" + std::to_string(added_count) + "\r\n";
}
std::string RedisWrapper::zrem(std::vector<std::string> &args)
{
    // zrem key "lisi"
    if(args.size() < 3)
    {
        return "-ERR wrong number of arguments for 'zrem' command\r\n";
    }
    std::string key = args[1];
    std::shared_lock<std::shared_mutex> rlocker(redis_mtx_);
    bool is_expired = expire_zset_clean(key, rlocker);
    if(is_expired)
    {
        return ":0\r\n";
    }

    rlocker.unlock();
    std::unique_lock<std::shared_mutex> wlocker(redis_mtx_);
    int remove_count = 0;
    for (size_t i = 2; i < args.size(); ++i)
    {
        std::string elem = args[i];
        std::string key_elem = get_zset_key_elem(key, elem);
        auto query_elem = lsm_->get(key_elem);
        if(query_elem.has_value())
        {
            std::string score = query_elem.value().first;
            std::string key_score = get_zset_key_score(key, score);
            lsm_->remove(key_elem);
            lsm_->remove(key_score);
            remove_count++;
        }
    }
    return ":" + std::to_string(remove_count) + "\r\n";
}

std::string RedisWrapper::zrange(std::vector<std::string> &args)
{
    std::string key = args[1];
    int start = std::stoi(args[2]);
    int end = std::stoi(args[3]);

    std::shared_lock<std::shared_mutex> rlocker(redis_mtx_);
    bool is_expired = expire_zset_clean(key, rlocker);
    if(is_expired)
    {
        return "*0\r\n";
    }

    // 谓词查询
    std::string preffix_score = get_zset_score_preffix(key);
    auto result = lsm_->lsm_iters_monotony_predicate(0, 
        [&preffix_score](const std::string& elem){
        return -elem.compare(0, preffix_score.size(), preffix_score);
    });

    if(!result.has_value())
    {
        return "*0\r\n";
    }
    std::vector<std::pair<std::string, std::string>> elements;
    auto [elem_begin, elem_end] = result.value();
    for (; elem_begin != elem_end; ++elem_begin)
    {
        std::string key_score = elem_begin->first;
        std::string elem = elem_begin->second;
        std::string score = get_zset_score_item_32(key_score);
        elements.emplace_back(score, elem);
    }

    if(start < 0)
    {
        start += elements.size();
    }
    if(end < 0)
    {
        end += elements.size();
    }
    if (end >= elements.size()) 
    {
        end = elements.size() - 1;
    }
    if (start > end) 
    {
        return "*0\r\n";
    }

    std::ostringstream oss;
    oss << "*" << end - start + 1 << "\r\n";
    for (int i = start; i <= end; i++) 
    {
        oss << "$" << elements[i].second.size() << "\r\n"
            << elements[i].second << "\r\n";
    }
    return oss.str();
}

std::string RedisWrapper::zrange_withscores(std::vector<std::string> &args)
{
    std::string key = args[1];
    int start = std::stoi(args[2]);
    int end = std::stoi(args[3]);
    std::shared_lock<std::shared_mutex> rlocker(redis_mtx_);

    bool is_expired = expire_zset_clean(key, rlocker);
    if(is_expired)
    {
        return "*0\r\n";
    }

    std::string preffix_score = get_zset_score_preffix(key);
    auto result = lsm_->lsm_iters_monotony_predicate(0, 
        [&preffix_score](const std::string& elem)
        {
            return -elem.compare(0, preffix_score.size(), preffix_score);
        }
    );
    if(!result.has_value())
    {
        return "*0\r\n";
    }

    std::vector<std::pair<std::string, std::string>> elements;
    auto [elem_begin, elem_end] = result.value();
    for (; elem_begin != elem_end; ++elem_begin)
    {
        std::string key_score = elem_begin->first;
        std::string elem = elem_begin->second;
        std::string score = get_zset_score_item(key_score);
        elements.emplace_back(elem, score);
    }

    if(start < 0)
    {
        start += elements.size();
    }
    if(end < 0)
    {
        end += elements.size();
    }
    if(end >= elements.size())
    {
        end = elements.size() - 1;
    }
    if(start > end)
    {
        return "*0\r\n";
    }

    std::stringstream oss;
    oss << "*" << elements.size() * 2 << "\r\n";
    for (int i = start; i <= end; ++i)
    {
        oss << "$" << elements[i].first.size() << "\r\n"
            << elements[i].first << "\r\n"
            << "$" << elements[i].second.size() << "\r\n"
            << elements[i].second << "\r\n";
    }
    return oss.str();
}

std::string RedisWrapper::zcard(std::vector<std::string> &args)
{
    std::string key = args[1];
    std::shared_lock<std::shared_mutex> rlocker(redis_mtx_);
    bool is_expired = expire_zset_clean(key, rlocker);
    if(is_expired)
    {
        return ":0\r\n";
    }

    std::string preffix = get_zset_score_preffix(key);
    auto result_elem = lsm_->lsm_iters_monotony_predicate(0, [&preffix]
        (const std::string& elem) {
            return -elem.compare(0, preffix.size(), preffix);       
    });
    if(!result_elem.has_value())
    {
        return ":0\r\n";
    }
    auto [elem_begin, elem_end] = result_elem.value();
    int count = 0;
    while(elem_begin != elem_end)
    {
        ++count;
        ++elem_begin;
    }
    return ":" + std::to_string(count) + "\r\n";
}
std::string RedisWrapper::zscore(std::vector<std::string> &args)
{
    std::string key = args[1];
    std::string field = args[2];
    std::shared_lock<std::shared_mutex> rlocker(redis_mtx_);
    bool is_expired = expire_zset_clean(key, rlocker);
    if(is_expired)
    {
        return "$-1\r\n";
    }

    std::string key_elem = get_zset_key_elem(key, field);
    auto query_elem = lsm_->get(key_elem);
    if(query_elem.has_value())
    {
        return "$" + std::to_string(query_elem.value().first.size())
                + "\r\n" + query_elem.value().first + "\r\n";
    }
    else
    {
        return "$-1\r\n"; // 表示成员不存在
    }
}
std::string RedisWrapper::zincrby(std::vector<std::string> &args)
{
    auto key = args[1];
    auto increment = args[2];
    auto elem = args[3];
    std::shared_lock<std::shared_mutex> rlock(redis_mtx_); // 读锁
    bool is_expired = expire_zset_clean(key, rlock);

    if (!is_expired) 
    {
        rlock.unlock();
    }
    std::unique_lock<std::shared_mutex> lock(redis_mtx_); // 写锁

    std::string key_elem = get_zset_key_elem(key, elem);
    auto query_elem = lsm_->get(key_elem);

    uint64_t new_score;
    if (query_elem.has_value()) 
    {
        std::string original_score = query_elem.value().first;
        new_score = std::stol(original_score) + std::stod(increment);
        std::string original_key_score = get_zset_key_score(key, original_score);
        lsm_->remove(original_key_score);
    } 
    else 
    {
        // 如果查询不到, 则相当于新建
        new_score = std::stod(increment);
    }

    std::string new_score_str = std::to_string(new_score);
    std::string key_score = get_zset_key_score(key, new_score_str);

    lsm_->put(key_elem, new_score_str);
    lsm_->put(key_score, elem);
    return ":" + new_score_str + "\r\n";
}
std::string RedisWrapper::zrank(std::vector<std::string> &args)
{
    // zrank key zhangsan
    std::string key = args[1];
    std::string elem = args[2];
    std::shared_lock<std::shared_mutex> rlocker(redis_mtx_);
    bool is_expired = expire_set_clean(key, rlocker);
    if(is_expired)
    {
        return "$-1\r\n";
    }

    std::string key_elem = get_zset_key_elem(key, elem);
    auto query_elem = lsm_->get(key_elem);
    if(!query_elem.has_value())
    {
        return "$-1\r\n";
    }
    std::string score = query_elem.value().first;
    std::string key_score = get_zset_key_score(key, score);
    // 获取有序集合的前缀
    std::string preffix_score = get_zset_score_preffix(key);
    auto result_elem = lsm_->lsm_iters_monotony_predicate(0, [&preffix_score]
        (const std::string& elem) 
        {
            return -elem.compare(0, preffix_score.size(), preffix_score);
        }
    );

    if(!result_elem.has_value())
    {
        return "$-1\r\n";
    }

    auto [elem_begin, elem_end] = result_elem.value();
    int rank = 0;
    for (; elem_begin != elem_end; ++elem_begin)
    {
        if(elem_begin->first == key_score)
        {
            return ":" + std::to_string(rank) + "\r\n";
        }
        ++rank;
    }
    return "$-1\r\n"; // 成员不存在
}

// 无序集合
// sadd key a b c
std::string RedisWrapper::sadd(std::vector<std::string> &args)
{
    std::string key = args[1];
    std::shared_lock<std::shared_mutex> rlocker(redis_mtx_);
    bool is_expired = expire_set_clean(key, rlocker);
    if(!is_expired)
    {
        rlocker.unlock();
    }

    std::vector<std::pair<std::string, std::string>> put_kvs;
    std::unique_lock<std::shared_mutex> wlocker(redis_mtx_);
    for (size_t i = 2; i < args.size(); ++i)
    {
        std::string elem = args[i];
        std::string elem_key = get_set_elem_key(key, elem);
        if(!lsm_->get(elem_key).has_value())
        {
            put_kvs.emplace_back(elem_key, "1");
        }
    }
    // 更新集合大小
    // 查原生大key
    auto key_query = lsm_->get(key);
    int set_size = put_kvs.size();
    if(key_query.has_value())
    {
        auto prev_size = std::stoi(key_query.value().first);
        set_size += prev_size;
    }
    put_kvs.emplace_back(key, std::to_string(set_size));
    lsm_->put_batch(put_kvs, 0);
    return ":" + std::to_string(put_kvs.size() - 1) + "\r\n";
}
std::string RedisWrapper::srem(std::vector<std::string> &args)
{
    std::string big_key = args[1];
    std::shared_lock<std::shared_mutex> rlock(redis_mtx_);

    bool is_expired = expire_set_clean(big_key, rlock);

    if (is_expired) 
    {
        return ":0\r\n";
    }

    rlock.unlock();

    std::vector<std::string> del_kvs;

    // 获取写锁
    std::unique_lock<std::shared_mutex> wlock(redis_mtx_);

    for (size_t i = 2; i < args.size(); i++) 
    {
        std::string elem = args[i];
        std::string elem_key = get_set_elem_key(big_key, elem);

        if (lsm_->get(elem_key).has_value()) 
        {
            del_kvs.emplace_back(elem_key);
        }
    }

    // 更新集合大小
    auto key_query = lsm_->get(big_key);
    int set_size = -del_kvs.size();
    if (key_query.has_value()) 
    {
        auto prev_size = std::stoi(key_query.value().first);
        set_size += prev_size;
    }

    lsm_->put(big_key, std::to_string(set_size));
    lsm_->remove_batch(del_kvs, 0);

    return ":" + std::to_string(del_kvs.size()) + "\r\n";
}
std::string RedisWrapper::sismember(std::vector<std::string> &args)
{
    std::string big_key = args[1];
    std::shared_lock<std::shared_mutex> rlocker(redis_mtx_);
    bool is_expired = expire_set_clean(big_key, rlocker);
    if(is_expired)
    {
        return ":0\r\n";
    }

    std::string elem_key = get_set_elem_key(big_key, args[2]);
    if(lsm_->get(elem_key).has_value())
    {
        return ":1\r\n";
    }
    else
    {
        return ":0\r\n";
    }
}
std::string RedisWrapper::scard(std::vector<std::string> &args)
{
    auto key = args[1];
    std::shared_lock<std::shared_mutex> rlock(redis_mtx_); // 读锁
    bool is_expired = expire_set_clean(key, rlock);

    if (is_expired) 
    {
        return ":0\r\n";
    }

    auto key_query = lsm_->get(key);
    if (key_query.has_value()) 
    {
        return ":" + key_query.value().first + "\r\n";

    } 
    else 
    {
        return ":0\r\n";
    }
}
std::string RedisWrapper::smembers(std::vector<std::string> &args)
{
    std::string key = args[1];
    std::shared_lock<std::shared_mutex> rlock(redis_mtx_); // 读锁
    bool is_expired = expire_set_clean(key, rlock);
    if (is_expired) 
    {
        return "*0\r\n"; //空数组
    }

    std::string preffix = get_set_key_preffix(key);
    auto result = lsm_->lsm_iters_monotony_predicate(0, [&preffix]
        (const std::string& elem)
        {
            return -elem.compare(0, preffix.size(), preffix);
        }
    );

    if(!result.has_value())
    {
        return "*0\r\n"; 
    }

    auto [elem_begin, elem_end] = result.value();
    std::vector<std::string> members;
    for (;  elem_begin != elem_end; ++elem_begin)
    {
        auto elem_key = elem_begin->first;
        auto elem = elem_key.substr(preffix.size());
        members.emplace_back(elem);
    }

    std::ostringstream oss;
    oss << "*" << members.size() << "\r\n";
    for(const auto& mem : members)
    {
        oss << "$" << mem.size() << "\r\n"
            << mem << "\r\n";
    }
    return oss.str();
}


// 检查 hash 的 key 是否过期并清理, 过期返回 true 这里的key是hash的大key
bool RedisWrapper::expire_hash_clean(const std::string &big_key, 
                        std::shared_lock<std::shared_mutex>& rlock)
{
    std::string expire_key = get_expire_key(big_key);
    auto expire_query = lsm_->get(expire_key);
    if(is_expired(expire_query, nullptr))
    {
        rlock.unlock();
        std::unique_lock<std::shared_mutex> wlocker(redis_mtx_);
        auto fields = get_fields_from_hash_value(lsm_->get(big_key));
        for(const auto &field_key : fields)
        {
            lsm_->remove(field_key);
        }
        lsm_->remove(big_key);
        lsm_->remove(expire_key);
        return true;
    }
    return false;
}
bool RedisWrapper::expire_list_clean(const std::string &key, 
                        std::shared_lock<std::shared_mutex>& rlock)
{
    std::string expire_key = get_expire_key(key);
    auto expire_query = lsm_->get(expire_key);
    if(is_expired(expire_query, nullptr))
    {
        // 链表都过期了, 需要删除链表
        // 先升级锁
        rlock.unlock();
        lsm_->remove(key);
        lsm_->remove(expire_key);

        return true;
    }
    return false;
}

bool RedisWrapper::expire_zset_clean(const std::string &key, 
                        std::shared_lock<std::shared_mutex>& rlock)
{
    std::string expire_key = get_expire_key(key);
    auto expire_query = lsm_->get(expire_key);
    
    if(is_expired(expire_query, nullptr))
    {
        rlock.unlock();
        std::unique_lock<std::shared_mutex> wlocker(redis_mtx_);
        lsm_->remove(key); // 大key
        lsm_->remove(expire_key); // 删除带有过期时间的大key
        
        // 删除小key
        auto preffix = get_zset_key_preffix(key);
        auto result_elem =                    // todo 点直接tid = 0
            lsm_->lsm_iters_monotony_predicate(0, [&preffix](const std::string &elem) {
            return -elem.compare(0, preffix.size(), preffix);
        });
        
        if(result_elem.has_value())
        {
            auto [elem_begin, elem_end] = result_elem.value();
            std::vector<std::string> remove_vec;
            for (; elem_begin != elem_end; ++elem_begin)
            {
                remove_vec.push_back(elem_begin->first);
            }
            lsm_->remove_batch(remove_vec, 0);
        }
        return true;
    }
    return false;
}

bool RedisWrapper::expire_set_clean(const std::string &key, 
                        std::shared_lock<std::shared_mutex>& rlock)
{
    std::string expire_key = get_expire_key(key);
    auto expire_query = lsm_->get(expire_key);
    if(is_expired(expire_query, nullptr))
    {
        rlock.unlock();
        std::unique_lock<std::shared_mutex> wlock(redis_mtx_);

        lsm_->remove(key);
        lsm_->remove(expire_key);

        auto preffix = get_set_key_preffix(key);
        auto result_elem = lsm_->lsm_iters_monotony_predicate(0, [&preffix]
            (const std::string elem) 
            {
                return -elem.compare(0, preffix.size(), preffix);
            }
        );
        if(result_elem.has_value())
        {
            auto [elem_begin, elem_end] = result_elem.value();
            std::vector<std::string> remove_vec;
            for (; elem_begin != elem_end; ++elem_begin) 
            {
                remove_vec.push_back(elem_begin->first);
            }
            lsm_->remove_batch(remove_vec, 0);
        }
        return true;
    }
    return false;
}

void RedisWrapper::clear()
{
    lsm_->clear();
}
void RedisWrapper::flushall()
{
    
}