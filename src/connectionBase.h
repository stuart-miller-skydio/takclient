#pragma once

#include <condition_variable>
#include <mutex>
#include <string>

#include "handler.h"

namespace std {
class thread;
}

namespace takclient {

typedef enum {
    INIT,
    VALIDATE,
    RESOLVE_HOST,
    CONNECTING,
    CONNECTED,
    DISCONNECTED,
    ERROR,
} State;

class ConnectionBase {
  public:
    ConnectionBase(Handler* handler);
    ~ConnectionBase();

    int loopTime() const;
    State state() const;

  protected:
    void _setLoopTime(const int loopTime);
    void _setState(const State state);

    template <typename... Args>
    void log(const char* fmt, Args&&... args) {
        _handler->log(fmt, std::forward<Args>(args)...);
    }

    virtual bool _init() = 0;
    virtual bool _validate() = 0;
    virtual bool _resolveHost() = 0;
    virtual bool _connect() = 0;
    virtual bool _connected() = 0;
    virtual bool _disconnected() = 0;
    virtual bool _error() = 0;

    virtual bool _write(const std::vector<uint8_t>& data) = 0;
    virtual bool _read() = 0;

    Handler* _handler = nullptr;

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

}  // namespace takclient