#pragma once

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

}