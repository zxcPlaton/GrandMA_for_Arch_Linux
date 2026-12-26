#pragma once

namespace gma2port {

// Measured grandMA2 onPC: both physical Executor keys are mutually exclusive
// presentation modes INSIDE the clicked physical client. Neither changes the
// executor page or creates a new native client. A repeat of the active key
// restores the host's ordinary arrangement (0); the other key switches banks.
constexpr int toggle_executor_bank(int current,int clicked) {
    return clicked==1||clicked==2 ? (current==clicked?0:clicked) : current;
}

} // namespace gma2port
