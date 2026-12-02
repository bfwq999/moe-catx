#include "device/audio_output.h"

#include "device/codec.h"

namespace framework {

int DeliverPcm(CodecDevice* codec, const int16_t* data, int samples,
              void (*yield_cb)(void), int max_idle) {
    if (codec == nullptr || data == nullptr || samples <= 0) return 0;
    int put = 0;
    int idle = 0;
    while (put < samples) {
        const int written = codec->Write(data + put, samples - put);
        if (written > 0) {
            put += written;
            idle = 0;
        } else if (yield_cb != nullptr && (max_idle <= 0 || ++idle < max_idle)) {
            yield_cb();
        } else {
            break;
        }
    }
    return put;
}

}  // namespace framework
