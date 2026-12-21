#pragma once
#include "../rhmiapp/gps.hpp"
#include <pthread.h>

// Isolated WAV playback worker for automatic over-speed notifications.
// It uses the stock AudioManager focus (audioconn) and the factory A2I
// playback loop in a separate thread.
namespace soundtest {

class SoundTest {
public:
    SoundTest();
    ~SoundTest();

    // Starts an automatic over-speed notification unless playback is busy.
    bool startWarning(unsigned stamp, unsigned volumePreference = 0);
    // Stops a running attempt and releases the focus; bounded.
    void stop();
    // Snapshot for IPC/diagnostics.
    void snapshot(unsigned &state, unsigned &stamp, unsigned &writes, unsigned &ms,
                  unsigned &event, unsigned &volumePercent) const;

private:
    SoundTest(const SoundTest&);
    SoundTest& operator=(const SoundTest&);
    static void* threadThunk(void*);
    bool launch(unsigned event, unsigned stamp, unsigned volumePreference);
    void run(unsigned event, unsigned stamp, unsigned volumePercent);
    void finish(unsigned state, unsigned writes, unsigned ms);

    mutable pthread_mutex_t lock_;
    pthread_t thread_;
    bool threadValid_;
    bool busy_;
    volatile bool stop_;
    unsigned state_;
    unsigned stamp_;
    unsigned writes_;
    unsigned ms_;
    unsigned event_;
    unsigned volume_;
};

} // namespace soundtest
