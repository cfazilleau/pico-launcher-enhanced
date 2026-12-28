#include "common.h"
#include <nds/arm9/cache.h>
#include <libtwl/ipc/ipcFifoSystem.h>
#include <../../libtwl7/include/libtwl/sound/soundChannel.h>
#include "ipcChannels.h"
#include "soundIpcCommand.h"
#include "DsMenuSounds.h"

/// Not one of the two the background music plays on.
#define SOUND_CHANNEL   4
#define SAMPLE_RATE     16384
#define MAX_SAMPLES     2048

struct Beep
{
    /// In samples for one wave.
    u8 firstWave;
    u8 secondWave;
    u16 length;
};

static const Beep sBeeps[(u32)DsMenuSound::Count] =
{
    { 10, 10, 512 }, { 14, 9, 1536 }, { 12, 18, 1280 }, { 60, 60, 2048 }
};

static s8 sSamples[(u32)DsMenuSound::Count][MAX_SAMPLES] alignas(32);

static struct alignas(32)
{
    u32 commandCount;
    u32 stopChannels;
    snd_ipc_cmd_setup_channel_t setup;
    u32 startChannels;
} sCommands;

void InitDsMenuSounds()
{
    for (u32 i = 0; i < (u32)DsMenuSound::Count; i++)
    {
        const Beep& beep = sBeeps[i];
        for (u32 j = 0; j < beep.length; j++)
        {
            // a square wave that dies away, changing its pitch half way
            u32 wave = j < beep.length / 2u ? beep.firstWave : beep.secondWave;
            int volume = 60 * (int)(beep.length - j) / beep.length;
            sSamples[i][j] = j % wave < wave / 2u ? volume : -volume;
        }
    }
    DC_FlushRange(sSamples, sizeof(sSamples));
}

void PlayDsMenuSound(DsMenuSound sound)
{
    sCommands.commandCount = 3;
    sCommands.stopChannels = (1 << (SOUND_CHANNEL + 8)) | SND_IPC_CMD_STOP_CHANNELS;
    sCommands.setup.cmd = SND_IPC_CMD_SETUP_CHANNEL;
    sCommands.setup.channel = SOUND_CHANNEL;
    sCommands.setup.sourceAddress = sSamples[(u32)sound];
    sCommands.setup.timer = -(16756991 / SAMPLE_RATE);
    sCommands.setup.loopStart = 0;
    sCommands.setup.length = sBeeps[(u32)sound].length >> 2;
    sCommands.setup.control = SOUNDCNT_VOLUME(80) | SOUNDCNT_PAN(64) | SOUNDCNT_MODE_ONCE | SOUNDCNT_FORMAT_PCM8;
    sCommands.startChannels = (1 << (SOUND_CHANNEL + 8)) | SND_IPC_CMD_START_CHANNELS;
    DC_FlushRange(&sCommands, sizeof(sCommands));
    ipc_sendFifoMessage(IPC_CHANNEL_SOUND, (u32)&sCommands);
}
