#include "handler.h"
#include <muduo/base/Logging.h>

std::string ToLower(const std::string& str)
{
    std::string lower_str = str;
    std::transform(lower_str.begin(), lower_str.end(), lower_str.begin(),
                   [](unsigned char c)
                   { return std::tolower(c); });
    return lower_str;
}

OPS string2Ops(const std::string &opStr)
{
    std::string lower_str = ToLower(opStr);
    if (lower_str == "ping") {
      return OPS::PING;
    } else if (lower_str == "flushall") {
      return OPS::FLUSHALL;
    } else if (lower_str == "save") {
      return OPS::SAVE;
    } else if (lower_str == "get") {
      return OPS::GET;
    } else if (lower_str == "set") {
      return OPS::SET;
    } else if (lower_str == "del") {
      return OPS::DEL;
    } else if (lower_str == "incr") {
      return OPS::INCR;
    } else if (lower_str == "decr") {
      return OPS::DECR;
    } else if (lower_str == "expire") {
      return OPS::EXPIRE;
    } else if (lower_str == "ttl") {
      return OPS::TTL;
    } else if (lower_str == "hset") {
      return OPS::HSET;
    } else if (lower_str == "hget") {
      return OPS::HGET;
    } else if (lower_str == "hdel") {
      return OPS::HDEL;
    } else if (lower_str == "hkeys") {
      return OPS::HKEYS;
    } else if (lower_str == "rpush") {
      return OPS::RPUSH;
    } else if (lower_str == "lpush") {
      return OPS::LPUSH;
    } else if (lower_str == "rpop") {
      return OPS::RPOP;
    } else if (lower_str == "lpop") {
      return OPS::LPOP;
    } else if (lower_str == "llen") {
      return OPS::LLEN;
    } else if (lower_str == "lrange") {
      return OPS::LRANGE;
    } else if (lower_str == "zadd") {
      return OPS::ZADD;
    } else if (lower_str == "zcard") {
      return OPS::ZCARD;
    } else if (lower_str == "zincrby") {
      return OPS::ZINCRBY;
    } else if (lower_str == "zrange") {
      return OPS::ZRANGE;
    } else if (lower_str == "zrank") {
      return OPS::ZRANK;
    } else if (lower_str == "zrem") {
      return OPS::ZREM;
    } else if (lower_str == "zscore") {
      return OPS::ZSCORE;
    } else if (lower_str == "sadd") {
      return OPS::SADD;
    } else if (lower_str == "scard") {
      return OPS::SCARD;
    } else if (lower_str == "smembers") {
      return OPS::SMEMBERS;
    } else if (lower_str == "srem") {
      return OPS::SREM;
    } else if (lower_str == "sismember") {
      return OPS::SISMEMBER;
    } else {
      return OPS::UNKNOWN;
    }
    return OPS::UNKNOWN;
}

std::string flushall_handler(RedisWrapper &engine)
{
    engine.clear();
    return "+OK\r\n";
}
std::string save_handler(RedisWrapper &engine)
{
    engine.flushall();
    return "+OK\r\n";
}

// 基础操作
std::string set_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() != 3)
    {
        return "-ERR wrong number of arguments for 'SET' command\r\n";
    }
#ifdef LSM_DEBUG
    LOG_INFO << "command is: " << args[0] << " " << args[1] << " " << args[2] << "\n";
#endif
    return engine.set(args);
}
std::string get_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() != 2)
    {
        return "-ERR wrong number of arguments for 'GET' command\r\n";
    }
#ifdef LSM_DEBUG
    LOG_INFO << "command is: " << args[0] << " " << args[1] << "\n";
#endif
    return engine.get(args);
}
std::string del_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() < 2)
    {
        return "-ERR wrong number of arguments for 'DEL' command\r\n";
    }
#ifdef LSM_DEBUG
    LOG_INFO << "command is: " << args[0] << " " << args[1] << "\n";
#endif
    return engine.del(args);
}
std::string incr_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() < 2)
    {
        return "-ERR wrong number of arguments for 'INCR' command\r\n";
    }
#ifdef LSM_DEBUG
    LOG_INFO << "command is: " << args[0] << " " << args[1] << "\n";
#endif
    return engine.incr(args);
}
std::string decr_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() < 2)
    {
        return "-ERR wrong number of arguments for 'DECR' command\r\n";
    }
#ifdef LSM_DEBUG
    LOG_INFO << "command is: " << args[0] << " " << args[1] << "\n";
#endif
    return engine.decr(args);
}
std::string expire_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() != 3)
    {
        return "-ERR wrong number of arguments for 'EXPIRE' command\r\n";
    }
#ifdef LSM_DEBUG
    LOG_INFO << "command is: " << args[0] << " " << args[1] << " " << args[2] << "\n";
#endif
    return engine.expire(args);
}

std::string ttl_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if (args.size() != 2)
    {
      LOG_ERROR << "-ERR wrong number of arguments for 'TTL' command";
      return "-ERR wrong number of arguments for 'TTL' command\r\n";
    }
#ifdef LSM_DEBUG
  LOG_INFO << "command is: " << args[0] << " " << args[1] << '\n';
#endif

  return engine.ttl(args);

}

// 哈希操作
std::string hset_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() < 4)
    {
        return "-ERR wrong number of arguments for 'HSET' command\r\n";
    }
#ifdef LSM_DEBUG
  LOG_INFO << "command is: " << args[0] << " " << args[1] << " " << args[2]
           << " " << args[3] << '\n';
#endif

  return engine.hset(args);
  
}
std::string hget_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() != 3)
    {
        return "-ERR wrong number of arguments for 'HGET' command\r\n";
    }   
#ifdef LSM_DEBUG
  LOG_INFO << "command is: " << args[0] << " " << args[1] << " " << args[2]
           << '\n';
#endif

  return engine.hget(args);


}
std::string hdel_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() != 3)
    {
        return "-ERR wrong number of arguments for 'HDEL' command\r\n";
    }
#ifdef LSM_DEBUG
    LOG_INFO << "command is: " << args[0] << " " << args[1] << " " << args[2]
           << '\n';
#endif
    return engine.hdel(args);
}
std::string hkeys_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if (args.size() != 2)
    {
        return "-ERR wrong number of arguments for 'HKEYS' command\r\n";
    }
#ifdef LSM_DEBUG
  LOG_INFO << "command is: " << args[0] << " " << args[1] << '\n';
#endif
  return engine.hkeys(args);
}

// 链表操作
std::string lpush_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if (args.size() != 3)
    {
        return "-ERR wrong number of arguments for 'LPUSH' command\r\n";
    }
#ifdef LSM_DEBUG
    LOG_INFO << "command is: " << args[0] << " " << args[1] << " " << args[2]
           << '\n';
#endif
    return engine.lpush(args);
}
std::string rpush_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if (args.size() != 3)
    {
        return "-ERR wrong number of arguments for 'LPUSH' command\r\n";
    }
#ifdef LSM_DEBUG
    LOG_INFO << "command is: " << args[0] << " " << args[1] << " " << args[2]
           << '\n';
#endif
    return engine.rpush(args);
}
std::string lpop_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() != 2)
    {
        return "-ERR wrong number of arguments for 'LPOP' command\r\n";
    }
#ifdef LSM_DEBUG
    LOG_INFO << "command is: " << args[0] << " " << args[1] << '\n';
#endif
    return engine.lpop(args);
}
std::string rpop_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() != 2)
    {
        return "-ERR wrong number of arguments for 'RPOP' command\r\n";
    }
#ifdef LSM_DEBUG
    LOG_INFO << "command is: " << args[0] << " " << args[1] << '\n';
#endif
    return engine.rpop(args);
}
// ! llen key 原Redis的操作命令
std::string llen_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if (args.size() != 2)
    {
        return "-ERR wrong number of arguments for 'LLEN' command\r\n";
    }
#ifdef LSM_DEBUG
  LOG_INFO << "command is: " << args[0] << " " << args[1] << " " << args[2]
           << '\n';
#endif
  return engine.llen(args);

}
std::string lrange_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if (args.size() != 4)
    {
        return "-ERR wrong number of arguments for 'LRANGE' command\r\n";
    }
#ifdef LSM_DEBUG
    LOG_INFO << "command is: " << args[0] << " " << args[1] << " " << args[2]
           << " " << args[3] << '\n';
#endif
    return engine.lrange(args);
}

// 集合操作
std::string zadd_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() < 4 || (args.size() - 2) % 2 != 0)
    {
        return "-ERR wrong number of arguments for 'zadd' command\r\n";
    }

    return engine.zadd(args);
}
std::string zrem_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() < 3)
    {
        return "-ERR wrong number of arguments for 'zrem' command\r\n";
    }
    return engine.zrem(args);
}
std::string zrange_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() < 4)
    {
        return "-ERR wrong number of arguments for 'zrange' command\r\n";
    }
    if(args.size() == 5 && args[4] == "withscores")
    {
        return engine.zrange_withscores(args);
    }
    return engine.zrange(args);
}
std::string zcard_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() != 2)
    {
        return "-ERR wrong number of arguments for 'zcard' command\r\n";
    }
    return engine.zcard(args);
}
std::string zscore_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() != 3)
    {
        return "-ERR wrong number of arguments for 'zscore' command\r\n";
    }
    return engine.zscore(args);
}
std::string zincrby_handler(std::vector<std::string> &args, RedisWrapper &engine)
{   
    if (args.size() != 4)
    {
        return "-ERR wrong number of arguments for 'zincrby' command\r\n";
    }
    return engine.zincrby(args);
}
std::string zrank_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if (args.size() != 3) 
    {
        return "-ERR wrong number of arguments for 'zrank' command\r\n";
    }
    return engine.zrank(args);
}

// 无序集合
std::string sadd_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() < 3)
    {
        return "-ERR wrong number of arguments for 'sadd' command\r\n";
    }
    return engine.sadd(args);
}
std::string srem_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() < 3)
    {
        return "-ERR wrong number of arguments for 'srem' command\r\n";
    }
    return engine.srem(args);
}
std::string sismember_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() != 3)
    {
        return "-ERR wrong number of arguments for 'sismember' command\r\n";
    }
    return engine.sismember(args);
}
std::string scard_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() != 2)
    {
        return "-ERR wrong number of arguments for 'scard' command\r\n";
    }
    return engine.scard(args);
}
// SMEMBERS keys
std::string smember_handler(std::vector<std::string> &args, RedisWrapper &engine)
{
    if(args.size() != 2)
    {
      return "-ERR wrong number of arguments for 'smembers' command\r\n";
    }
    return engine.smembers(args);
}
