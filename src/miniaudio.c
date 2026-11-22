// miniaudio's implementation, for the microphone. Its configuration, capture without decoders, encoders or the
// engine, is the target's compile definitions, so that microphone.cpp declares the same structures as miniaudio.

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
