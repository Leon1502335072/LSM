#include "redis_wrapper/redis_wrapper.h"
#include "handler.h"
#include <muduo/base/Logging.h>
#include <muduo/net/EventLoop.h>
#include <muduo/net/InetAddress.h>
#include <muduo/net/TcpConnection.h>
#include <muduo/net/TcpServer.h>
#include <muduo/base/Timestamp.h>
#include <muduo/net/Buffer.h>
#include <muduo/base/Thread.h>
#include <muduo/net/Callbacks.h>
#include <cstddef>
#include <exception>
#include <functional>
#include <string>
#include <vector>


using namespace muduo;
using namespace muduo::net;

class RedisServer 
{
public:
    RedisServer(muduo::net::EventLoop *loop, const muduo::net::InetAddress &listenAddr);
    ~RedisServer() = default;

    void onConnection(const muduo::net::TcpConnectionPtr &conn);

    void onMessage(const muduo::net::TcpConnectionPtr &conn, 
                muduo::net::Buffer *buffer, muduo::Timestamp time);

    void start() { server_.start(); }

    std::string handleRequest(const std::string& request);

private:
    muduo::net::TcpServer server_;
    RedisWrapper redis_;
};

RedisServer::RedisServer(muduo::net::EventLoop* loop, const muduo::net::InetAddress &listenAddr)
                    : server_(loop, listenAddr, "RedisServer"), redis_("example_db")
{
    server_.setConnectionCallback(
        std::bind(&RedisServer::onConnection, this, std::placeholders::_1));
    server_.setMessageCallback(std::bind(&RedisServer::onMessage, this, std::placeholders::_1,
                                std::placeholders::_2, std::placeholders::_3));
}

void RedisServer::onConnection(const muduo::net::TcpConnectionPtr &conn)
{
#ifdef LSM_DEBUG
    if(conn->connected())
    {
        LOG_INFO<< "Receive connection from:" << conn->peerAddress().toIpPort();
    }
    else
    {
        LOG_INFO << "Close connection from: " << conn->peerAddress().toIpPort();

    }
#endif   

}

void RedisServer::onMessage(const muduo::net::TcpConnectionPtr &conn, 
                    muduo::net::Buffer *buffer, muduo::Timestamp time)
{
    std::string msg = buffer->retrieveAllAsString();

    LOG_INFO << " Receive message from: " << conn->peerAddress().toIpPort()
             << ": \n" << msg;
    if(msg == "*1\r\n$7\r\nCOMMAND\r\n")
    {
        LOG_INFO << "client connect success";
        conn->send("+OK\r\n");
        return;
    }

    if (msg == "PING\r\n") 
    {
        conn->send("+PONG\r\n");
    }

    std::string response = handleRequest(msg);
    LOG_INFO << "response:\n" << response;
    conn->send(response);
}

// request = *3\r\n$3\r\nSET\r\n$5\r\nmykey\r\n$7\r\nmyvalue\r\n
std::string RedisServer::handleRequest(const std::string& request)
{
    size_t pos = 0;
    if(request.empty())
    {
        return "-ERR Protocol error: expected '*'\r\n";
    }

    int num_elements = 0;
    try
    {
        num_elements = std::stoi(request.substr(pos + 1));
    }
    catch(const std::exception&)
    {
        return "-ERR Protocol error: invalid number of elements\r\n";
    }

    pos = request.find('\n', pos) + 1; // 跳过\r\n

    std::vector<std::string> args;
    for (int i = 0; i < num_elements; ++i)
    {
        if(pos >= request.size() || request[pos] != '$')
        {
            return "-ERR Protocol error expected '$'\r\n";
        }

        int len = 0;
        std::string value_len;
        int next_n_pos;
        try
        {
            // 每个参数的前一个位置
            next_n_pos = request.find('\n', pos);
            // 每一个参数的长度
            len = std::stoi(request.substr(pos + 1));
        }
        catch(const std::exception& e)
        {
            return "-ERR Protocol error: invalid bulk string length\r\n";
        }
        // 拿到参数
        pos = next_n_pos + 1;
        // 当前的参数位置 + 参数长度 不应该大于request的长度
        if(pos + len > request.size())
        {
            return "-ERR Protocol error: bulk string length exceeds request "
               "size\r\n";
        }
        // pos 位置合法
        args.push_back(request.substr(pos, len));
        next_n_pos = request.find('\n', pos);
        pos = next_n_pos + 1;
    }

    switch(string2Ops(args[0]))
    {
    // 测试信号操作
    case OPS::PING:
        return "+PONG\r\n";
    // 刷表操作
    case OPS::FLUSHALL:
        return flushall_handler(redis_);
    case OPS::SAVE:
        return save_handler(redis_);
    // 基础操作
    case OPS::SET:
        return set_handler(args, redis_);
    case OPS::GET:
        return get_handler(args, redis_);
    case OPS::DEL:
        return del_handler(args, redis_);
    case OPS::INCR:
        return incr_handler(args, redis_);
    case OPS::DECR:
        return decr_handler(args, redis_);
    case OPS::EXPIRE:
        return expire_handler(args, redis_);
    case OPS::TTL:
        return ttl_handler(args, redis_);
    // 哈希操作
    case OPS::HSET:
        return hset_handler(args, redis_);
    case OPS::HGET:
        return hget_handler(args, redis_);
    case OPS::HDEL:
        return hdel_handler(args, redis_);
    case OPS::HKEYS:
        return hkeys_handler(args, redis_);
    // 链表操作
    case OPS::LLEN:
        return llen_handler(args, redis_);
    case OPS::LPUSH:
        return lpush_handler(args, redis_);
    case OPS::RPUSH:
        return rpush_handler(args, redis_);
    case OPS::LPOP:
        return lpop_handler(args, redis_);
    case OPS::RPOP:
        return rpop_handler(args, redis_);
    case OPS::LRANGE:
        return lrange_handler(args, redis_);
    // 有序集合
    case OPS::ZADD:
        return zadd_handler(args, redis_);
    case OPS::ZCARD:
        return zcard_handler(args, redis_);
    case OPS::ZINCRBY:
        return zincrby_handler(args, redis_);
    case OPS::ZRANGE:
        return zrange_handler(args, redis_);
    case OPS::ZRANK:
        return zrank_handler(args, redis_);
    case OPS::ZREM:
        return zrem_handler(args, redis_);
    case OPS::ZSCORE:
        return zscore_handler(args, redis_);
    // 无序集合
    case OPS::SADD:
        return sadd_handler(args, redis_);
    case OPS::SCARD:
        return scard_handler(args, redis_);
    case OPS::SISMEMBER:
        return sismember_handler(args, redis_);
    case OPS::SMEMBERS:
        return smember_handler(args, redis_);
    case OPS::SREM:
        return srem_handler(args, redis_);
    default:
        return "-ERR unknown command '" + args[0] + "'\r\n";
    }
}


int main(int argc, char** argv)
{
    muduo::net::EventLoop loop;
    muduo::net::InetAddress listenAddr{6379};
    RedisServer server{&loop, listenAddr};

    server.start();
    loop.loop();

    
    return 0;
}