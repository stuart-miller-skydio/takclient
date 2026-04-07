#pragma once

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

#include "connectionState.h"
#include "handler.h"

namespace takclient {

class ConnectionBase {
  public:
    ConnectionBase(Handler* handler);
    ~ConnectionBase();

    bool connect();
    void waitForThreadExit();

    std::string id() const;
    int loopTime() const;
    State state() const;

  protected:
    void _setState(const State state);

    template <typename... Args>
    void log(const char* fmt, Args&&... args) {
        if (_handler) {
            _handler->log(fmt, std::forward<Args>(args)...);
        }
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
    std::string _id;
    bool _running = false;

  private:
    void _run();

    State _state = INIT;
    std::mutex _stateMutex;
    std::thread* _thread = nullptr;
    int _loopTime = 10;  // ms
    std::chrono::system_clock::time_point _lastLoop;
    std::condition_variable _threadExited;
    bool _threadFinished = false;
};

}  // namespace takclient