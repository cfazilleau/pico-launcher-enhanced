#include "common.h"
#include <malloc.h>
#include <string.h>
#include <algorithm>
#include "SystemSounds.h"

// Where the parts of the archive are. The formats are the common ones of DS games: sequences
// (SSAR), instruments (SBNK) and samples (SWAR).
#define SEQUENCE_LIST       0x140
#define SEQUENCE_DATA       0x398
#define SEQUENCE_COUNT      50
#define INSTRUMENTS         0xB40
#define SAMPLES             0xD20

/// The player takes a step every 170.5 samples.
#define TWO_STEPS_SAMPLES   341
#define SILENCE             (-723)
/// For a sound that doesn't end by itself.
#define MAX_STEPS           (192 * 3 / 2)

static u32 read16(const u8* data)
{
    return data[0] | (data[1] << 8);
}

static u32 read24(const u8* data)
{
    return read16(data) | (data[2] << 16);
}

static u32 read32(const u8* data)
{
    return read16(data) | (read16(data + 2) << 16);
}

SystemSounds::SystemSounds(const u8* archive)
    : _archive(archive)
{
    float gain = 65535;
    for (u16& entry : _gains)
    {
        entry = gain;
        gain *= 0.98855309f; // 0.1 dB
    }
    // the volume of a note goes by its square
    int decibels = SILENCE;
    for (int i = 0; i < 128; i++)
    {
        while (decibels < 0 && _gains[-decibels] < i * i * 65535 / (127 * 127))
            decibels++;
        _decibels[i] = decibels;
    }
}

/// They are all IMA ADPCM.
const SystemSounds::Wave& SystemSounds::GetWave(u32 index)
{
    static const s8 indexSteps[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
    Wave& wave = _waves[index];
    if (wave.samples)
        return wave;

    const u8* data = _archive + SAMPLES + read32(_archive + SAMPLES + 0x3C + index * 4);
    wave.loops = data[1] != 0;
    wave.timer = read16(data + 4);
    // in words, with the first one for the start of the decoder
    wave.loopStart = wave.loops ? (read16(data + 6) - 1) * 8 : 0;
    wave.length = (read16(data + 6) + read32(data + 8) - 1) * 8;
    wave.samples = std::make_unique_for_overwrite<s16[]>(wave.length);
    data += 12;

    int sample = (s16)read16(data);
    int stepIndex = data[2];
    // each step is 1.1 times the one before, with two exceptions
    static u16 steps[89];
    if (steps[0] == 0)
    {
        u32 step = 0x776D2;
        for (u16& entry : steps)
        {
            entry = std::min<u32>(step >> 16, 32767);
            step += step / 10;
        }
        steps[3] = 10;
        steps[4] = 11;
    }
    data += 4;
    for (u32 i = 0; i < wave.length; i++)
    {
        u32 code = (data[i >> 1] >> ((i & 1) * 4)) & 15;
        int step = steps[stepIndex];
        int difference = step >> 3;
        if (code & 1)
            difference += step >> 2;
        if (code & 2)
            difference += step >> 1;
        if (code & 4)
            difference += step;
        sample = code & 8 ? std::max(sample - difference, -32767) : std::min(sample + difference, 32767);
        stepIndex = std::clamp(stepIndex + indexSteps[code & 7], 0, 88);
        wave.samples[i] = sample;
    }
    return wave;
}

void SystemSounds::StartNote(const Track& track, int key, int velocity, u32 length)
{
    const u8* bank = _archive + INSTRUMENTS;
    u32 entry = read32(bank + 0x3C + track.instrument * 4);
    u32 type = entry & 0xFF;
    // the sounds that are played here only have single samples and noise
    if (type != 1 && type != 3)
        return;
    for (Channel& channel : _channels)
    {
        if (channel.isPlaying)
            continue;
        channel.isPlaying = true;
        channel.track = &track;
        channel.instrument = bank + (entry >> 8);
        channel.wave = type == 1 ? &GetWave(read16(channel.instrument)) : nullptr;
        channel.key = key;
        channel.velocity = velocity;
        channel.ticksLeft = length;
        channel.envelope = Envelope::Attack;
        channel.volume = SILENCE * 128;
        channel.position = 0;
        channel.noise = 0x7FFF;
        channel.step = GetStep(channel);
        return;
    }
}

/// How far a channel goes in its wave for each sample, in 1/65536.
u32 SystemSounds::GetStep(const Channel& channel) const
{
    // 64 for each semitone, and a bend goes two of them up or down
    int pitch = (channel.key - channel.instrument[4]) * 64 + channel.track->bend;
    float timer = channel.wave ? channel.wave->timer : 8006;
    for (; pitch >= 768; pitch -= 768)
        timer *= 0.5f;
    for (; pitch < 0; pitch += 768)
        timer *= 2;
    for (; pitch > 0; pitch--)
        timer *= 0.99909789f; // 2^(-1/768)
    return (TIMER << 16) / std::max<u32>(timer, 16);
}

/// Runs the commands of a track up to the next wait.
void SystemSounds::StepTrack(Track& track)
{
    if (track.wait > 0 && --track.wait > 0)
        return;
    const u8* sequence = _archive + SEQUENCE_DATA;
    auto readLength = [&]
    {
        u32 value = 0, byte;
        do
        {
            byte = sequence[track.position++];
            value = (value << 7) | (byte & 0x7F);
        } while (byte & 0x80);
        return value;
    };
    while (track.isPlaying && track.wait == 0)
    {
        u32 command = sequence[track.position++];
        if (command < 0x80)
        {
            int velocity = sequence[track.position++];
            track.wait = readLength();
            StartNote(track, command, velocity, track.wait);
            continue;
        }
        switch (command)
        {
            case 0x80:
                track.wait = readLength();
                break;
            case 0x81:
                track.instrument = readLength();
                break;
            case 0x93:
                // the number of the track, then where it is
                if (_trackCount < MAX_TRACKS)
                    _tracks[_trackCount++] = { true, read24(sequence + track.position + 1), 0, 0, 64, 0 };
                track.position += 4;
                break;
            case 0x94:
                track.position = read24(sequence + track.position);
                break;
            case 0xC0:
                track.pan = sequence[track.position++];
                break;
            case 0xC4:
                track.bend = (s8)sequence[track.position++];
                break;
            case 0xFE:
                // which tracks there will be
                track.position += 2;
                break;
            default:
                // the end, or something these sounds don't have
                track.isPlaying = false;
                break;
        }
    }
}

void SystemSounds::StepEnvelope(Channel& channel) const
{
    // the root key, then attack, decay, sustain and release
    const u8* shape = channel.instrument + 5;
    auto getFall = [] (int value)
    {
        return value == 127 ? 0xFFFF : value == 126 ? 0x3C00 : value < 50 ? value * 2 + 1 : 0x1E00 / (126 - value);
    };
    switch (channel.envelope)
    {
        case Envelope::Attack:
        {
            static const u8 fastAttacks[] = { 0, 1, 5, 14, 26, 38, 51, 63, 73, 84, 92, 100, 109, 116, 123, 127, 132, 137, 143 };
            int attack = shape[0] >= 109 ? fastAttacks[127 - shape[0]] : 255 - shape[0];
            channel.volume = -((-channel.volume * attack) >> 8);
            if (channel.volume == 0)
                channel.envelope = Envelope::Decay;
            break;
        }
        case Envelope::Decay:
        {
            int sustain = _decibels[shape[2]] * 128;
            channel.volume -= getFall(shape[1]);
            if (channel.volume <= sustain)
            {
                channel.volume = sustain;
                channel.envelope = Envelope::Sustain;
            }
            break;
        }
        case Envelope::Sustain:
            break;
        case Envelope::Release:
            channel.volume -= getFall(shape[3]);
            break;
    }
}

/// The DS takes the nearest sample, without smoothing.
void SystemSounds::Mix(Channel& channel, int volume, s32* left, s32* right, u32 count) const
{
    int pan = std::clamp(channel.instrument[9] + channel.track->pan - 64, 0, 127);
    int gain = _gains[-volume];
    // twice as loud as in the menu, since the channel that plays it is in the middle again
    int leftGain = gain * (127 - pan) >> 7;
    int rightGain = gain * pan >> 7;
    if (pan == 64)
        leftGain = rightGain = gain >> 1;

    for (u32 i = 0; i < count; i++)
    {
        int sample;
        if (channel.wave)
        {
            u32 index = channel.position >> 16;
            if (index >= channel.wave->length)
            {
                if (!channel.wave->loops)
                {
                    channel.isPlaying = false;
                    return;
                }
                channel.position -= (channel.wave->length - channel.wave->loopStart) << 16;
                index = channel.position >> 16;
            }
            sample = channel.wave->samples[index];
            channel.position += channel.step;
        }
        else
        {
            channel.position += channel.step;
            for (; channel.position >= 0x10000; channel.position -= 0x10000)
                channel.noise = (channel.noise >> 1) ^ (channel.noise & 1 ? 0x6000 : 0);
            sample = channel.noise & 1 ? -32767 : 32767;
        }
        left[i] += sample * (leftGain >> 1) >> 14;
        right[i] += sample * (rightGain >> 1) >> 14;
    }
}

SystemSounds::Sound SystemSounds::Render(u32 index)
{
    Sound sound;
    if (index >= SEQUENCE_COUNT)
        return sound;
    const u8* entry = _archive + SEQUENCE_LIST + index * 12;
    // the volume of a whole sound counts half of what the one of a note does
    int soundVolume = _decibels[entry[6]] / 2;

    u32 capacity = MAX_STEPS * TWO_STEPS_SAMPLES / 2;
    s16* left = (s16*)malloc(capacity * 2);
    s16* right = (s16*)malloc(capacity * 2);
    s32 mix[2][TWO_STEPS_SAMPLES / 2 + 1];
    for (Channel& channel : _channels)
        channel.isPlaying = false;
    _tracks[0] = { true, read32(entry), 0, 0, 64, 0 };
    _trackCount = 1;

    bool isStereo = false;
    u32 length = 0;
    for (int i = 0; i < MAX_STEPS && left && right; i++)
    {
        // the tempo is always 120, which is a tick in every other step
        if ((i & 1) == 0)
        {
            // notes that a track starts now last until the ticks after this one
            for (Channel& channel : _channels)
            {
                if (channel.isPlaying && channel.ticksLeft > 0 && --channel.ticksLeft == 0)
                    channel.envelope = Envelope::Release;
            }
            for (int j = 0; j < _trackCount; j++)
            {
                if (_tracks[j].isPlaying)
                    StepTrack(_tracks[j]);
            }
        }

        u32 count = TWO_STEPS_SAMPLES / 2 + (i & 1);
        memset(mix, 0, sizeof(mix));
        bool isPlaying = false;
        for (Channel& channel : _channels)
        {
            if (!channel.isPlaying)
                continue;
            StepEnvelope(channel);
            int volume = _decibels[channel.velocity] + (channel.volume >> 7) + soundVolume;
            if (channel.envelope == Envelope::Release && volume <= SILENCE)
            {
                channel.isPlaying = false;
                continue;
            }
            isPlaying = true;
            if (channel.track->pan != 64)
                isStereo = true;
            Mix(channel, std::max(volume, SILENCE), mix[0], mix[1], count);
        }
        for (int j = 0; j < _trackCount; j++)
            isPlaying |= _tracks[j].isPlaying;
        if (!isPlaying)
            break;
        for (u32 j = 0; j < count; j++, length++)
        {
            left[length] = std::clamp<s32>(mix[0][j], -32768, 32767);
            right[length] = std::clamp<s32>(mix[1][j], -32768, 32767);
        }
    }

    // the length of a channel is in words
    length &= ~1;
    if (length > 0)
    {
        sound.length = length;
        sound.left.reset(new(cache_align) s16[length]);
        memcpy(sound.left.get(), left, length * 2);
        if (isStereo)
        {
            sound.right.reset(new(cache_align) s16[length]);
            memcpy(sound.right.get(), right, length * 2);
        }
    }
    free(left);
    free(right);
    return sound;
}
