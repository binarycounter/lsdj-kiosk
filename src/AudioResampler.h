#pragma once

#include <cstdint>
#include <vector>

class AudioResampler {
public:
    AudioResampler(double input_rate, double output_rate);
    
    std::vector<int16_t> process(const int16_t* input, size_t frame_count);
    
private:
    double ratio;
    double position;
    
    int16_t last_left;
    int16_t last_right;
};
