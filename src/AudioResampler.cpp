#include "AudioResampler.h"

AudioResampler::AudioResampler(double input_rate, double output_rate)
    : ratio(input_rate / output_rate)
    , position(0.0)
    , last_left(0)
    , last_right(0)
{
}

std::vector<int16_t> AudioResampler::process(const int16_t* input, size_t frame_count) {
    std::vector<int16_t> output;
    output.reserve(static_cast<size_t>(frame_count / ratio + 16));
    
    for (size_t i = 0; i < frame_count; ++i) {
        int16_t left = input[i * 2];
        int16_t right = input[i * 2 + 1];
        
        while (position < 1.0) {
            double t = position;
            
            // Linear interpolation
            int32_t out_left = static_cast<int32_t>(last_left * (1.0 - t) + left * t);
            int32_t out_right = static_cast<int32_t>(last_right * (1.0 - t) + right * t);
            
            // Clamp
            if (out_left > INT16_MAX) out_left = INT16_MAX;
            if (out_left < INT16_MIN) out_left = INT16_MIN;
            if (out_right > INT16_MAX) out_right = INT16_MAX;
            if (out_right < INT16_MIN) out_right = INT16_MIN;
            
            output.push_back(static_cast<int16_t>(out_left));
            output.push_back(static_cast<int16_t>(out_right));
            
            position += ratio;
        }
        
        position -= 1.0;
        last_left = left;
        last_right = right;
    }
    
    return output;
}
