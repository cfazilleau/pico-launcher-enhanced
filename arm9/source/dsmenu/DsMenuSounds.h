#pragma once

enum class DsMenuSound { Move, Open, Select, Back, Cancel, Refuse, Type, Up, Down, Tick, Count };

/// The sounds of the console's own menu, or a few short beeps when they aren't there. After
/// SystemGraphics::FinishLoading.
void InitDsMenuSounds();
void PlayDsMenuSound(DsMenuSound sound);
