// A "Settings" line in the game's own pause menus (the user, 2026-12-05): the pause menus are static tables of rows in the game's
// data (found with the decompiled code, tools/ghidra): each row names a message of the loaded text bank, an action code and what
// opens when it is chosen; the window sizes itself from the row count. At the first field of play the port moves each pause menu's
// rows to a free place with one more row at the end, and gives that row the text of an unused message ("Extension 8") rewritten to
// "Settings" and an action that does nothing in the game. The game draws and moves through it with its own font and frame; when
// that row is chosen with Cross the port's settings menu opens (host/live_flags.h: settings_row_selected, read by the player's
// session, which keeps the press from the game).
#pragma once
class EeRuntime;
namespace pause_settings {
// Chains the per-field hook (EeRuntime::pad_presses). Returns whether the game's pause tables are the expected ones.
void install(EeRuntime& runtime);
}
