#pragma once

#include <netinet/in.h>
#include <sys/socket.h>

#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

#include "commo.h"

namespace opencommo {

class Connection {
  public:
    typedef enum {
        INIT,
        VALIDATE,
        RESOLVE_HOST,
        CONNECTING,
        CONNECTED,
        DISCONNECTED,
        ERROR,
    } State;

    Connection(Commo* commo, const std::string& address, const uint16_t port);
    ~Connection();

    std::string id() const;

    bool connect(const std::string& address, const uint16_t port);
    bool disconnect();

    bool read(std::vector<uint8_t>& data);

  protected:
    void _setState(const State state);
    void _setLoopTime(const int loopTime);

    bool _waitForSocket(int ms, bool read, bool write);
    template <typename... Args>
    void log(const char* fmt, Args&&... args) {
        _commo->log(fmt, std::forward<Args>(args)...);
    }

    std::string _address;
    uint16_t _port = 0;
    struct sockaddr_storage _addrStorage;
    Commo* _commo = nullptr;
    int _socketFd = -1;

    virtual bool _resolveHost();
    virtual bool _validate();
    virtual bool _connect();
    virtual bool _connected();
    virtual bool _disconnected();

  private:
    void _run();

    State _state = INIT;
    std::mutex _stateMutex;
    std::thread* _thread;
    bool _running = false;
    int _loopTime = 10;  // ms
    std::chrono::system_clock::time_point _lastLoop;
    std::condition_variable _threadExited;
};

}  // namespace opencommo