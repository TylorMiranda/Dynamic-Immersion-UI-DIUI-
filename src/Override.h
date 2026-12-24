#pragma once

// Makes DIUI the only mod that decides what the HUD shows, without the player having to turn anything off.
namespace DIUI::Override
{
	// Blocks UI writes made by the DLLs in Settings::overridden. Call once all SKSE plugins are loaded.
	void Install();

	// Hooks the draw call shared by every Scaleform movie. Needs a live movie, so it runs on the first tick.
	void HookDisplay(RE::GFxMovieView* a_view);

	// Keeps the old iHUD, which is Papyrus, switched off while a_enabled.
	void Tick(bool a_enabled);
}
