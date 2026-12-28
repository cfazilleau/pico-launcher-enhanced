#include "common.h"
#include <malloc.h>
#include <nds/arm9/cache.h>
#include <libtwl/ipc/ipcFifoSystem.h>
#include <../../libtwl7/include/libtwl/sound/soundChannel.h>
#include "ipcChannels.h"
#include "soundIpcCommand.h"
#include "systemMenu/SystemGraphics.h"
#include "systemMenu/SystemSounds.h"
#include "DsMenuSounds.h"

/// Not one of the two the background music plays on. The one after it has the right side.
#define SOUND_CHANNEL   4
#define SAMPLE_RATE     16384

struct Beep
{
    /// In samples for one wave.
    u8 firstWave;
    u8 secondWave;
    u16 length;
};

static const Beep sBeeps[(u32)DsMenuSound::Count] =
{
    { 10, 10, 512 }, { 14, 9, 1536 }, { 14, 9, 1536 }, { 12, 18, 1280 }, { 12, 18, 1280 }, { 60, 60, 2048 },
    { 10, 10, 512 }, { 10, 10, 512 }, { 10, 10, 512 }
};

/// The numbers that these have in the console's menu.
static const u8 sSystemSounds[(u32)DsMenuSound::Count] = { 40, 26, 36, 37, 32, 15, 6, 47, 48 };

static SystemSounds::Sound sSounds[(u32)DsMenuSound::Count];
static bool sIsSystem = false;

static struct alignas(32)
{
    u32 commandCount;
    u32 stopChannels;
    snd_ipc_cmd_setup_channel_t setup[2];
    u32 startChannels;
} sCommands;

static void initBeeps()
{
    for (u32 i = 0; i < (u32)DsMenuSound::Count; i++)
    {
        const Beep& beep = sBeeps[i];
        sSounds[i].left.reset(new(cache_align) s16[beep.length]);
        sSounds[i].length = beep.length;
        for (u32 j = 0; j < beep.length; j++)
        {
            // a square wave that dies away, changing its pitch half way
            u32 wave = j < beep.length / 2u ? beep.firstWave : beep.secondWave;
            int volume = 9600 * (int)(beep.length - j) / beep.length;
            sSounds[i].left[j] = j % wave < wave / 2u ? volume : -volume;
        }
    }
}

void InitDsMenuSounds()
{
    u8* archive = SystemGraphics::TakeSounds();
    if (archive)
    {
        auto systemSounds = std::make_unique<SystemSounds>(archive);
        for (u32 i = 0; i < (u32)DsMenuSound::Count; i++)
            sSounds[i] = systemSounds->Render(sSystemSounds[i]);
        free(archive);
        sIsSystem = true;
    }
    else
    {
        initBeeps();
    }
    for (const auto& sound : sSounds)
    {
        if (sound.left)
            DC_FlushRange(sound.left.get(), sound.length * 2);
        if (sound.right)
            DC_FlushRange(sound.right.get(), sound.length * 2);
    }
}

void PlayDsMenuSound(DsMenuSound sound)
{
    const auto& samples = sSounds[(u32)sound];
    if (!samples.left)
        return;
    // both channels are always set up, and only started when there is a right side
    sCommands.commandCount = 4;
    sCommands.stopChannels = (3 << (SOUND_CHANNEL + 8)) | SND_IPC_CMD_STOP_CHANNELS;
    for (int i = 0; i < 2; i++)
    {
        auto& setup = sCommands.setup[i];
        setup.cmd = SND_IPC_CMD_SETUP_CHANNEL;
        setup.channel = SOUND_CHANNEL + i;
        setup.sourceAddress = i == 1 && samples.right ? samples.right.get() : samples.left.get();
        setup.timer = sIsSystem ? -SystemSounds::TIMER : -(16756991 / SAMPLE_RATE);
        setup.loopStart = 0;
        setup.length = samples.length >> 1;
        // a side is as loud as both halves of one in the middle
        setup.control = (samples.right ? SOUNDCNT_VOLUME(64) | SOUNDCNT_PAN(i * 127) : SOUNDCNT_VOLUME(127) | SOUNDCNT_PAN(64)) |
            SOUNDCNT_MODE_ONCE | SOUNDCNT_FORMAT_PCM16;
    }
    sCommands.startChannels = ((samples.right ? 3 : 1) << (SOUND_CHANNEL + 8)) | SND_IPC_CMD_START_CHANNELS;
    DC_FlushRange(&sCommands, sizeof(sCommands));
    ipc_sendFifoMessage(IPC_CHANNEL_SOUND, (u32)&sCommands);
}
