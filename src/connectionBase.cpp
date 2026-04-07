#include "connectionBase.h"

#include <unistd.h>

#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>

#include "handler.h"

namespace takclient {

ConnectionBase::ConnectionBase(Handler* handler) : _handler(handler) {
    _running = true;
    _lastLoop = std::chrono::system_clock::now();
    _state = INIT;
    _thread = new std::thread(&ConnectionBase::_run, this);
    _thread->detach();
}

ConnectionBase::~ConnectionBase() {
    _running = false;
    std::unique_lock<std::mutex> lock(_stateMutex);
    _threadExited.wait(lock, [this] { return !_running; });
    delete _thread;
}

std::string ConnectionBase::id() const {
    return _id;
}

int ConnectionBase::loopTime() const {
    return _loopTime;
}

State ConnectionBase::state() const {
    return _state;
}

void ConnectionBase::_setState(const State state) {
    static const std::map<State, std::string> stateNames = {
        {INIT, "Init"},
        {VALIDATE, "Validate"},
        {RESOLVE_HOST, "Resolve host"},
        {CONNECTING, "Connecting"},
        {CONNECTED, "Connected"},
        {DISCONNECTED, "Disconnected"},
        {ERROR, "Error"},
    };
    if (_state != state) {
        std::lock_guard<std::mutex> lock(_stateMutex);
        log("State changed from %s to %s", stateNames.at(_state).c_str(),
            stateNames.at(state).c_str());
        _state = state;
        auto stateCallback = _handler->stateCallback();
        if (stateCallback) {
            stateCallback(_id, _state);
        }
    }
}

void ConnectionBase::_run() {
    while (_running) {
        // Wait
        std::chrono::system_clock::time_point now = std::chrono::system_clock::now();
        _lastLoop = now;
        int sleepMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                          (_lastLoop - now) + std::chrono::milliseconds(_loopTime))
                          .count();
        usleep(sleepMs * 1000);
        // Run state
        bool success = false;
        switch (_state) {
            case INIT:
                success = _init();
                break;
            case VALIDATE:
                success = _validate();
                break;
            case RESOLVE_HOST:
                success = _resolveHost();
                break;
            case CONNECTING:
                success = _connect();
                break;
            case CONNECTED:
                success = _connected();
                break;
            case DISCONNECTED:
                success = _disconnected();
                break;
            case ERROR:
                success = _error();
                break;
            default:
                break;
        }
        // Set next loop time
        switch (_state) {
            case VALIDATE:
            case RESOLVE_HOST:
            case CONNECTING:
                _loopTime = success ? 10 : 2000;
                break;
            case CONNECTED:
                _loopTime = 10;
                break;
            case DISCONNECTED:
            case INIT:
            case ERROR:
            default:
                _loopTime = 10;
                break;
        }
    }
    log("Exiting");
    std::lock_guard<std::mutex> lock(_stateMutex);
    _threadExited.notify_one();
}

}  // namespace takclient