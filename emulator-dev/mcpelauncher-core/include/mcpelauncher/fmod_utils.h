#pragma once

#ifndef MCE_GUEST_ABI
#ifdef _WIN32
// initHook is invoked by the guest (FMOD_System_init hook), and the stored
// FMOD_System_* pointers point at guest code - both sides are SysV.
#define MCE_GUEST_ABI __attribute__((sysv_abi))
#else
#define MCE_GUEST_ABI
#endif
#endif

class FmodUtils {
private:
    static int (MCE_GUEST_ABI *FMOD_System_Init)(void* system, int maxchannels, unsigned int flags, void* extradriverdata);
    static int (MCE_GUEST_ABI *FMOD_System_SetSoftwareFormat)(void* system, int samplerate, int speakermode, int numrawspeakers);
    static int (MCE_GUEST_ABI *FMOD_System_SetDSPBufferSize)(void* system, unsigned int bufferlength, int numbuffers);
    static int (MCE_GUEST_ABI *FMOD_System_GetDSPBufferSize)(void* system, unsigned int* bufferlength, int* numbuffers);

    static int sampleRate;

public:
    static bool setup(void* handle);
    static int MCE_GUEST_ABI initHook(void* system, int maxchannels, unsigned int flags, void* extradriverdata);
    static void setSampleRate(int newSampleRate) {
        sampleRate = newSampleRate;
    };
};
