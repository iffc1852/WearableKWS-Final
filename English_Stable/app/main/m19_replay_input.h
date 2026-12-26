#pragma once
#ifndef M19_PCM_REPLAY
#define M19_PCM_REPLAY 0
#endif
#if M19_PCM_REPLAY
#ifndef M19_REPLAY_HEADER
#error "Generate a finite PCM fixture, then pass M19_REPLAY_HEADER via CMake"
#endif
#include M19_REPLAY_HEADER
#endif
