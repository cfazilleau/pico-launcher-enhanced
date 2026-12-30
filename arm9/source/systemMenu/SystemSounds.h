#pragma once
#include <memory>

/// @brief Plays the sounds of the console's own menu into memory. They are not recordings
///        but notes and very short samples, which SystemGraphics finds in the firmware.
///
///        The menu has the ARM7 play them. Here each one is worked out once, the way its
///        player and the mixer of the DS do it, and is a single sample from then on.
class SystemSounds
{
public:
    /// @brief The rate the DS mixes at, as the timer of a sound channel.
    static constexpr u32 TIMER = 512;

    struct Sound
    {
        /// @brief 16 bit samples, or nullptr when there is no such sound.
        std::unique_ptr<s16[]> left;
        /// @brief The right side, or nullptr when both are the same.
        std::unique_ptr<s16[]> right;
        /// @brief In samples, always even.
        u32 length = 0;
    };

    /// @param archive The sounds from SystemGraphics::TakeSounds.
    SystemSounds(const u8* archive);

    /// @param index The number of the sound in the menu.
    Sound Render(u32 index);

private:
    static constexpr u32 WAVE_COUNT = 12;
    static constexpr int MAX_TRACKS = 8;
    static constexpr int MAX_CHANNELS = 16;

    struct Wave
    {
        std::unique_ptr<s16[]> samples;
        u32 length;
        u32 loopStart;
        bool loops;
        u32 timer;
    };

    struct Track
    {
        bool isPlaying;
        u32 position;
        u32 wait;
        u32 instrument;
        int pan;
        int bend;
    };

    enum class Envelope { Attack, Decay, Sustain, Release };

    /// One note. Its volume is in 1/128 of 0.1 dB, 0 for the loudest.
    struct Channel
    {
        bool isPlaying;
        const Track* track;
        /// @brief nullptr for noise.
        const Wave* wave;
        const u8* instrument;
        int key;
        int velocity;
        u32 ticksLeft;
        Envelope envelope;
        int volume;
        u32 position;
        u32 step;
        u32 noise;
    };

    const u8* _archive;
    Wave _waves[WAVE_COUNT];
    /// @brief 0.1 dB steps down from 1.0, as 1/65536.
    u16 _gains[724];
    /// @brief The 0.1 dB for the volumes 0 to 127.
    s16 _decibels[128];

    Track _tracks[MAX_TRACKS];
    int _trackCount;
    Channel _channels[MAX_CHANNELS];

    const Wave& GetWave(u32 index);
    void StepTrack(Track& track);
    void StartNote(const Track& track, int key, int velocity, u32 length);
    u32 GetStep(const Channel& channel) const;
    void StepEnvelope(Channel& channel) const;
    void Mix(Channel& channel, int volume, s32* left, s32* right, u32 count) const;
};
