#pragma once

enum class DsMenuSound { Move, Select, Back, Refuse, Count };

/// The sounds of the DS menu, a few short beeps that are worked out here.
void InitDsMenuSounds();
void PlayDsMenuSound(DsMenuSound sound);
